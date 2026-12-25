# API.md — ArthaGFX Public API Specification

> **Status:** `PROPOSED` design specification (December 25, 2026). None of these APIs are implemented yet.  
> **Important:** `arthac 0.2.0` does **not** support positional struct constructors like `Window(1280, 720, "ArthaGFX")`, `interface` bounds, or function pointers. Examples below show **both** the aspirational target ergonomics and the exact syntax compilable under `arthac 0.2.0`.

---

## 1. Design Philosophy

1. **Simple by default, precise when needed:**
   - **High-level API (`artha.gfx` / `artha.gfx.render`):** Minimal boilerplate for windows, clear, meshes, materials, cameras, render targets, and frame submission.
   - **Low-level API (`artha.gfx.core`):** Explicit typed handles, buffer uploads/sub-updates, shader/pipeline creation, render passes, instanced draws, and capability inspection.
   - **Escape hatch (`artha.gfx.backend.gl.native`):** Opt-in access to raw GL object IDs (`u32`) for interop or specialized driver features.
2. **Explicit ownership & deterministic cleanup:** Resources own their GPU/OS backing and implement `fn drop(inout self)` plus an explicit idempotent `close(inout self)` method.
3. **Explicit recoverable errors:** Failable creation and compilation return `Result[T, GfxError]` — never silent nulls or hidden panics.
4. **Zero-copy input views:** Bulk uploads take non-escaping `Slice[T]` / `Slice[u8]`, avoiding extra CPU copies.

---

## 2. Target Example vs Verified `arthac 0.2.0` Syntax

### Aspirational Target API (requires future `arthac` constructor sugar / error ergonomics)

```python
import artha.gfx

fn main():
    Window window = Window(1280, 720, "ArthaGFX")
    Renderer renderer = Renderer(window, Backend.OpenGL)

    while(window.is_open()):
        renderer.begin_frame()
        renderer.clear(Color.Black)
        renderer.end_frame()

    renderer.close()
    window.close()
```

### Verified `arthac 0.2.0` Phase 1 API Shape (`IMPLEMENTED` Pattern)

```python
import artha.gfx.error
import artha.gfx.platform.key
import artha.gfx.platform
import artha.gfx.backend.gl

fn i32 main():
    WindowDesc wdesc = WindowDesc.create(1280, 720, "ArthaGFX")
    WindowOpenResult wres = Window.open(wdesc)
    if(!wres.ok):
        output(wres.error.message())
        return 1
    Window win = wres.take_window()

    GlLoadResult gres = GlContext.load(win, true)
    if(!gres.ok):
        output(gres.error.message())
        win.close()
        return 2
    GlContext gl = gres.ctx

    while(win.is_open()):
        win.poll_events()
        Extent2u fb = win.framebuffer_size()
        gl.set_viewport(0, 0, fb.width as i32, fb.height as i32)
        gl.clear_color(0.06f32, 0.08f32, 0.12f32, 1.0f32)
        win.swap_buffers()

    win.close()
    return 0
```

> **Verified `arthac 0.2.0` syntax & compiler notes (Dec 25, 2026):**
> 1. `arthac 0.2.0` requires named struct fields (`WindowDesc(width: 1280, ...)`) or factory methods (`WindowDesc.create(...)` — `default` is a reserved keyword!).
> 2. `Result[Window, GfxError]` hits `E0099` (enum with `Drop` field without custom `drop`), and `Result[(), GfxError]` segfaults `arthac 0.2.0` (`CR-10`). Phase 1 uses `WindowOpenResult.take_window()` (avoiding moving an owned `Drop` field out of a struct) and returns `GfxError` directly (`GfxError.none()` on success).
> 3. `match` branches use `case <pattern>:` (not `=>`).
> 4. **Lifetime note (`UR-01`):** `GlContext` stores `window_id` + `ctx_gen` validated against the C shim's alive table so closing `win` before calling GL functions cleanly returns `GfxErrorCode.ContextDestroyed` instead of crashing. See [DECISIONS.md](DECISIONS.md) (`UR-01`).

---

## 3. Error Model (`artha.gfx.error`)

```python
pub enum GfxError:
    InvalidArgument(str)
    PlatformInitFailed(str)
    WindowCreateFailed(str)
    ContextCreateFailed(str)
    UnsupportedBackend
    UnsupportedFeature(str)
    GlLoaderFailed(str)
    ShaderCompileFailed(str)
    ShaderLinkFailed(str)
    InvalidHandle
    ContextDestroyed
    WrongThread
    BufferOutOfBounds
    TextureFormatUnsupported
    FramebufferIncomplete
    OutOfMemory
    IoFailed(str)
```

> **Note (`arthac 0.2.0` `E0099`):** `enum`s containing `Drop` payload fields (`str`) require a custom `fn drop(inout self)` in `arthac 0.2.0`. In Phase 1, `GfxError` payloads may either be a `Copy` `GfxErrorCode` enum paired with a diagnostic buffer or implement an explicit `fn drop(inout self)` on `GfxError` (verified with `arthac --verify-ir` before writing the API!).

| Failure Category | Behavior |
|---|---|
| Recoverable runtime failure (window, context, shader compile, I/O, format) | Returns `Result[T, GfxError]`; never aborts silently. |
| Invalid/stale handle in **Dev** build | Traps or returns `Err(GfxError.InvalidHandle)` depending on API signature. |
| Invalid/stale handle in **Release** build | Returns `Err` for fallible calls; skips/no-ops safely inside draw calls without UB or crashing into arbitrary GL IDs. |
| Out-of-bounds buffer offset/size | Rejected immediately (`Err(GfxError.BufferOutOfBounds)`). |
| Calling GPU API after `window.close()` / `renderer.close()` | Rejected via context-alive generation check (`Err(GfxError.ContextDestroyed)`). |
| Double `close()` / `close()` followed by implicit `drop()` | **Idempotent safe no-op.** |

---

## 4. Platform Public API (`artha.gfx.platform`)

| Type / Function | Responsibility | Ownership & Notes |
|---|---|---|
| `WindowDesc` (`width`, `height`, `title`, `resizable`, `vsync`, `fullscreen`, `gl_major`, `gl_minor`, `debug_context`) | Window & context config | `Copy` (except `title` literal/slice config); defaults to 3.3 Core, `vsync: true`, resizable. |
| `Window.open(WindowDesc) -> Result[Window, GfxError]` | Initializes GLFW (refcounted), creates window + context | Single-owner non-`Copy` struct with `close()` and `drop()`. |
| `window.is_open() -> bool` | `!glfwWindowShouldClose` | Safe read; returns `false` if already closed. |
| `window.request_close()` | Signals close without destroying context | Allows clean frame teardown before `close()`. |
| `window.poll_events()` | Calls `glfwPollEvents()` + drains shim event ring buffer | Must run on main/context thread. |
| `window.next_event() -> Option[Event]` | Pops next queued resize/key/mouse/scroll/close event | Zero-allocation pop from fixed array/ring buffer. |
| `window.framebuffer_size() -> Extent2u` | Physical framebuffer pixels (HiDPI-aware) | Always use for `glViewport` and projection aspect ratio! |
| `window.window_size() -> Extent2u` | Logical screen coordinates | May differ from framebuffer size on HiDPI/Wayland. |
| `window.content_scale() -> Vec2` | Monitor DPI scale factor | `f32` X/Y scale. |
| `window.set_fullscreen(bool)` / `set_vsync(bool)` / `set_title(str)` / `set_cursor_mode(CursorMode)` | Window state control | `set_title` uses checked NUL-terminated conversion. |
| `window.key_down(Key) -> bool`, `mouse_button_down(MouseButton) -> bool`, `cursor_pos() -> Vec2` | Polling input state | Updated cleanly by `poll_events()`. |
| `window.swap_buffers()` | Swaps front/back buffers (`glfwSwapBuffers`) | Used directly by low-level `Device` loops; called by `Renderer.end_frame`. |
| `window.close()` | Idempotently destroys window & context, decrements GLFW init ref | Marks `window_id` dead in shim so late GPU calls fail cleanly. |

Full platform details: [PLATFORM.md](PLATFORM.md).

---

## 5. High-Level Rendering API (`artha.gfx` / `artha.gfx.render`)

| Type / Function | Responsibility | Ownership & Cleanup |
|---|---|---|
| `Backend` (`OpenGL`, reserved `Vulkan`) | Backend selector enum | `Copy`. Selecting `Backend.Vulkan` returns `Err(UnsupportedBackend)` until Jan 2027. |
| `Color` (`f32 r, g, b, a`) | Linear/display RGBA color + helpers (`Color.black()`, `white()`, `red()`, `rgba(...)`) | `Copy`, `#[repr(C)]`, 16 bytes. |
| `Renderer.create(inout Window, RendererDesc) -> Result[Renderer, GfxError]` | Loads GL functions, probes caps, creates `Device` & default state | Owns `Device` & GPU pools; idempotent `close()` + `drop()`. |
| `renderer.device() / core calls` | Access underlying `Device` for low-level buffers/shaders/pipelines | Non-escaping `inout` projection (no stored `&mut`). |
| `renderer.caps() -> BackendCaps` | Read detected GL version, limits, optional extensions | `Copy` struct. |
| `renderer.begin_frame(inout Window)` | Syncs framebuffer viewport on resize, resets per-frame counters | No heap allocations. |
| `renderer.clear(Color)` | Clears active target color (and depth if attached) | Uses cached clear color to avoid redundant calls. |
| `renderer.draw_mesh(Mesh, Material)` | Binds material shader/uniforms/textures and submits indexed or array draw | Validates handles; no allocations. |
| `renderer.end_frame(inout Window)` | Ends default pass, presents backbuffer (`swap_buffers`) | Updates frame counters (`draw_calls`, etc.). |
| `renderer.close()` | Destroys all owned GPU resources if context is still alive | Idempotent; safe before `drop()`. |
| `Mesh` | Owns `BufferHandle` (vertex), optional `BufferHandle` (index), `PipelineHandle`/layout metadata, `u32 count` | Destroyed via `renderer.destroy_mesh(inout mesh)` (no silent leaks!). |
| `Material` | Holds `ShaderHandle` + fixed/bounded uniform & texture slots | Destroyed via explicit release or owner cleanup. |
| `RenderTarget` | Owns `FramebufferHandle` + color/depth `TextureHandle`s | Resizable on window size change; destroyed explicitly via `Device`. |
| `Primitives` (`quad`, `cube`, `plane`, `axes`) | Basic debug/test geometry generators | Returns CPU vertex/index data or uploads directly via `Device`. |

> **Ownership note for `Mesh` / `Material` / `RenderTarget`:** Because GPU objects live inside `Device`'s pools and require an active GL context on destruction, `Mesh` holds **handles** (`Copy` IDs) rather than raw GL IDs or a hidden pointer to `Device`. Applications either release them explicitly (`device.destroy_buffer(h)`) or let `renderer.close()` bulk-destroy every live resource belonging to that `Device` in one deterministic sweep. This guarantees **zero leaked GL objects** and **zero post-context destruction**, even if a user forgets an individual `destroy_*` call! See [RESOURCES.md](RESOURCES.md).

---

## 6. Low-Level Graphics Core API (`artha.gfx.core`)

Designed for voxel engines, custom renderers, visualization tools, and performance-critical apps.

### Resource Creation & Destruction (via `Device`)

| Method | Returns / Effect | Error Cases |
|---|---|---|
| `create_buffer(inout self, BufferDesc, Slice[u8] initial)` | `Result[BufferHandle, GfxError]` | `InvalidArgument`, `OutOfMemory`, `ContextDestroyed` |
| `update_buffer(inout self, BufferHandle, usize offset, Slice[u8] data)` | `Result[(), GfxError]` | `InvalidHandle`, `BufferOutOfBounds`, `ContextDestroyed` |
| `destroy_buffer(inout self, BufferHandle)` | `Result[(), GfxError]` | `InvalidHandle` (double-destroy rejected cleanly) |
| `create_texture(inout self, TextureDesc, Slice[u8] pixels)` | `Result[TextureHandle, GfxError]` | `InvalidArgument`, `TextureFormatUnsupported`, `OutOfMemory` |
| `update_texture_2d(inout self, TextureHandle, Region2D, Slice[u8] pixels)` | `Result[(), GfxError]` | `InvalidHandle`, `BufferOutOfBounds` |
| `destroy_texture(inout self, TextureHandle)` | `Result[(), GfxError]` | `InvalidHandle` |
| `create_sampler(inout self, SamplerDesc)` | `Result[SamplerHandle, GfxError]` | `UnsupportedFeature` (e.g., anisotropy > max) |
| `destroy_sampler(inout self, SamplerHandle)` | `Result[(), GfxError]` | `InvalidHandle` |
| `create_shader(inout self, ShaderDesc)` | `Result[ShaderHandle, GfxError]` | `ShaderCompileFailed(log)`, `ShaderLinkFailed(log)` |
| `destroy_shader(inout self, ShaderHandle)` | `Result[(), GfxError]` | `InvalidHandle` |
| `create_pipeline(inout self, PipelineDesc)` | `Result[PipelineHandle, GfxError]` | `InvalidHandle` (shader), `InvalidArgument` (layout) |
| `destroy_pipeline(inout self, PipelineHandle)` | `Result[(), GfxError]` | `InvalidHandle` |
| `create_framebuffer(inout self, FramebufferDesc)` | `Result[FramebufferHandle, GfxError]` | `FramebufferIncomplete`, `InvalidHandle` |
| `destroy_framebuffer(inout self, FramebufferHandle)` | `Result[(), GfxError]` | `InvalidHandle` |

> **Storage Buffers (SSBOs):** `BufferUsage.Storage` is gated by `caps.has_ssbo` (`GL 4.3` / `GL_ARB_shader_storage_buffer_object`). On pure GL 3.3 drivers, creating an SSBO returns `Err(GfxError.UnsupportedFeature)`.

### Render Pass & Draw Submission

| Method | Purpose |
|---|---|
| `begin_pass(inout self, RenderPassDesc)` | Binds default (`FramebufferHandle.default()`) or offscreen FBO, sets viewport/scissor, performs clear. |
| `bind_pipeline(inout self, PipelineHandle)` | Diffs shader program, VAO vertex layout, blend, depth, cull, and polygon state via state cache. |
| `bind_vertex_buffer(inout self, u32 slot, BufferHandle, usize offset)` | Binds VBO to vertex layout slot. |
| `bind_index_buffer(inout self, BufferHandle, IndexType, usize offset)` | Binds `U16` or `U32` EBO. |
| `bind_uniform_buffer(inout self, u32 binding, BufferHandle, usize offset, usize size)` | Binds UBO range (`glBindBufferRange`). |
| `bind_storage_buffer(inout self, u32 binding, BufferHandle, usize offset, usize size)` | Binds SSBO range where `caps.has_ssbo` is true. |
| `bind_texture(inout self, u32 unit, TextureHandle, SamplerHandle)` | Binds texture + sampler (or texture default sampler) to unit. |
| `set_uniform_mat4` / `vec4` / `vec3` / `f32` / `i32` | Direct uniform update on active shader (cached location lookup). |
| `set_scissor(inout self, Rect2i)` / `set_viewport(inout self, Viewport)` | Dynamic scissor/viewport without pipeline recreation. |
| `draw(inout self, u32 vertex_count, u32 first_vertex)` | Non-indexed draw. |
| `draw_indexed(inout self, u32 index_count, u32 first_index, i32 base_vertex)` | Indexed draw (`base_vertex` uses `glDrawElementsBaseVertex`, core in GL 3.2+). |
| `draw_instanced(inout self, u32 vertex_count, u32 instance_count, u32 first_vertex)` | Instanced non-indexed draw. |
| `draw_indexed_instanced(inout self, u32 index_count, u32 instance_count, u32 first_index, i32 base_vertex)` | Instanced indexed draw (core in GL 3.1/3.2+). |
| `end_pass(inout self)` | Finalizes pass (resets/flushes debug group markers if enabled). |

> **Base instance note:** `first_instance != 0` requires `caps.has_base_instance` (`GL 4.2` / `GL_ARB_base_instance`). On GL 3.3 baseline, passing `first_instance != 0` returns `Err(UnsupportedFeature)` instead of silently ignoring it.

---

## 7. Minimal Low-Level Triangle Example (`arthac 0.2.0` Style)

```python
// Illustrative API contract — not yet compiled.
BufferHandle vbo = unwrap(device.create_buffer(
    BufferDesc.vertex(BufferUsage.Static, size_of::[Vertex]() * 3usize),
    vertices_bytes
))
ShaderHandle shader = unwrap(device.create_shader(ShaderDesc.glsl(vert_src, frag_src)))
PipelineHandle pipe = unwrap(device.create_pipeline(PipelineDesc.triangle(shader, vertex_layout)))

while(window.is_open()):
    window.poll_events()
    device.begin_pass(RenderPassDesc.clear_default(window.framebuffer_size(), Color.black()))
    device.bind_pipeline(pipe)
    device.bind_vertex_buffer(0u32, vbo, 0usize)
    device.draw(3u32, 0u32)
    device.end_pass()
    window.swap_buffers()
```

---

## 8. Advanced Backend Escape Hatch (`artha.gfx.backend.gl.native`)

For power users needing raw OpenGL interop (e.g., ImGui bindings, CUDA/VA-API interop, or custom extensions):

- `gl_buffer_id(Device, BufferHandle) -> Result[u32, GfxError]`
- `gl_texture_id(Device, TextureHandle) -> Result[u32, GfxError]`
- `gl_program_id(Device, ShaderHandle) -> Result[u32, GfxError]`
- `gl_framebuffer_id(Device, FramebufferHandle) -> Result[u32, GfxError]`
- `invalidate_state_cache(inout Device)` — **mandatory** after issuing external raw GL calls so ArthaGFX's shadowed state cache does not drift!

All functions returning or mutating native GL objects require callers to respect context affinity and document unsafe invariants.

---

## 9. API Stability Policy

Pre-1.0, public APIs are **unstable** and may evolve as Phase 2–4 (especially the voxel engine) uncover real ergonomics or performance needs. Every breaking change must update `API.md` and `DECISIONS.md`.
