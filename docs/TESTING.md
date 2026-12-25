# TESTING.md — Testing & Reliability Strategy

> **Status:** `PROPOSED` test matrix (December 25, 2026). No tests exist yet (library not implemented).  
> **Non-negotiable rule:** A stub, mock, or null backend test MUST **never** count as proof of working native OpenGL rendering.

---

## 1. Test Tiers

| Tier | Scope | GPU Required? | What Passes Mean |
|---|---|---|---|
| **Tier 1: Pure Unit** | `artha.gfx.math`, handle packing/validation, descriptor bounds, error types, event ring buffer logic | No | Pure CPU/logic correctness |
| **Tier 2: ABI & C Shim** | `#[repr(C)]` struct sizes/offsets/alignment, `ArthaRawEvent`, handles, `Vec*`/`Mat*`, `std140` uniform structs, shim ring buffer overflow/alive table | No | Bidirectional Artha ↔ C ABI soundness (with ASan/UBSan on C side) |
| **Tier 3: Null Backend (Evaluate)** | Core command sequence, handle lifecycle, double-destroy, pool churn, invalid argument rejection | No | Backend-independent core contract (**NOT** rendering!) |
| **Tier 4: Real OpenGL Integration** | Actual GL 3.3+ Core context (hardware GPU or `xvfb-run` + Mesa llvmpipe in CI), real shaders, buffers, textures, FBOs, pixel readback | **Yes** | Real OpenGL driver behavior & output correctness |
| **Tier 5: Stress & Leak Validation** | Repeated init/shutdown cycles, 10k resource churn, resize storm, ASan/LSan/Valgrind | **Yes** (or Mesa) | Zero leaks, zero crashes, zero GL errors |

---

## 2. Required Test Matrix

| Area | Specific Cases Tested | Tier |
|---|---|---|
| **Resource creation & destruction** | Create/use/destroy every resource type; verify `live_* == 0` after `close()` | 3, 4 |
| **Double destruction & invalid handles** | Zero/default handle, wrong-type (compile-time), double `destroy_*`, use-after-destroy, stale ABA handle after slot reuse, cross-device handle (`device_id` mismatch) | 1, 3, 4 |
| **Generation overflow retirement** | Unit test slot saturation at `0x00FFFFFF` retires slot permanently without wrapping | 1 |
| **Buffer bounds & sizes** | Zero-byte buffer rejection, `offset + len > size`, integer overflow in `offset + len`, UBO alignment violation | 1, 3, 4 |
| **Incorrect shader source** | Vertex syntax error, fragment syntax error, link mismatch (varying name/type), verify full info log returned & zero partial GL object leak (`live_shaders == 0`) | 4 |
| **Window & framebuffer resizing** | Logical vs HiDPI framebuffer size, resize to `(0, 0)` minimize (no crash/division-by-zero), viewport tracks new extent, rapid resize storm | 4 |
| **Context lifetime & ordering** | Normal order (`renderer.close()` → `window.close()`), reverse order (`window.close()` → `renderer` call returns `ContextDestroyed` without crash), wrong-thread detection (`WrongThread`), implicit `Drop` cleanup | 4 |
| **Repeated init & shutdown** | Open/clear/close window + renderer **20× sequentially** in one process (verifies GLFW refcount, shim alive table reset, GL loader re-init) | 4, 5 |
| **Native ABI compatibility** | `offsetof` / `sizeof` assertions in C matching Artha `size_of` / `align_of` for every `#[repr(C)]` struct, SysV AMD64 roundtrip, `std140` layout check for UBO structs | 2 |
| **OpenGL error handling** | `GL_KHR_debug` callback captures injected invalid GL call; fallback `glGetError()` drain catches error on GL 3.3 path; normal frames emit **0** GL errors | 4 |
| **Memory leaks** | Valgrind / LeakSanitizer on C shim + Artha binary running Tier 4 create/render/destroy loop; verify `Device` live counters == 0 and no growing RSS across 20 cycles | 5 |
| **Graphics output correctness** | Offscreen FBO (or backbuffer) `glReadPixels` golden checks: solid clear color, centered RGB triangle pixel samples + background pixels, textured quad UV orientation (checks Y-flip!), indexed cube depth-testing occlusion (front face hides back face) | 4 |
| **Math correctness** | Identities, inverse × M == I, singular matrix rejected safely, `normalize_or_zero(0)` == 0 (no `NaN`), quat ↔ mat roundtrip, `look_at_rh`, `perspective_gl_rh` near/far map to `[-1, +1]`, `perspective_vk_rh` near/far map to `[0, +1]`, `Frustum` plane tests | 1 |
| **Backend-independent behavior** | Ensure `core`, `math`, `platform`, `render` compile with zero raw GL symbol imports; test `Backend.Vulkan` returns `Err(UnsupportedBackend)` cleanly | 1, 3 |
| **Compiler verification** | Every Artha test compiles with `--verify-ir` in **both** `--opt=dev` and `--opt=o2`/`o3` | All |

---

## 3. Headless / CI Execution Notes (Linux)

- **Local interactive (Hyprland Wayland):** Runs directly against native Wayland/EGL (test both Intel UHD default and NVIDIA Quadro P620 PRIME when verifying driver portability).
- **Headless CI (no physical display):**
  - `xvfb-run -a` (forces X11/GLX with Mesa `llvmpipe` software GL 3.3+ Core).
  - Or headless Wayland compositor (`weston --backend=headless-backend.so` / `cage`) to verify the Wayland/EGL path in CI too.
  - **Honesty disclosure:** Label software-GL (`llvmpipe`) CI runs as *GL functional correctness*, **never** as performance benchmarks!

---

## 4. Pixel Comparison Strategy

Avoid brittle byte-exact full-framebuffer PNG diffs across Intel/NVIDIA/llvmpipe drivers (minor MSAA/rounding differences cause false failures):
1. **Small deterministic probes:** Check center pixels and corners with a small channel tolerance (e.g., `±2` out of `255` for interpolated colors, `0` tolerance for flat clears).
2. **Golden image diffs (Phase 2+):** Save reference images at low resolution (e.g., `256×256` RGBA8) and compare per-pixel max delta + fraction of differing pixels.
3. **Never silently update goldens** without visually inspecting the diff.

---

## 5. Null Backend Evaluation

A minimal null backend (`artha.gfx.backend.null`, ~150–250 LOC Artha) is **recommended for evaluation in Phase 2/3** because it lets CI test:
- Pool slot/generation reuse, ABA safety, refcounting, bounds checking, and state-cache logic in milliseconds with zero display server.
- Backend-independent compilation of `artha.gfx` and `artha.gfx.core`.

However:
- **Do NOT build it before the first real OpenGL triangle** (keep Phase 1 laser-focused).
- **Null backend tests NEVER substitute for Tier 4 real-OpenGL integration tests.**
