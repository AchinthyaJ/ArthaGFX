# AGENTS.md — ArthaGFX Development Rules

Mandatory engineering rules, architectural boundaries, compiler constraints, and verification standards for anyone (human or AI agent) working in this repository.

## 1. Current Project Phase & Compiler Baseline

- **Phase:** **Phases 1, 2 & 3 — `IMPLEMENTED` & verified** (Dec 25, 2026, Intel UHD Wayland/EGL + NVIDIA Quadro P620 `prime-run` X11/GLX); Phase 4 (independent voxel engine) and Phase 5 (Vulkan, Jan 2027) not started yet.
- **Pinned compiler:** `arthac 0.2.0` (`llvm-23.1.5-c-api`, repository tag `v0.2.0`, commit `32f42b3`, x86-64 Linux).
- **Never assume proposed Artha features exist.** Before using a language construct, verify it against `torsu` source/tests or compile a minimal probe with `arthac --verify-ir`.
- **Current verified host tools:** `gcc 16.2.1`, `clang 23.1.5`, `cmake 4.5.0`, `ninja`, `pkg-config`, `mold`/`ld.lld`, GLFW `3.5.1`, GLVND `libGL.so.1`, `libEGL.so.1`, Wayland `1.26.0`, X11 `1.8.14`, Vulkan loader `1.4.363`, `glslc`, `glslangValidator`, `spirv-val`.

## 2. Artha-First Implementation Policy

1. **Write all library logic in Artha** (`src/artha/gfx/...`) wherever `arthac 0.2.0` supports the required semantics.
2. **Permitted minimal C glue (`native/artha_gfx_shim.c`):** ONLY functionality impossible in `arthac 0.2.0`:
   - Loading OpenGL core/extension function pointers via `glfwGetProcAddress` and exposing direct C entry points (required because `arthac 0.2.0` lacks function pointer types and indirect calls).
   - Registering GLFW C callbacks (framebuffer resize, key, mouse, scroll, cursor, error) and pushing events into a fixed C ring buffer polled from Artha (required because `arthac 0.2.0` lacks callbacks and mutable module-level `static` globals).
   - Registering `glDebugMessageCallback` when `GL_KHR_debug` is available.
   - Thin ABI helpers **only** where a C header requires macros, variadics, or structs unsupported by `arthac`.
3. **Forbidden in C glue:** resource pools, handle tables, rendering state machines, math, camera logic, mesh building, shader caching, batching, or application helpers.
4. **No permanent Rust or C rewrite** of ArthaGFX internals. If a compiler gap blocks an Artha implementation, document it as an `arthac` requirement in [docs/ROADMAP.md](docs/ROADMAP.md) and [docs/DECISIONS.md](docs/DECISIONS.md).
5. **No third-party GL loader dependencies** (do not add GLEW, GLAD, or libepoxy) unless an ADR overrides `ADR-GFX-006`.

## 3. Architectural Boundaries (Strict)

1. **ArthaGFX is a graphics library, not a game engine.** Do NOT add ECS, physics, audio, input-action mapping, scene graphs, asset-format importers (glTF/FBX/OBJ), UI widget frameworks, or voxel meshing/chunking/culling.
2. **Layering rule:** Dependencies flow strictly downward:
   `Application -> High-Level API -> Graphics Core -> Backend -> Native API -> GPU`.
   `Platform` is independent of rendering and game logic.
3. **Backend isolation:** Backend-independent modules (`math`, `core` types/handles, `high-level` abstractions) MUST NOT import raw OpenGL enums, GL header constants, or `gl*` functions directly.
4. **No premature Vulkan monolith:** Do NOT implement Vulkan during the OpenGL milestone, and do NOT force OpenGL 3.3 into emulated Vulkan command buffers or descriptor heaps.
5. **No legacy fixed-function OpenGL:** Never call `glBegin`/`glEnd`, `glMatrixMode`, `glLight*`, or compatibility-profile APIs. Baseline is **OpenGL 3.3 Core Profile**.
6. **Single-threaded affinity:** `arthac 0.2.0` has no `Send`/`Sync` or atomics. Every window, context, device, and GPU resource operation MUST run on the thread that created the context.

## 4. Verified `arthac 0.2.0` Coding Rules

- Use **`ADR-017` indentation syntax**: colons + 4 spaces, no `{}` blocks or `;` terminators.
- Use **type-first declarations** (`Window win = ...`, `f32 x = 0.0f32`), **named struct literals** (`Point(x: 1.0f32, y: 2.0f32)`), and `fn RetType name(...)` signatures.
- Suffix all graphics floating-point literals with `f32` (bare literals default to `f64`).
- Wrap every `extern "C"` call, raw pointer dereference, and pointer arithmetic in an explicit `unsafe:` block with a comment stating the precondition.
- Never pass a `str` variable directly to an `extern "C"` `*const u8` parameter: `str` is a 24-byte refcounted handle and is **not** NUL-terminated. Only string **literals** lower to NUL-terminated `*const u8`; runtime strings must convert via a checked NUL-terminated helper.
- Never store `Slice[T]` / `MutSlice[T]` inside structs or growable arrays (`E0410`), and never put `Drop` types inside `T[]` (`E0412`). Store typed `Copy` handles (`BufferHandle`, etc.) instead.
- Always mark FFI structs `#[repr(C)]`. Default `#[repr(artha)]` reorders fields.
- Check `Drop` ordering carefully: `arthac 0.2.0` drops block locals in **reverse declaration order**, while dropping a struct invokes `struct.drop()` **first** and then drops `NEEDS_DROP` fields in **forward declaration order**.
- Avoid `Result[(), E]` (unit `()` payload in a generic enum **segfaults `arthac 0.2.0`**); return `GfxError` directly (`GfxError.none()` on success).
- Avoid `match` arm `=>`; `ADR-017` requires `case <pattern>:` blocks. Never name methods `default` (`KwDefault`).
- Escape literal `{` and `}` inside double-quoted strings (e.g., inline GLSL) as `{{` / `}}` because `{...}` triggers string interpolation.
- Avoid large array repeat literals like `[0u8; 16384]` (expands to 16k stores in AIR/LLVM); use `calloc`/`free` for scratch/texture buffers.
- In `arthac 0.2.0`, `inout` receivers/arguments and `addr_of(...)` require a **local variable place** (not nested field projections like `self.state.foo()` or `addr_of(s.gl_id)`).
- Always compile tests and CI checks with `--verify-ir` across `dev` and `o2`/`o3`.

## 5. Resource Safety & Error Handling Rules

- **No silent failures.** Recoverable initialization, shader, I/O, and resize failures MUST return `Result[T, GfxError]`.
- **No double-destruction, use-after-destroy, or stale handles.** All GPU objects use typed generation-checked handles (`slot`, `gen` with `device_id` tag and `0` as invalid sentinel).
- **No leaks.** Every allocated GL object, GLFW window, and C buffer must have a deterministic `close()` / `drop()` path verified under leak checking.
- **No GPU calls after context destruction.** Track window/context liveness explicitly via generation/alive guards.

## 6. Performance Rules

- **No heap allocation in steady-state render loops** (`begin_frame` through `end_frame`).
- **No redundant state changes** (cache bound program, VAO, framebuffer, active texture units, blend/depth/cull state).
- **No dynamic dispatch in hot draw paths.**
- **No mandatory `glFinish()` or synchronous `glGetError()` in release render loops.** Drain GL errors via `GL_KHR_debug` (when available) or gated debug builds.
- **Profile before optimizing.** Never claim "zero overhead" or apply speculative optimizations (SIMD, custom allocators, persistent mapping) without reproducible before/after benchmarks per [docs/BENCHMARKS.md](docs/BENCHMARKS.md).

## 7. Testing & Verification Requirements

- Unit tests may use a future null backend or pure-Artha logic tests, **never** counting a stub/mock as successful native rendering.
- Every rendering feature requires an integration test running against a real OpenGL 3.3+ core context (verifying GL errors, resource cleanup, and pixel output where applicable).
- Every change touching C glue or `#[repr(C)]` structs requires an ABI layout/roundtrip test compiled against `clang` (with ASan/UBSan on host tests where practical).
- Never delete or skip a failing test to make a check green.

## 8. Documentation Honesty & Sync Rules

- Mark every feature honestly: `IMPLEMENTED`, `PROPOSED`, `DEFERRED`, `MISSING`, or `UNRESOLVED`.
- Never advertise unimplemented APIs or planned Vulkan support as working.
- Any change to architecture, public API, handle layout, math conventions, compiler requirements, or milestones MUST update the corresponding doc(s) and [docs/DECISIONS.md](docs/DECISIONS.md) in the same change.
- Resolve doc conflicts using priority order: **Correctness & Soundness > `ACCEPTED` ADRs > Measured Evidence > Simplicity & Performance > Convenience**.
