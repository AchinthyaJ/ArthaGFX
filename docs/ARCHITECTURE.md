# ARCHITECTURE.md — ArthaGFX Architecture

> **Status:** `PROPOSED` design baseline (December 25, 2026). No library code has been implemented yet.  
> **Target compiler:** `arthac 0.2.0` (`tag: v0.2.0`, commit `32f42b3`, LLVM 23.1.5).

ArthaGFX is a layered, Artha-first, general-purpose graphics library targeting x86-64 Linux (Wayland and X11). Its initial backend is **OpenGL 3.3 Core Profile** (with runtime capability detection for newer OpenGL features), designed so a **Vulkan** backend can be added in January 2027 without rewriting application code or forcing OpenGL into a premature Vulkan-shaped abstraction.

---

## 1. Layered Architecture Overview

```mermaid
flowchart TD
    APP["Applications (Games, Voxel Engine, Desktop, OS UI, Viz)"]
    HL["High-Level Rendering API (artha.gfx)"]
    CORE["Graphics Core (artha.gfx.core)"]
    MATH["Mathematics (artha.gfx.math)"]
    PLAT["Platform Layer (artha.gfx.platform)"]
    GL["OpenGL Backend (artha.gfx.backend.gl)"]
    VK["Vulkan Backend (Planned Jan 2027)"]
    SHIM["Minimal C Glue (native/artha_gfx_shim.c)"]
    GLFW["GLFW 3.5+ (Wayland / X11)"]
    NATGL["Native OpenGL 3.3+ (GLVND / Mesa / NVIDIA)"]
    NATVK["Native Vulkan 1.4+ (Loader / ICD)"]
    GPU["GPU Hardware"]

    APP --> HL
    APP --> CORE
    APP --> MATH
    APP --> PLAT
    HL --> CORE
    HL --> MATH
    CORE --> GL
    CORE -. "Planned" .-> VK
    GL --> SHIM
    PLAT --> SHIM
    SHIM --> GLFW
    SHIM --> NATGL
    VK -. "Planned" .-> NATVK
    GLFW --> NATGL
    GLFW -. "Planned Surface" .-> NATVK
    NATGL --> GPU
    NATVK -. "Planned" .-> GPU
```

### Architectural Principles

1. **Strict upward-only isolation:** Applications may use the high-level API (`artha.gfx`), the graphics core (`artha.gfx.core`), `math`, and `platform` directly. High-level rendering **always** builds on top of `artha.gfx.core` — it never calls OpenGL directly.
2. **Independent platform layer:** `artha.gfx.platform` handles windows, displays, cursors, input events, DPI, and context/surface creation hooks. It contains zero rendering or game-engine concepts.
3. **Static dispatch in hot paths:** Because OpenGL is the sole implemented backend during Phases 1–3, `artha.gfx.core` routes operations to the selected backend via compile-time/static module calls (no vtable indirection per draw call). A backend selector enum (`Backend.OpenGL`, reserved `Backend.Vulkan`) defines the API boundary cleanly without adding per-draw runtime overhead.
4. **Honest native boundary:** OpenGL-specific state quirks (e.g., VAOs, bind-to-edit semantics, NDC depth `[-1, +1]`) remain inside `artha.gfx.backend.gl`. Advanced users can opt into backend-specific escape hatches through `artha.gfx.backend.gl.native` without polluting core abstractions.
5. **No game-engine features:** Meshing, chunking, frustum/occlusion culling pipelines, ECS, physics, audio, scene graphs, and asset loaders belong outside ArthaGFX.

---

## 2. Planned Repository & Module Layout

```text
GraphicsLib/
├── AGENTS.md, README.md                       # Root rules & overview
├── docs/                                      # Architecture, API, backend & plan docs
├── build/                                     # Build scripts (arthac --emit-obj + clang) [PROPOSED]
├── native/
│   ├── artha_gfx_shim.h                       # Minimal C glue header [PROPOSED]
│   └── artha_gfx_shim.c                       # GL loader + GLFW/debug callbacks + ring buffer [PROPOSED]
├── src/
│   └── artha/
│       └── gfx/
│           ├── mod.artha                      # Public facade (`import artha.gfx`) [PROPOSED]
│           ├── error.artha                    # GfxError enum & diagnostic formatting [PROPOSED]
│           ├── math/
│           │   ├── mod.artha
│           │   ├── vec.artha                  # Vec2, Vec3, Vec4 (f32)
│           │   ├── mat.artha                  # Mat3, Mat4 (column-major f32)
│           │   ├── quat.artha                 # Quat (f32)
│           │   ├── bounds.artha               # Aabb, Sphere, Frustum
│           │   ├── camera.artha               # View, perspective_gl_rh, perspective_vk_rh, ortho
│           │   └── libm.artha                 # Minimal extern "C" libm bindings
│           ├── platform/
│           │   ├── mod.artha                  # Window, Monitor, Event, Input state
│           │   ├── key.artha                  # Key, MouseButton, Modifiers enums
│           │   └── glfw_ffi.artha             # Direct extern "C" GLFW + shim event poll bindings
│           ├── core/
│           │   ├── mod.artha                  # Core facade
│           │   ├── handles.artha              # Typed 64-bit generation-checked handles
│           │   ├── types.artha                # Formats, usages, topologies, blend/depth/cull desc
│           │   ├── caps.artha                 # BackendCaps capability flags & limits
│           │   ├── device.artha               # Device resource creation/destruction/validation
│           │   └── cmd.artha                  # Pass/draw/upload operations (static backend route)
│           ├── backend/
│           │   └── gl/
│           │       ├── mod.artha              # OpenGL 3.3+ backend implementation
│           │       ├── gl_ffi.artha           # extern "C" declarations for artha_gfx_shim.c GL fns
│           │       ├── caps.artha             # GL version & extension probing
│           │       ├── state.artha            # Shadowed GL state cache (redundant-bind filter)
│           │       ├── pools.artha            # Slot/generation pools for GL buffers/textures/etc.
│           │       └── native.artha           # Advanced opt-in raw GL object ID access
│           └── render/
│               ├── mod.artha                  # High-level Renderer facade
│               ├── color.artha                # Color (RGBA f32 + common presets)
│               ├── mesh.artha                 # Mesh, VertexLayout, basic primitives
│               ├── material.artha             # Material (shader + uniforms + texture bindings)
│               ├── target.artha               # RenderTarget wrapper over framebuffer handles
│               └── camera.artha               # High-level Camera helper using math
├── tests/
│   ├── abi/                                   # #[repr(C)] layout & shim roundtrip tests
│   ├── unit/                                  # Math, handles, bounds, shader validation tests
│   └── integration/                           # Real OpenGL 3.3+ rendering & pixel-check tests
├── benchmarks/
│   ├── artha/                                 # ArthaGFX benchmark workloads
│   ├── ref_c_gl/                              # Matched direct C/OpenGL baselines
│   └── scripts/                               # Capture, stats (p50/p95/p99), disclosure scripts
└── examples/
    ├── 01_clear/                              # Window + clear
    ├── 02_triangle/                           # First triangle (Phase 1 exit gate)
    └── 03_cube/                               # Indexed textured cube + camera (Phase 2 exit gate)
```

> **Note on `import artha.gfx`:** Verified in `torsu/crates/artha-driver/src/lib.rs:207-246` — `arthac 0.2.0` resolves imports via `base_dir`, `ARTHA_STDLIB`, `./stdlib`, and ancestors of the compiler binary, checking `<parts>.artha` and `<parts>/mod.artha`. Setting `ARTHA_STDLIB=/path/to/GraphicsLib/src` enables `import artha.gfx` with zero compiler changes.

---

## 3. Module Dependency Graph

```mermaid
flowchart LR
    ERR["error"]
    MATH["math"]
    PLAT["platform"]
    HANDLES["core.handles"]
    TYPES["core.types"]
    CAPS["core.caps"]
    DEV["core.device"]
    GLBE["backend.gl"]
    RENDER["render"]
    FACADE["artha.gfx"]

    PLAT --> ERR
    TYPES --> ERR
    TYPES --> MATH
    CAPS --> TYPES
    HANDLES --> ERR
    GLBE --> ERR
    GLBE --> TYPES
    GLBE --> CAPS
    GLBE --> HANDLES
    GLBE --> PLAT
    DEV --> GLBE
    DEV --> HANDLES
    DEV --> TYPES
    DEV --> CAPS
    DEV --> PLAT
    RENDER --> DEV
    RENDER --> MATH
    RENDER --> PLAT
    FACADE --> RENDER
    FACADE --> DEV
    FACADE --> PLAT
    FACADE --> MATH
    FACADE --> ERR
```

Cycles are forbidden. `math` has zero dependency on `platform`, `core`, or any GPU backend so it can be reused standalone (e.g., headless tools or OS components).

---

## 4. Runtime Frame Data Flow

```mermaid
sequenceDiagram
    participant App as Application
    participant Plat as Platform (Window)
    participant HL as Renderer (High-Level)
    participant Core as Graphics Core / Device
    participant GL as OpenGL Backend + State Cache
    participant Shim as C Shim (GL + GLFW)
    participant GPU as GPU

    App->>Plat: poll_events()
    Plat->>Shim: glfwPollEvents() + drain ring buffer
    Shim-->>Plat: Resize / Key / Mouse / Scroll events
    App->>HL: begin_frame()
    HL->>Core: begin_pass(default_target, clear)
    Core->>GL: bind FBO 0, update viewport if resized
    GL->>Shim: glViewport / glBindFramebuffer (only if changed)
    App->>HL: draw(mesh, material)
    HL->>Core: bind_pipeline + bind_resources + draw_indexed
    Core->>GL: validate handles + diff shadowed state
    GL->>Shim: minimal glUseProgram / glBindVertexArray / glDrawElements
    Shim->>GPU: submit GL commands
    App->>HL: end_frame()
    HL->>Plat: swap_buffers()
    Plat->>Shim: glfwSwapBuffers(window)
    Shim->>GPU: present backbuffer
```

---

## 5. Compiler Capability Audit (`arthac 0.2.0`)

Verified directly against `/home/achinthyaj/Documents/Projects/Torsu/torsu` (`tag: v0.2.0`, commit `32f42b3`) on 2026-12-25.

| Capability | Status in `arthac 0.2.0` | Verified Evidence | ArthaGFX Strategy |
|---|---|---|---|
| C FFI (`extern "C"`) | `IMPLEMENTED` | `extern "C":` blocks, `#[no_mangle]`, bidirectional SysV AMD64 ABI (`tests/abi/abi_artha.artha` & `abi_c.c`). Requires `unsafe:`. No varargs. | Direct `extern "C"` bindings to GLFW, `libm`, and `artha_gfx_shim.c`. |
| External native library linking | `MISSING` | `artha-driver/src/lib.rs:334` invokes `clang` with zero `-l`/`-L` flags. `--emit-obj` **works** (line 140, omitted from `--help`). | Phase 1 uses `arthac --emit-obj` + `clang -fuse-ld=mold` linking `shim.o -lglfw -lGL -lm -ldl`. Track `-l`/`-L` compiler PR. |
| C-compatible structs (`#[repr(C)]`) | `IMPLEMENTED` | `ReprKind::C` verified bidirectionally in `tests/abi/` (1–24B, mixed int/float, `sret`). | Mark all FFI/GPU vertex/uniform structs `#[repr(C)]`. |
| Raw pointers | `IMPLEMENTED` | `*const T`, `*mut T`, `addr_of`/`addr_of_mut`, `.add`, `.offset`, `.is_null`, ptr↔int casts; deref/arith gated by `unsafe:`. | Used inside `platform`, `backend.gl`, and buffer upload internals. |
| Function pointers | `MISSING` | Not in `TypeAstKind` (`ast.rs:89`), `TypeKind` (`sema/lib.rs:54`), or `InstKind` (`ir/lib.rs:94`). No `CallIndirect`. | Load GL functions inside `artha_gfx_shim.c` and export direct C functions to Artha. |
| Callbacks (Artha → C) | `MISSING` | Depends on function pointer types and `CallIndirect`. | Register C trampolines in `artha_gfx_shim.c` pushing events into a fixed ring buffer polled from Artha. |
| C-compatible strings | `PARTIAL` | String **literals** lower to NUL-terminated `*const u8` (`ConstBytes` → `LLVMConstStringInContext`). Runtime `str` is a 24B refcounted handle (not NUL-terminated). | Convert runtime `str` titles/paths/GLSL sources via a checked pure-Artha helper (pattern from `stdlib/artha/fs.artha`). |
| Fixed arrays (`T[N]`, `[v; N]`) | `IMPLEMENTED` | Bounds-checked `LoadElem`/`StoreElem` (including `s.arr[i] = v`). Owning/`Drop` element arrays not yet supported. | Used for `Mat3`, `Mat4`, `Vec3`/`Vec4`, vertex/uniform PODs. |
| Growable arrays (`T[]`, `Vec[T]`) | `IMPLEMENTED` (Copy only) | `T[]` uses `prelude/ints.artha` (`i64` bounds-checked); owning/`Drop` elements rejected (`E0412`). `stdlib/artha/alloc/vec.artha` has `Vec[T]` with `Drop`. | Store `Copy` structs/PODs and typed `Copy` handles in pools — never `Drop` structs inside `T[]`. |
| Indexed array writes | `IMPLEMENTED` | `StoreElem`, `SliceStore`, `__set` on `T[]`, single-eval compound `a[f()] += v`. | Ready for mesh assembly, math, and pool updates. |
| Slices (`Slice[T]`, `MutSlice[T]`) | `IMPLEMENTED` (non-escaping) | `IS_COPY \| IS_NON_ESCAPING`, bounds-checked, `.length`, `.as_ptr()`, `.as_mut_ptr()`. Cannot be stored in structs (`E0410`). | Used as zero-copy upload/read parameters (`upload(Slice[u8])`), never stored in owning structs. |
| Ownership & `Drop` | `IMPLEMENTED` (caveats) | MVS (`ADR-006`), explicit `move` (`E0401`), `inout` exclusivity (`E0412`), reverse-order local drop. **Caveat:** `emit_drop_at_ptr` invokes `struct.drop()` *before* field drops (forward order). Enum `Drop` payloads need manual `drop` (`E0099`). | Explicit `close()` + `Drop` on `Window`/`Device`/`Renderer`, plus context-alive generation guard. |
| Module imports | `IMPLEMENTED` | `import a.b.c [as alias]`, private by default (`pub`), circular dedup, resolves via `base_dir` / `ARTHA_STDLIB`. | `ARTHA_STDLIB` points to `src/` for `import artha.gfx`. |
| Generic types | `IMPLEMENTED` (no `interface`) | Demand-driven deduplicated mono (`[T]`, `::[T]`, `impl[T]`, `size_of::[T]()`, `align_of::[T]()`). `interface` declarations rejected (`E0099`). | Distinct typed handle structs and generic `Copy` helpers; no trait/interface-bounded dispatch yet. |
| Threading & atomics | `MISSING` | `Send`/`Sync`, `std.thread`, and `core.atomic` absent (`STATUS.md`). `str` refcounting is non-atomic. | Strict single-threaded context affinity until compiler adds `Send`/`Sync` + atomics. |
| Mutable module globals (`static`) | `MISSING` | Not present in `ast.rs` or `parser.rs`. | Event ring buffer & GL proc table live in `artha_gfx_shim.c`; state lives in `Device`/`GlState`. |
| Floating-point math (`sqrt`/`sin`/`cos`) | `MISSING` | No `core.math` trig/sqrt module yet. | Bind standard `libm` `f32` functions via `extern "C"` (`-lm`). |

---

## 6. Explicit `arthac` Compiler Requirements (No Permanent C Workarounds)

| ID | Missing Feature | Why ArthaGFX Needs It | Priority | Current Mitigation |
|---|---|---|---|---|
| `CR-01` | `-l` / `-L` / `-Wl,` linker flags in `arthac` | Single-command builds linking `-lglfw -lGL -lm -ldl` | High (Phase 1) | `arthac --emit-obj` + `clang -fuse-ld=mold` script |
| `CR-02` | Function pointer types (`fn(...)`) + `CallIndirect` | Pure-Artha OpenGL proc dispatch table & Vulkan loader | High (Phase 2/3) | Direct C wrappers inside `artha_gfx_shim.c` |
| `CR-03` | C-callable callbacks (`extern "C" fn`) + `static` globals | Pure-Artha GLFW & `GL_KHR_debug` callbacks | Medium (Phase 2/3) | Fixed event ring buffer inside `artha_gfx_shim.c` |
| `CR-04` | `core.math` intrinsics (`sqrtf`, `sinf`, `cosf`, `fmaf`) | Eliminate `libm` FFI overhead & enable inlining | Medium (Phase 2) | `extern "C"` bindings to `libm` |
| `CR-05` | `Send`/`Sync` + `core.atomic` + atomic `str` refcounts | Background asset loading / Vulkan command recording | Low (Phase 5+) | Strict single-threaded context affinity |
| `CR-06` | `interface` bounds & dispatch | Cleaner generic backend/math interfaces | Low (Phase 4/5) | Concrete types + static module routing |
| `CR-07` | Positional/custom constructor sugar (optional) | Match concise `Window(1280, 720, "ArthaGFX")` target API | Low (Ergonomics) | Associated `Window.open(...)` / named struct literals |
| `CR-08` | C-string view/helper in `stdlib` | Zero-friction runtime `str` → `*const u8` | Low (Ergonomics) | Pure-Artha `to_cstr_checked` helper |
| `CR-09` | Document `--emit-obj` in `arthac --help` | Discoverability for native builds | Trivial | Already functional in `artha-cli/src/main.rs:44` |
| `CR-10` | Fix segfault on `Result[(), E]` (unit payload in generic enum) | Idiomatic fallible void return types | High (Phase 1 discovery) | Return `GfxError` directly (`GfxError.none()` on success) |
| `CR-11` | Raw string literals (`r"..."`) | Avoid `{{`/`}}` escaping for inline GLSL shaders | Low (Ergonomics) | Escape as `{{`/`}}` or load from `.vert`/`.frag` files |

---

## 7. Relationship to Future Backends

| Backend | Status | Notes |
|---|---|---|
| **OpenGL 3.3+ Core** | Primary milestone (Phases 1–3) | Baseline 3.3 Core; optional fast paths via capability detection (4.2–4.6 / ARB). |
| **Vulkan 1.4+** | Planned January 2027 (Phase 5) | Architecture leaves clean seam at `core` + `platform.create_vulkan_surface`. See [VULKAN.md](VULKAN.md). |
| **Null backend** | Evaluate (Phase 2/3) | Records/validates core calls without a GPU for CI. Must never count as real rendering verification. |
| **OpenGL ES 3.2** | `DEFERRED` | Host already has `glesv2 3.2`; low friction once GL 3.3 core backend stabilizes. |
| **Software renderer** | `DEFERRED` | Useful for freestanding OS components without GPU acceleration. |
| **WebGPU** | `DEFERRED` | Evaluate only if browser/WASM targets become relevant to Artha. |

---

## 8. Cross-References

- [API.md](API.md) — Public high-level and low-level APIs, real `arthac 0.2.0` syntax, ownership & error behavior.
- [PLATFORM.md](PLATFORM.md) — GLFW integration, Wayland/X11, input, DPI, context creation.
- [OPENGL.md](OPENGL.md) — OpenGL 3.3+ backend, function loader, capabilities, state cache, optimizations.
- [VULKAN.md](VULKAN.md) — January 2027 Vulkan integration architecture.
- [RESOURCES.md](RESOURCES.md) — Typed generation-checked handles, pools, lifetimes, thread affinity.
- [MATH.md](MATH.md) — Coordinate system, `f32` types, column-major layout, GL/VK projections.
- [PERFORMANCE.md](PERFORMANCE.md) & [BENCHMARKS.md](BENCHMARKS.md) — Performance rules, hardware baseline, reproducible C/GL comparisons.
- [TESTING.md](TESTING.md) — Unit, ABI, lifetime, real-GL integration, and leak testing.
- [DECISIONS.md](DECISIONS.md) & [ROADMAP.md](ROADMAP.md) — ADRs, unresolved decisions, dependency-ordered plan.
