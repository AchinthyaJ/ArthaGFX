# ROADMAP.md — Dependency-Ordered Implementation Plan

> **Status:** `PROPOSED` plan (December 25, 2026). **Implementation has not started.**  
> Follow dependency order strictly — do not start a step whose prerequisite acceptance gate has not passed.

---

## Dependency Overview

```mermaid
flowchart TD
    P0["Pre-Flight: Resolve UR-01..UR-03, Verify Host GPU/ICD"]
    P1A["1A: Minimal C Shim + ABI Probe (GLFW + GL 3.3 Loader)"]
    P1B["1B: Build Script / CR-01 Link Step"]
    P1C["1C: Platform Window + Event Ring Buffer"]
    P1D["1D: GL Clear & First Triangle (Phase 1 Exit Gate)"]
    P2A["2A: Math Module (Vec/Mat/Quat/Camera + libm)"]
    P2B["2B: Typed Handles, Pools & State Cache"]
    P2C["2C: Buffers, Shaders, Textures, Samplers & Pipelines"]
    P2D["2D: Indexed Textured Cube + Camera (Phase 2 Exit Gate)"]
    P3A["3A: Instancing, Dynamic Uploads & Batching Helper"]
    P3B["3B: C/GL Reference Suite & Benchmarks (Intel + NVIDIA)"]
    P3C["3C: Stress, Resize, Leak & Null-Backend Eval (Phase 3 Gate)"]
    P4["Phase 4: Independent Voxel Engine Integration"]
    P5["Phase 5 (Jan 2027): Vulkan Backend Bring-up"]

    P0 --> P1A
    P0 --> P1B
    P1A --> P1C
    P1B --> P1C
    P1C --> P1D
    P1D --> P2A
    P1D --> P2B
    P2B --> P2C
    P2A --> P2D
    P2C --> P2D
    P2D --> P3A
    P2D --> P3B
    P3A --> P3B
    P3B --> P3C
    P3C --> P4
    P4 -. "Informed by real app" .-> P5
```

---

## Phase 1 — OpenGL Foundation (`IMPLEMENTED` & Verified 2026-12-25)

### Steps
1. **Resolve blocking decisions:** Owner signs off on `UR-01` (Window ownership), `UR-02` (`--emit-obj` + `clang` vs `CR-01`), and `UR-03` (minimal C shim scope).
2. **ABI & toolchain probe (`1B`):** Verify `arthac --emit-obj` + `clang -fuse-ld=mold` links a trivial Artha `main()` with a C object and `-lglfw -lGL -lm -ldl`.
3. **Minimal C shim (`1A`):** Implement `native/artha_gfx_shim.{h,c}` containing *only*:
   - Refcounted GLFW init/terminate + error buffer.
   - Fixed window alive table (`window_id`, `ctx_gen`, `owner_thread_id`).
   - GLFW callbacks → 1024-entry `ArthaRawEvent` ring buffer.
   - Minimal GL 3.3 Core loader over `<GL/glcorearb.h>` using `glfwGetProcAddress` (clear, viewport, VBO, VAO, shader, program, drawArrays, getError, debug callback) + `glGetIntegerv`/`glGetStringi` cap query.
4. **Platform wrapper (`1C`):** `artha.gfx.platform` (`WindowDesc`, `Window.open`, `poll_events`, `next_event`, `framebuffer_size`, `is_open`, `close`, `drop`).
5. **Minimal GL core + clear (`1D-a`):** `artha.gfx.error`, minimal `backend.gl`, open `1280×720` GL 3.3 Core window, clear to solid color, swap buffers, exit cleanly on close/Esc.
6. **First triangle (`1D-b`):** Upload 3-vertex RGB triangle VBO, bind VAO, compile/link `#version 330 core` GLSL shader, draw 3 vertices, verify pixels via `glReadPixels`, verify 0 GL errors & clean shutdown.

### Acceptance Criteria (Phase 1 Exit Gate)
- `examples/02_triangle` compiles with `arthac --verify-ir` in both `--opt=dev` and `--opt=o2`.
- Works natively on Wayland (Hyprland) **and** X11 (`xvfb-run` or forced `GLFW_PLATFORM_X11`).
- 0 GL errors (`GL_KHR_debug` / `glGetError`), clean `glReadPixels` check on triangle center + background.
- 20× repeated open/clear/close cycles succeed with zero leaks (LSan/Valgrind) and zero crashes.

### Minimum Work Required to Render the First Triangle
Only these 6 small pieces are strictly needed:
1. Build script (`arthac --emit-obj` + `clang -fuse-ld=mold ... -lglfw -lGL -lm -ldl`).
2. Minimal `artha_gfx_shim.{h,c}` (~150–250 LOC: GLFW init/window/close/poll/swap + ~15 GL 3.3 functions loaded via `glfwGetProcAddress`).
3. Thin `platform/glfw_ffi.artha` + `Window` struct.
4. Thin `backend/gl/gl_ffi.artha` bindings.
5. `examples/02_triangle/main.artha` (inline vertices + GLSL 3.30 vert/frag strings).
6. Cleanup calls (`glDeleteProgram`, `glDeleteBuffers`, `glDeleteVertexArrays`, `glfwDestroyWindow`, `glfwTerminate`).
*(Full handle pools, math library, materials, textures, benchmarks, and state cache are NOT needed to render the first triangle!)*

---

## Phase 2 — Core 3D Rendering (`IMPLEMENTED` & Verified 2026-12-25)

### Steps
1. **`artha.gfx.math`:** `Vec2/3/4`, `Mat3/4` (column-major), `Quat`, `Aabb`/`Sphere`/`Frustum`, `look_at_rh`, `perspective_gl_rh`, `perspective_vk_rh`, `ortho_*`, `libm` bindings + Tier 1 unit tests.
2. **Handles, pools & state cache:** 8-byte typed generation-checked handles (`RESOURCES.md`), slot pools with gen retirement, `GlState` shadowed cache (`OPENGL.md`), `BackendCaps` probing, `RenderPassDesc` + default/offscreen FBOs.
3. **Full core resource types:** Vertex/index/uniform buffers (with bounds & alignment checks), textures & samplers (`RGBA8`, `SRGB8_ALPHA8`, `R8`, `DEPTH24_STENCIL8`, `DEPTH32F`), GLSL shaders with info-log diagnostics & cached uniform locations, pipelines/VAOs, explicit `Drop` & `close()` cleanup.
4. **High-level API (`artha.gfx.render`):** `Renderer`, `Color`, `Mesh`, `Material`, `RenderTarget`, `Primitives.cube()`, `Camera`.
5. **Indexed textured cube example:** `examples/03_cube` with interactive camera, depth testing, texture sampling, and HiDPI-aware resize.

### Acceptance Criteria (Phase 2 Exit Gate)
- All Tier 1 math & handle tests pass; Tier 2 ABI & `std140` layout tests pass against `clang` (ASan/UBSan).
- Tier 4 real-GL tests pass for shader error reporting, invalid/stale handles, buffer bounds, reverse `window.close()` guard, FBO completeness, resize-to-zero, and textured cube pixel checks.
- `live_* == 0` on clean exit.

---

## Phase 3 — Performance, Benchmarking & Stability (`IMPLEMENTED` & Verified 2026-12-25)

### Steps
1. **Advanced GL features (capability-gated):** Instanced rendering (`glDrawElementsInstancedBaseVertex` + divisor), `base_vertex`, dynamic upload modes (`SubData` vs orphaning vs `GL_ARB_buffer_storage` persistent map), DSA fast paths (`has_dsa`), `GL_ARB_texture_storage`, `GL_TIME_ELAPSED` timer queries, SSBOs (`has_ssbo`).
2. **Optional batching helper:** Backend-agnostic CPU geometry batching helper (never game/voxel-specific).
3. **Matched C/OpenGL reference benchmarks:** Implement `BM-01` through `BM-10` in both ArthaGFX and C/GL (`BENCHMARKS.md`), measuring p50/p95/p99, GPU time, CPU%, RSS, startup, draws, and heap allocs on **both** Intel UHD and Quadro P620.
4. **Null backend evaluation (`UR-06`):** Prototype minimal headless null backend if CI speed/isolation warrants it.
5. **Stress & profiling pass:** Fix verified hotspots only; confirm zero steady-state heap allocations and clean Valgrind/LSan runs.

### Acceptance Criteria (Phase 3 Exit Gate)
- Published benchmark report disclosing hardware, drivers, VSync, and exact overhead vs C/OpenGL.
- 0 steady-state render-loop heap allocations confirmed.
- All Tier 1–5 tests green across Intel UHD and Quadro P620 (Wayland & X11).

---

## Phase 4 — Real-World Integration (Independent Voxel Engine)

- Build a **separate repository** for an original voxel engine consuming ArthaGFX as a dependency.
- Keep chunking, meshing, greedy/face culling, world streaming, and gameplay completely outside ArthaGFX.
- Log every missing graphics feature, ergonomic friction point, performance gap, and `arthac` compiler requirement discovered through real use.

---

## Phase 5 — Vulkan Backend (Target: January 2027 — Pre-Flight Verified 2026-12-25)

- Host ICD check complete: **Intel UHD (`1.4.354`)**, **NVIDIA Quadro P620 (`1.4.312`)**, and **llvmpipe (`1.4.354`)** are all healthy Vulkan 1.4 devices exposing `dynamicRendering`, `synchronization2`, and `timelineSemaphore`. Offline `glslc` → `spirv-val --target-env vulkan1.3` verified.
- **Remaining pre-flight item:** install `vulkan-validation-layers` (`VK_LAYER_KHRONOS_validation` currently missing) and disable implicit overlay layers during benchmarks (`VK_LOADER_LAYERS_DISABLE=~implicit~`).
- Reassess `arthac` status for `CR-01` (`-lvulkan`), `CR-02` (`fn(...)` + `CallIndirect`), and `CR-10` (`Result[(), E]` segfault).
- Staged bring-up (do **not** assume instant feature parity):
  1. Instance, debug messenger (`VK_LAYER_KHRONOS_validation`), physical/logical device, queues.
  2. `GLFW_NO_API` surface + swapchain + resize handling.
  3. SPIR-V offline shader workflow (`glslc`/`glslangValidator`).
  4. First Vulkan triangle (zero validation errors!).
  5. Memory sub-allocator, staging ring, deferred-deletion queue, textures, descriptors, indexed cube.
  6. Benchmarks comparing ArthaGFX OpenGL vs ArthaGFX Vulkan vs C/Vulkan.

---

## Key Risks & Mitigations

| Risk | Likelihood | Impact | Mitigation |
|---|---|---|---|
| `arthac 0.2.0` compiler bugs hit during larger codebase growth | Medium | High | Compile every step with `--verify-ir` (`dev` + `o2`); keep minimal repros for `torsu`. |
| C shim grows beyond minimal scope | Medium | Medium | Enforce `AGENTS.md` §2 code review rule: no pools, state machines, or math in C. |
| Hybrid GPU driver/ICD differences (Intel Mesa vs NVIDIA 580.x) | High | Medium | Log `GL_VENDOR`/`GL_RENDERER` on startup; test and benchmark both GPUs explicitly. |
| Wayland compositor quirks (resize 0×0, HiDPI, RenderDoc) | Medium | Medium | Handle `0×0` gracefully; keep `GLFW_PLATFORM_X11` runtime fallback. |
| Premature Vulkan abstraction slowing OpenGL milestone | Low | High | Follow `ADR-GFX-011`; keep GL backend clean and idiomatic until Phase 5. |
| Performance gap vs C/GL from `arthac` bounds checks / copies | Medium | Medium | Inspect LLVM IR (`--emit-llvm`) in Phase 3; report honestly; file `arthac` perf issues if needed. |
