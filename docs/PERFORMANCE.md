# PERFORMANCE.md — Performance Architecture & Principles

> **Status:** `PROPOSED` engineering guidelines (December 25, 2026).  
> **Rule #1:** Never claim "zero overhead" or apply speculative optimizations without reproducible before/after measurements per [BENCHMARKS.md](BENCHMARKS.md).

---

## 1. Core Performance Principles

1. **Zero steady-state render-loop allocations:** `begin_frame` through `end_frame` must not allocate/free heap memory (`malloc`/`realloc`). Use preallocated pools, fixed event ring buffers, and non-escaping `Slice[T]` views.
2. **Minimize draw-call overhead:** Support indexed drawing, `base_vertex` sub-mesh packing, instanced rendering, and optional CPU-side geometry batching so applications can keep draw counts low.
3. **Eliminate redundant GPU state changes:** Filter `glUseProgram`, `glBindVertexArray`, `glBindFramebuffer`, `glBindBuffer`, `glBindTexture`, `glBindSampler`, blend/depth/cull, and viewport calls through `GlState` in `artha.gfx.backend.gl.state`.
4. **Minimize CPU-to-GPU copying:** Pass `Slice[u8]` directly to `glBufferData` / `glBufferSubData` / `glTexSubImage2D` — never copy vertex/texture blobs into intermediate Artha buffers first.
5. **Efficient buffer updates:** Expose `Static`, `Dynamic`, and `Stream` usage hints; benchmark `glBufferSubData`, buffer orphaning (`glBufferData(NULL)`), and `GL_ARB_buffer_storage` persistent coherent mapping before picking defaults.
6. **Resource reuse:** Encourage reusing buffers, VAOs, shaders, and textures across frames rather than create/destroy churn.
7. **Zero dynamic dispatch in hot paths:** Static module routing for the OpenGL backend during Phases 1–3; no vtable/interface dispatch per draw call.
8. **No mandatory CPU/GPU stalls:** Never invoke `glFinish()`, synchronous `glReadPixels()`, blocking `glGetQueryObjectiv` on the current frame, or release-mode `glGetError()` inside the render loop.
9. **Modest-hardware baseline:** Optimize and test on **Intel UHD CometLake-H** as well as **NVIDIA Quadro P620 (4 GB VRAM)** — never tune solely for high-end GPUs.
10. **Strict library boundary:** Do **not** embed voxel-specific meshing, chunk management, or culling in ArthaGFX. Keep those in the separate voxel engine built on top of ArthaGFX.

---

## 2. Target Hardware Baseline (Verified 2026-12-25)

| Component | Spec |
|---|---|
| CPU | Intel Core i7-10850H @ 2.70 GHz (6C/12T, max 5.1 GHz, AVX2/FMA, 12 MiB L3) |
| Dedicated GPU | NVIDIA Quadro P620 (GP107GLM, 4 GB VRAM, driver `580.196.07`) |
| Integrated GPU | Intel CometLake-H GT2 UHD Graphics (Mesa `26.2.6-arch3.1`) |
| RAM | 32 GB physical (30 GiB usable) |
| OS | Linux `7.3.4-1-cachyos` x86-64 (Wayland / Hyprland) |

---

## 3. Initial Overhead Budgets (Provisional Targets — To Be Validated)

These are **engineering targets**, not measured results:

| Metric | Provisional Target | Notes |
|---|---|---|
| Per-frame library CPU heap allocations | **0** in steady state | Measured via counter hooks / `heaptrack` |
| ArthaGFX CPU frame-time overhead vs matched C/OpenGL | **≤ 5–10%** on draw-heavy benchmarks, **≤ 0.1 ms** fixed frame overhead | Must be measured honestly with VSync off |
| Handle validation cost | **O(1)** (array index + 1 comparison) | Target < 5 ns/lookup in `--opt=o2` |
| Redundant state-bind pass-through | **0** redundant GL calls emitted | Asserted via shim call counters in tests |
| Event ring buffer memory | **40 KiB** static BSS (1024 × 40 B `ArthaRawEvent`) | Zero heap allocation |
| Release binary size (minimal triangle) | Track baseline honestly | Compare `--opt=o2` vs C `-O2` |

---

## 4. Built-in Profiling Instrumentation (Low-Overhead)

1. **Per-frame counters (always cheap, `u64` fields on `Device`):**
   - `draw_calls`, `indexed_draws`, `instanced_draws`, `triangles_submitted`
   - `buffer_uploads`, `bytes_uploaded`, `texture_uploads`
   - `state_changes_program`, `state_changes_vao`, `state_changes_texture`, `state_changes_fbo`
   - `live_buffers`, `live_textures`, `live_shaders`, `live_pipelines`, `live_framebuffers`
2. **CPU frame timing:** `artha.std.time.monotonic_ns()` (`CLOCK_MONOTONIC`) around `begin_frame`, `draw`, `end_frame`, and swap.
3. **GPU frame timing:** Non-stalling ring of 3–4 `GL_TIME_ELAPSED` timer queries when `caps.has_timer_query` is true (reads frame `N - 3` only when `GL_QUERY_RESULT_AVAILABLE`).
4. **External profilers:**
   - CPU: `perf record` / `perf stat`, flamegraphs.
   - GPU / Frame inspection: RenderDoc (may require X11 platform hint if Wayland capture is unsupported in installed version), NVIDIA Nsight Graphics (if installed), Mesa Intel perf counters.
   - Memory / Leaks: Valgrind / ASan / LSan / `heaptrack`.

---

## 5. Optimization Methodology

1. **Correctness first:** Pass real-GL integration and pixel tests before optimizing.
2. **Measure against matched C/OpenGL baseline:** Quantify whether a hotspot is in Artha codegen, the C shim boundary, state validation, or the GPU driver itself.
3. **Identify the bottleneck:**
   - *CPU-bound (driver/draw overhead):* reduce draw calls, sort by pipeline/shader, batch geometry, use instancing / `base_vertex` / `multi_draw_indirect`.
   - *CPU-bound (ArthaGFX code):* inspect generated LLVM IR (`--emit-llvm`), check bounds-check/inlining behavior under `--opt=o2`/`o3`, reduce temporary copies.
   - *Bandwidth/upload-bound:* reduce vertex size, switch to `U16` indices where possible, test persistent mapping or staging rings.
   - *GPU-bound (fillrate/shader):* report honestly (not a library CPU overhead bug!).
4. **One change per benchmark run:** Record before/after raw numbers (median, p95, p99, CPU%, RSS) on **both** GPUs where applicable. Revert optimizations that add complexity without measurable gain.

---

## 6. Known Performance Watch Items for `arthac 0.2.0`

- **Bounds checks inside tight loops:** `StoreElem`/`LoadElem`/`SliceLoad` emit runtime traps unless LLVM eliminates them. Verify loop-level bounds-check elimination on math and mesh-building benchmarks under `--opt=o2`/`o3`.
- **C shim call boundary overhead:** Calling one C wrapper per draw/uniform in Phase 1–2 is fine for hundreds of calls/frame, but thousands of tiny `glUniform*` calls/frame can add up. Measure before batching uniforms into UBOs (prefer UBOs anyway!).
- **Struct copy semantics:** `Mat4` is 64 bytes (`Copy`). Confirm LLVM 23 inlines `Mat4.mul` without stack-spilling copies in `--opt=o2`/`o3`.
- **`f32` vs `f64` mistakes:** Ensure zero accidental `f64` promotions in hot loops (bare literals in `arthac 0.2.0` default to `f64`).
- **Compiler optimization flags:** Always benchmark `--opt=o2` and `--opt=o3` (and `--target-cpu=native` disclosed separately); never benchmark `--opt=dev`!
