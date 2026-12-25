# OPENGL.md — OpenGL Backend Architecture

> **Status:** `PROPOSED` primary backend (Phases 1–3). No backend code implemented yet.  
> **Baseline:** **OpenGL 3.3 Core Profile** (strictly no legacy fixed-function rendering).  
> **Upward fast paths:** Runtime capability detection enables newer core/ARB features (4.2–4.6) without breaking 3.3 Core compatibility.

---

## 1. Why OpenGL 3.3 Core as the Baseline

- **Broad hardware & driver support:** Works on Intel UHD (CometLake-H), NVIDIA Quadro P620, older GPUs, Mesa llvmpipe (CI software GL), and VMs.
- **Modern programmable pipeline:** Requires VAOs, shaders (`#version 330 core`), UBOs, instancing (`glDrawArraysInstanced`/`glDrawElementsInstanced`), `glDrawElementsBaseVertex`, timer queries, and sampler objects.
- **Zero legacy debt:** Eliminates `glBegin`/`glEnd`, matrix stacks, immediate mode, client-side vertex arrays, and compatibility-profile pitfalls.
- **Optimal stepping stone:** Clean resource abstractions map directly to GL objects while preparing honest concepts for Vulkan in January 2027.

---

## 2. Context Initialization & Function Loading

### Context Request
- `GLFW_CLIENT_API = GLFW_OPENGL_API`
- Default requested version: **3.3 Core** (optionally request highest core context such as 4.5/4.6 when user opts in via `WindowDesc`, or rely on Mesa/NVIDIA returning highest compatible core context >= 3.3 — **policy:** explicitly request `3.3` baseline in CI compatibility tests, and request `4.6` / fallback `4.5` -> `3.3`? **No — keep deterministic:** default `3.3 Core` with `GLFW_OPENGL_FORWARD_COMPAT = GLFW_TRUE`; on Mesa and NVIDIA Linux drivers, requesting `3.3 Core` commonly returns `4.6 Core` anyway! Read the **actual** context version via `glGetIntegerv(GL_MAJOR_VERSION / GL_MINOR_VERSION)` and probe extensions by name + version!).
- Debug context (`GLFW_OPENGL_DEBUG_CONTEXT = GLFW_TRUE`) enabled in Dev / test builds.

### Minimal Custom GL Loader (No GLEW / GLAD / Epoxy)
- Uses the system `<GL/glcorearb.h>` header (verified at `/usr/include/GL/glcorearb.h`).
- Loads **only** the subset of OpenGL functions ArthaGFX calls using `glfwGetProcAddress(name)` inside `native/artha_gfx_shim.c`.
- **Why not GLEW?** GLEW drags in `libGLEW.so.2.3.1`, legacy compatibility symbols, and historically awkward Wayland/EGL/Core-profile behavior (`glewExperimental`).
- **Why not GLAD/epoxy?** Not installed locally; a ~150–250 LOC hand-audited loader in `artha_gfx_shim.c` works identically on Wayland/EGL and X11/GLX, compiles in <0.1s, has zero extra runtime dependencies, and keeps an explicit inventory of every GL symbol required.
- **Startup validation:** Any missing required GL 3.3 Core entry point fails loudly with `GfxError.GlLoaderFailed(missing_symbol_name)`. Optional extension pointers remain `NULL` and are strictly guarded by `BackendCaps`.

---

## 3. Capability Detection (`artha.gfx.backend.gl.caps`)

At `Renderer.create` time, query `glGetIntegerv(GL_MAJOR_VERSION)`, `GL_MINOR_VERSION`, `GL_NUM_EXTENSIONS` + `glGetStringi(GL_EXTENSIONS, i)` (never deprecated `glGetString(GL_EXTENSIONS)`!), plus `GL_VENDOR`, `GL_RENDERER`, `GL_VERSION`, and hardware limits (`GL_MAX_TEXTURE_SIZE`, `GL_MAX_TEXTURE_IMAGE_UNITS`, `GL_MAX_UNIFORM_BLOCK_SIZE`, `GL_MAX_UNIFORM_BUFFER_BINDINGS`, `GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT`, `GL_MAX_VERTEX_ATTRIBS`, `GL_MAX_COLOR_ATTACHMENTS`, `GL_MAX_SAMPLES`).

| Capability Flag | Requirement | Used For | Fallback on GL 3.3 Baseline |
|---|---|---|---|
| `has_dsa` | GL 4.5 or `GL_ARB_direct_state_access` | Bindless object creation/updates (`glCreateBuffers`, `glNamedBufferSubData`, `glTextureSubImage2D`) | Classic bind-to-edit via shadowed state cache |
| `has_buffer_storage` | GL 4.4 or `GL_ARB_buffer_storage` | Immutable buffers + persistent coherent ring mapping for streaming uploads | `glBufferData(GL_DYNAMIC_DRAW)` + `glBufferSubData` / orphaning |
| `has_tex_storage` | GL 4.2 or `GL_ARB_texture_storage` | Immutable texture mip storage (`glTexStorage2D`) | `glTexImage2D` per mip level |
| `has_attrib_binding` | GL 4.3 or `GL_ARB_vertex_attrib_binding` | Separate vertex format from VBO bindings (reduces VAO churn) | Full VAO layout setup |
| `has_base_instance` | GL 4.2 or `GL_ARB_base_instance` | `glDrawElementsInstancedBaseVertexBaseInstance` | Reject `first_instance != 0` with `UnsupportedFeature` |
| `has_ssbo` | GL 4.3 or `GL_ARB_shader_storage_buffer_object` | Shader storage buffers (`BufferUsage.Storage`) | Return `UnsupportedFeature` |
| `has_mdi` | GL 4.3 or `GL_ARB_multi_draw_indirect` | Indirect/multi-draw batching (future Phase 3+) | Loop of `glDrawElementsInstancedBaseVertex` |
| `has_debug_output` | GL 4.3 or `GL_KHR_debug` | Async/sync driver error messages & debug markers | Gated `glGetError()` drain in Dev/tests |
| `has_timer_query` | GL 3.3 Core or `GL_ARB_timer_query` | Non-stalling GPU frame-time queries (`GL_TIME_ELAPSED`) | GPU frame time reported as `unavailable` |
| `has_anisotropy` | GL 4.6 or `GL_EXT_texture_filter_anisotropic` | Anisotropic sampler filtering (clamped to `GL_MAX_TEXTURE_MAX_ANISOTROPY`) | Clamp to `1.0` |
| `has_clip_control` | GL 4.5 or `GL_ARB_clip_control` | Optional `[0, +1]` NDC depth experiment (`UR-04`) | Standard GL `[-1, +1]` NDC depth |

---

## 4. Resource Mapping & Operations

### Buffers (`BufferPool`)
- Backed by GL buffer objects (`GLuint`).
- Usage hints mapped cleanly:
  - `Static` → `GL_STATIC_DRAW` (or immutable `glBufferStorage` flags `0` when `has_buffer_storage`).
  - `Dynamic` → `GL_DYNAMIC_DRAW` (or `GL_DYNAMIC_STORAGE_BIT` / mapped ring buffer in Phase 3).
  - `Stream` → `GL_STREAM_DRAW` (buffer orphaning / triple-buffered persistent ring in Phase 3).
- Targets: `Vertex` (`GL_ARRAY_BUFFER`), `Index` (`GL_ELEMENT_ARRAY_BUFFER`), `Uniform` (`GL_UNIFORM_BUFFER`), `Storage` (`GL_SHADER_STORAGE_BUFFER`, gated by `has_ssbo`).
- **Bounds checking:** Every `update_buffer` checks `offset + data.length <= buffer.size` on CPU **before** touching GL.
- **UBO alignment:** Record `GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT` (typically 256 bytes on NVIDIA, 64/32 on Intel) and validate offsets in `bind_uniform_buffer`.

### Textures & Samplers (`TexturePool`, `SamplerPool`)
- Initial formats (Phase 2): `RGBA8`, `SRGB8_ALPHA8`, `RGB8`, `R8`, `RG8`, `DEPTH24_STENCIL8`, `DEPTH32F`.
- Set `glPixelStorei(GL_UNPACK_ALIGNMENT, 1)` when uploading tightly packed 1/2/3-byte-per-pixel data (avoiding subtle row-stride corruption on odd widths!).
- Use `glTexStorage2D` when `has_tex_storage` is true, else `glTexImage2D`.
- Generate mipmaps via `glGenerateMipmap` (or DSA equivalent) when requested.
- **Samplers:** Separate `GLuint` sampler objects (core in GL 3.3!) bound with `glBindSampler(unit, sampler_id)` — cleanly mirrors Vulkan `VkSampler`.

### Shaders (`ShaderPool`)
- GLSL only (`#version 330 core` baseline; `#version 430 core` etc. opt-in when caps permit).
- Load vertex + fragment (optional geometry/compute later) sources.
- Always check `GL_COMPILE_STATUS` and `GL_LINK_STATUS`; on failure read `GL_INFO_LOG_LENGTH`, extract the full compiler/linker log into `GfxError.ShaderCompileFailed(log)` / `ShaderLinkFailed(log)`, and delete partial GL objects immediately (zero leak on compile failure!).
- Detach and delete individual shader stage objects right after successful link (keeps driver memory tidy).
- **Uniform location caching:** Query active uniform names/locations once at link time into a small lookup table per shader (no `glGetUniformLocation` string lookups inside the hot draw loop!).
- **Explicit bindings:** Require `layout(location = N)` for vertex attributes and `layout(binding = N)` (GL 4.2+) or `glUniformBlockBinding` (GL 3.3!) for UBOs.
- **Optional shader binary cache (`DEFERRED` to Phase 3+):** Only evaluate `GL_ARB_get_program_binary` if shader compilation benchmarks show it matters; always validate driver/version keys and fall back cleanly to source compilation.

### Pipelines & VAOs (`PipelinePool`)
- OpenGL 3.3 Core **requires** a VAO bound for every draw.
- Each `Pipeline` stores: `ShaderHandle`, fixed vertex attribute layout, primitive topology (`Triangles`, `Lines`, `Points`, etc.), blend state, depth state, cull/winding state (`CCW` front face default), and a cached `GLuint vao`.
- **VAO optimization note:** In Phase 1–2 baseline, each pipeline owns a VAO configured cleanly (with `glVertexAttribDivisor` for instanced attributes). When `has_attrib_binding` (GL 4.3+) is present, update VBO bindings via `glBindVertexBuffer` without re-specifying formats. On GL 3.3, track `(bound_vao, bound_vbo_slot[i], offset[i])` to skip redundant `glVertexAttribPointer` calls when the same buffer/offset is already bound!
- **Phase 1 triangle fast path:** Even a single triangle binds a real VAO, real VBO, and real `#version 330 core` shader.

### Framebuffers (`FramebufferPool`)
- `FramebufferHandle.default()` maps to GL framebuffer `0` (window backbuffer).
- Offscreen FBOs attach `TextureHandle` color/depth targets, verify `glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE`, and return `Err(GfxError.FramebufferIncomplete)` on failure while cleaning up the partial FBO.
- Track color/depth attachments carefully so destroying a texture attached to an active FBO is flagged or detaches cleanly (see [RESOURCES.md](RESOURCES.md)).

---

## 5. Shadowed GL State Cache (`artha.gfx.backend.gl.state`)

Because OpenGL is a global state machine with driver validation overhead on redundant binds, `GlState` mirrors the currently bound state inside `Device` (pure Artha, zero heap allocation):

- `bound_program: u32`
- `bound_vao: u32`
- `bound_fbo_draw: u32`, `bound_fbo_read: u32`
- `bound_array_buf: u32`, `bound_element_buf: u32`, `bound_ubo: u32[MAX_UBO_SLOTS]`
- `active_tex_unit: u32`, `bound_tex[MAX_TEX_UNITS]: u32`, `bound_sampler[MAX_TEX_UNITS]: u32`
- `viewport: Viewport`, `scissor_enabled: bool`, `scissor_rect: Rect2i`
- `clear_color: Color`
- `depth_test: bool`, `depth_write: bool`, `depth_func: u32`
- `cull_enabled: bool`, `cull_face: u32`, `front_face: u32`
- `blend_enabled: bool`, `blend_src_rgb/dst_rgb/src_a/dst_a: u32`

**Critical invariant:** Whenever an application uses the native GL escape hatch (`artha.gfx.backend.gl.native`), it **must** call `invalidate_state_cache(inout device)` afterwards so every shadowed field resets to sentinel/unknown values (`u32::MAX` / dirty flags).

---

## 6. Error Handling & Debug Diagnostics

- **With `GL_KHR_debug` (preferred in Dev/test):** Register C callback in `artha_gfx_shim.c` forwarding driver warnings/errors (filtering benign `NOTIFICATION` noise) into a small diagnostic ring buffer drained by Artha on frame boundaries or test assertions.
- **Without `GL_KHR_debug` (pure GL 3.3):** Drain `glGetError()` at resource creation boundaries and end-of-frame **only in Dev/test builds**.
- **Release builds:** Do **not** call `glGetError()` per draw or `glFinish()` in the render loop — both can serialize the GL command stream and tank frame times.

---

## 7. Optimization Strategy (Measure First!)

Planned in strict Phase 3 order — implement **only** after profiling against the matched C/OpenGL baseline in [BENCHMARKS.md](BENCHMARKS.md):

1. State-cache diffing (zero redundant binds/program switches).
2. Cached uniform locations (no per-draw string lookups).
3. Indexed drawing + `glDrawElementsBaseVertex` (avoids rebinding VBOs across sub-meshes).
4. Instanced rendering (`glDrawElementsInstancedBaseVertex` + `glVertexAttribDivisor`).
5. Dynamic upload strategies: benchmark `glBufferSubData` vs buffer orphaning (`glBufferData(NULL)` + write) vs `GL_ARB_buffer_storage` persistent coherent ring buffer on **both** Intel UHD and Quadro P620.
6. Explicit CPU-side geometry batching helper (optional, backend-agnostic — merges draw calls sharing a pipeline/material).
7. Multi-draw indirect (`GL_ARB_multi_draw_indirect`) evaluated **only** after Phase 3/4 profiling proves draw-call CPU overhead is a real bottleneck.

---

## 8. GPU Timing Queries

When `caps.has_timer_query` is true, use a **ring of 3–4 `GL_TIME_ELAPSED` query objects** (querying result from frame `N - 3` only when `GL_QUERY_RESULT_AVAILABLE == GL_TRUE`) so GPU frame-time measurement **never stalls** the CPU/GPU pipeline.

---

## 9. Planned Build & Link Commands (Phase 1, `arthac 0.2.0`)

Because `arthac 0.2.0` lacks `-l`/`-L` flags (`CR-01`), Phase 1 compiles with:

```sh
clang -O2 -c native/artha_gfx_shim.c -o build/artha_gfx_shim.o
ARTHA_STDLIB="$(pwd)/src" arthac examples/02_triangle/main.artha \
    --opt=o2 --verify-ir --emit-obj -o build/app.o
clang -fuse-ld=mold build/app.o build/artha_gfx_shim.o \
    -lglfw -lGL -lm -ldl -o build/triangle
```

Once `CR-01` lands in `arthac`, the two-step link collapses to a single `arthac` invocation.
