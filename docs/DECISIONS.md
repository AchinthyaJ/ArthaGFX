# DECISIONS.md — Architectural Decision Records

> Status legend: `ACCEPTED` (ratified baseline), `PROPOSED` (recommended, ready for approval), `UNRESOLVED` (requires project owner decision before implementation), `DEFERRED` (postponed intentionally).

---

## ADR-GFX-001: Layered Architecture with Independent Platform Layer
- **Status:** `ACCEPTED`
- **Decision:** `Application -> High-Level API -> Graphics Core -> Backend -> Native API -> GPU`, with `artha.gfx.platform` independent of rendering and game logic. `math` has zero GPU/platform dependencies.
- **Alternatives considered:** Monolithic single-module library; game-engine-style scene/ECS stack.
- **Rationale:** Matches project scope (graphics library, not game engine), enables standalone math/platform reuse, and keeps OpenGL/Vulkan cleanly separated.
- **Trade-offs:** Slightly more module structure upfront; zero runtime overhead with static module routing.

## ADR-GFX-002: OpenGL 3.3 Core Profile Baseline + Runtime Capability Fast Paths
- **Status:** `ACCEPTED`
- **Decision:** Baseline is **OpenGL 3.3 Core Profile** (no legacy fixed-function). Newer features (DSA 4.5, `buffer_storage` 4.4, `tex_storage` 4.2, `attrib_binding` 4.3, `SSBO` 4.3, `MDI` 4.3, `KHR_debug` 4.3, `base_instance` 4.2, anisotropy) are enabled via runtime capability detection.
- **Alternatives considered:** GL 4.5+ only (drops older GPUs/some virtual drivers); GL 2.1/compatibility (legacy debt, terrible Vulkan transition).
- **Consequences:** Slightly more code in `backend.gl` for 3.3 fallbacks vs DSA fast paths, mitigated by clean helper functions.

## ADR-GFX-003: Pinned `arthac 0.2.0` + Minimal Scoped C Glue
- **Status:** `ACCEPTED`
- **Decision:** Pin `arthac 0.2.0` (`tag: v0.2.0`, commit `32f42b3`, LLVM 23.1.5). Write library logic in Artha. Permit minimal C glue (`native/artha_gfx_shim.c`) strictly for GL function loading, GLFW/GL debug callback trampolines + event ring buffer, and essential C ABI helpers missing in `arthac 0.2.0`.
- **Evidence:** Verified directly in `torsu` repo: `arthac 0.2.0` lacks function pointer types (`ast.rs:89`), `CallIndirect` (`ir/lib.rs:94`), callbacks, and mutable `static` globals.
- **Alternatives considered:** Large C/Rust rendering core (violates Artha-first objective); blocking all graphics work until `arthac` implements fn pointers/callbacks (stalls momentum).
- **Consequences:** ~200–350 LOC C shim for Phase 1–2; tracked exit path via compiler requirements `CR-02` and `CR-03`.

## ADR-GFX-004: Build & Link Strategy Under `arthac 0.2.0`
- **Status:** `PROPOSED` (see `UR-02`)
- **Decision:** Use `arthac --emit-obj` + `clang -fuse-ld=mold` linking `artha_gfx_shim.o -lglfw -lGL -lm -ldl` until `arthac` gains `-l`/`-L`/`-Wl,` linker flags (`CR-01`).
- **Evidence:** `artha-driver/src/lib.rs:334` invokes `clang` with zero `-l`/`-L` flags; `--emit-obj` is already implemented at line 140.

## ADR-GFX-005: GLFW 3.5+ Platform Layer (Wayland & X11)
- **Status:** `ACCEPTED`
- **Decision:** Use system GLFW `3.5+` (verified `3.5.1` installed locally) supporting Wayland and X11 runtime selection, HiDPI framebuffer sizes, and future `GLFW_NO_API` Vulkan surface creation.
- **Alternatives considered:** Raw `wayland-client` + `xlib`/`xcb` (high maintenance, duplicates GLFW); SDL3 (heavier footprint than needed for a pure graphics library).

## ADR-GFX-006: Minimal Custom GL Loader Over `<GL/glcorearb.h>`
- **Status:** `ACCEPTED`
- **Decision:** Load only the GL 3.3+ functions ArthaGFX uses via `glfwGetProcAddress` in `native/artha_gfx_shim.c` against system `<GL/glcorearb.h>`.
- **Alternatives considered:** GLEW (`libGLEW.so.2.3.1` installed, drags legacy symbols and Wayland/EGL core-profile quirks); GLAD/libepoxy (not installed locally; extra generator/runtime dependency).
- **Consequences:** Zero extra runtime library dependency; uniform Wayland/EGL and X11/GLX support; explicit audited symbol list.

## ADR-GFX-007: Typed 8-Byte Generation-Checked Resource Handles
- **Status:** `ACCEPTED`
- **Decision:** All GPU resources live in slot/generation pools owned by `Device`. Public references are distinct 8-byte `#[repr(C)]` `Copy` structs (`slot: u32`, `meta: u32` packing 8-bit `device_id` + 24-bit `generation`, `0` invalid sentinel, retiring slot on gen overflow instead of wrapping).
- **Evidence:** `arthac 0.2.0` rejects `Drop` elements in `T[]` (`E0412`) and lacks general fixed-array `Drop`.
- **Alternatives considered:** Raw GL `u32` IDs (allows stale/double-delete/type mixups); `Drop` wrapper structs holding `*mut Device` (unsound lifetime hazards).
- **Trade-offs:** ~16.7M create/destroy cycles per slot before permanent retirement; single array lookup + comparison overhead (O(1)).

## ADR-GFX-008: Strict Single-Threaded Context Affinity
- **Status:** `ACCEPTED`
- **Decision:** All `Window`, `Device`, `Renderer`, and pool calls must run on the creating thread (checked in Dev via `owner_thread_id`).
- **Evidence:** `arthac 0.2.0` lacks `Send`/`Sync`, `std.thread`, and `core.atomic`, and `str` refcounting is non-atomic (`STATUS.md`).

## ADR-GFX-009: Coordinate System & Matrix Layout
- **Status:** `ACCEPTED`
- **Decision:** Right-handed (`+X` right, `+Y` up, `-Z` forward), CCW front faces, column-major `Mat4` (`f32[16]`), column vectors (`P * V * M * v`), radians, `f32` precision. OpenGL uses `[-1, +1]` NDC (`perspective_gl_rh`); Vulkan reserves `[0, +1]` (`perspective_vk_rh`).
- **See `UR-04`** for optional unified `[0, +1]` depth discussion.

## ADR-GFX-010: GLSL Shaders Now, Offline SPIR-V for Future Vulkan
- **Status:** `ACCEPTED`
- **Decision:** `#version 330 core` GLSL for OpenGL milestone; no custom shader language. Future Vulkan uses GLSL → SPIR-V offline via `glslc`/`glslangValidator` (both already installed).

## ADR-GFX-011: Static Backend Dispatch in Hot Paths
- **Status:** `ACCEPTED`
- **Decision:** Route `core` operations to the OpenGL backend statically during Phases 1–3 (no per-draw vtable or dynamic dispatch). Re-evaluate runtime backend switching only when a second backend (Vulkan) actually ships.

## ADR-GFX-012: Strict Graphics-Library Scope Boundary
- **Status:** `ACCEPTED`
- **Decision:** No ECS, physics, audio, scene graph, asset format importers, UI toolkit, or voxel meshing/chunking/culling inside ArthaGFX.

---

## Unresolved Architectural Decisions (Require Owner Approval)

### `UR-01`: `Renderer` Ownership of `Window`
- **Option A (`PROPOSED` default in docs):** Keep `Window` and `Renderer` as separate locals (`Renderer.create(inout window, desc)`), matching the Section 7 pseudocode; protect against early `window.close()` with the C shim's `window_id` + `ctx_gen` alive table.
  - *Pro:* Matches familiar `window.poll_events()` / `window.is_open()` API ergonomics.
  - *Con:* Wrong manual close order is a *runtime* error (and relies on driver teardown rather than explicit `glDelete*`).
- **Option B:** `Renderer.create(sink Window, desc)` consumes `Window` by value, exposing `renderer.window()` / `renderer.poll_events()`.
  - *Pro:* Makes wrong destruction order **impossible at compile time** (`Renderer.drop()` explicitly deletes GL objects before dropping `Window`!).
  - *Con:* Changes the proposed public API example (`window` is moved into `renderer`).
- **Impact:** Public API signature & lifetime guarantee strength.

### `UR-02`: `arthac` Linker Flags vs External Build Script
- **Option A:** Add minimal `-l`/`-L`/`-Wl,` pass-through flags to `arthac` (`CR-01`) early in Phase 1.
  - *Pro:* Clean single-command `arthac` UX for every Artha native project.
  - *Con:* Requires a small PR in `torsu` repo.
- **Option B:** Keep `arthac 0.2.0` untouched and use a `build/` script (`arthac --emit-obj` + `clang -fuse-ld=mold`).
  - *Pro:* Zero compiler changes needed to reach first triangle.
  - *Con:* Every downstream app must duplicate or invoke the two-step link command.

### `UR-03`: C Shim Scope & Exit Timeline
- **Option A (`PROPOSED`):** Ship Phase 1–2 with ~200–350 LOC `native/artha_gfx_shim.c` (GL loader + callback ring buffer) and migrate pieces back to Artha when `CR-02`/`CR-03` land in `arthac`.
- **Option B:** Hold Phase 1 until `arthac` implements function pointers, `CallIndirect`, and `static` globals.
- **Impact:** Immediate Phase 1 schedule vs zero-C purity.

### `UR-04`: Unified `[0, +1]` Depth Range vs Per-Backend Projections
- **Option A (`PROPOSED`):** OpenGL uses `[-1, +1]` (`perspective_gl_rh`); Vulkan uses `[0, +1]` (`perspective_vk_rh`).
  - *Pro:* Works natively on strict GL 3.3 Core everywhere.
- **Option B:** Use `GL_ARB_clip_control` (GL 4.5 / extension) for `[0, +1]` + reverse-Z everywhere.
  - *Pro:* Better far-field depth precision (useful for voxel worlds) and identical GL/VK projection matrices.
  - *Con:* Breaks strict GL 3.3 baseline when the extension is absent.

### `UR-05`: Default Benchmark GPU on Hybrid Laptop
- Machine has **both** Intel UHD (Mesa `26.2.6-arch3.1`) and NVIDIA Quadro P620 (proprietary `580.196.07`). **Resolved in practice for Phase 3:** benchmarked on **both** GPUs (Intel UHD Wayland/EGL and Quadro P620 `prime-run` X11/GLX). Host `vulkaninfo` outside the sandbox confirmed **both** GPUs + `llvmpipe` are healthy Vulkan 1.4 devices with `dynamicRendering` and `synchronization2`. Note: `VK_LAYER_KHRONOS_validation` (`vulkan-validation-layers`) still needs to be installed before Phase 5.

### `UR-06`: When to Implement the Null Backend
- **Option A (`PROPOSED`):** Defer until Phase 2/3 (focus Phase 1 on real OpenGL triangle first).
- **Option B:** Build minimal null backend in Phase 1 alongside core handles so unit CI runs without a display immediately.

### `UR-07`: Constructor Ergonomics (`Window.open(...)` vs `Window(...)`)
- `arthac 0.2.0` requires named struct fields (`WindowDesc(width: 1280, ...)`) or factory methods (`Window.open(...)`). Decide whether to keep explicit `Result`-returning factory methods permanently (recommended for honest error handling) or later pursue compiler sugar for positional constructors (`CR-07`).
