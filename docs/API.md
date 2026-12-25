# API Reference

Quick reference for the public ArthaGFX modules. All examples use `arthac 0.2.0` syntax.

> **Tip:** In Artha double-quoted strings (like inline GLSL), write `{{` and `}}` for literal braces, and add the `f32` suffix to graphics floats (`1.0f32`).

## Window & Input (`artha.gfx.platform`)

```python
WindowDesc desc = WindowDesc.create(1280, 720, "My App")
desc.resizable = true
desc.vsync = true
desc.fullscreen = false

WindowOpenResult wres = Window.open(desc)
Window win = wres.take_window()
```

Common methods on `Window`:

| Method | Purpose |
|---|---|
| `is_open()` | `false` after close button or `request_close()` |
| `poll_events()` | Pump OS window/input events |
| `pop_event(out_ev)` | Read queued event (`RawEvent`) |
| `framebuffer_size()` | Physical pixel size (use for viewport & aspect ratio) |
| `window_size()` | Logical window size |
| `content_scale()` | DPI scale (`Vec2f`) |
| `key_down(key)` / `mouse_button_down(btn)` | Polled keyboard/mouse state |
| `set_cursor_mode(mode)` | `CURSOR_NORMAL`, `CURSOR_HIDDEN`, `CURSOR_DISABLED` |
| `set_cursor_shape(shape)` | `CURSOR_SHAPE_ARROW`, `IBEAM`, `CROSSHAIR`, `HAND`, `HRESIZE`, `VRESIZE` |
| `set_present_mode(mode)` | `PRESENT_IMMEDIATE`, `PRESENT_FIFO`, `PRESENT_ADAPTIVE` |
| `set_title(title)` / `set_vsync(enabled)` | Update title or swap interval |
| `is_focused()` / `is_iconified()` | Window focus & minimize state |
| `set_clipboard_text(text)` / `clipboard_text_cstr()` | System clipboard access |
| `monitor_count()` / `primary_video_mode(out_vm)` | Display queries |
| `swap_buffers()` / `close()` | Present frame / destroy window |

## Graphics Device (`artha.gfx.backend.gl`)

```python
GlDeviceCreateMeta meta = GlDevice.init_for_window(win, false)
GlDevice dev = GlDevice.from_meta(meta)
// Always call dev.close() before win.close()
```

Inspect runtime capabilities via `dev.caps` (`major`, `minor`, `has_buffer_storage`, `has_ssbo`, `has_mdi`, `has_compute`, `has_program_binary`, `has_sync`, `max_texture_size`, `max_array_texture_layers`, `max_samples`, etc.).

### Buffers

```python
// Static/dynamic/stream vertex, index, uniform, storage, or draw-indirect buffer
Result[BufferHandle, GfxError] vbo = dev.create_buffer_raw(
    BufferDesc.vertex(BufferUsage.Static, byte_len), data_ptr, byte_len
)
dev.update_buffer_raw(buf, offset, data_ptr, data_len)
dev.orphan_and_update_buffer_raw(buf, data_ptr, data_len)

// Persistent coherent mapped buffer (GL 4.4 / ARB_buffer_storage)
Result[BufferHandle, GfxError] pbuf = dev.create_persistent_buffer(
    BufferDesc.vertex(BufferUsage.Stream, byte_len)
)
*mut u8 mapped = dev.persistent_ptr(buf)

dev.destroy_buffer(buf)
```

### Shaders & Uniforms

```python
str vs = "#version 330 core\nlayout(location=0) in vec3 aPos;\nuniform mat4 uMVP;\nvoid main(){{ gl_Position = uMVP * vec4(aPos, 1.0); }}\n"
str fs = "#version 330 core\nout vec4 FragColor;\nvoid main(){{ FragColor = vec4(1.0); }}\n"

Result[ShaderHandle, GfxError] sres = dev.create_shader(vs, fs)
i32 loc = dev.get_uniform_location(shader, "uMVP")

dev.set_uniform_mat4(shader, loc, mvp)
dev.set_uniform_mat3(shader, loc, mat9_ptr)
dev.set_uniform_f32(shader, loc, 1.0f32)
dev.set_uniform_i32(shader, loc, 0)
dev.set_uniform_u32(shader, loc, 1u32)
dev.set_uniform_vec2(shader, loc, x, y)
dev.set_uniform_vec3(shader, loc, x, y, z)
dev.set_uniform_vec4(shader, loc, x, y, z, w)
dev.set_uniform_i32_array(shader, loc, count, ptr)
dev.set_uniform_f32_array(shader, loc, count, ptr)
dev.bind_uniform_block(shader, "Globals", 0u32)
```

Optional GL 4.1+ / 4.3+ features (check `dev.caps` first):

- **Compute:** `create_compute_shader(src)`, `dispatch_compute(sh, gx, gy, gz)`, `memory_barrier(bits)`
- **Program binary cache:** `get_program_binary_size(sh)`, `get_program_binary_raw(...)`, `create_shader_from_binary_raw(...)`

### Textures & Samplers

Supported formats (`TextureFormat`): `RGBA8`, `SRGB8_ALPHA8`, `RGB8`, `R8`, `RG8`, `RGBA16F`, `RGBA32F`, `R16F`, `R32F`, `RG16F`, `R32UI`, `Depth24Stencil8`, `Depth32F`.

```python
// 2D texture + partial upload
dev.create_texture_raw(TextureDesc.rgba8(w, h, true), pixels_ptr, byte_len)
dev.update_texture_2d_raw(tex, x, y, w, h, pixels_ptr, byte_len)

// 2D texture array / 3D texture / cubemap
dev.create_texture_3d_raw(TextureType.Tex2DArray, w, h, layers, TextureFormat.RGBA8, true, ptr, len)
dev.update_texture_3d_raw(tex, x, y, z, w, h, d, ptr, len)
dev.create_texture_cube_raw(size, TextureFormat.RGBA8, true, faces_ptr, total_len)

// Samplers (basic & border/shadow compare)
dev.create_sampler(SamplerDesc.linear_repeat())
dev.create_sampler(SamplerDesc.nearest_clamp())
dev.create_sampler_ext(SamplerExtDesc.shadow_pcf())
dev.create_sampler_ext(SamplerExtDesc.linear_clamp_border(Color.black()))
```

### Pipelines & Dynamic State

```python
VertexLayout layout = VertexLayout.p3n3u2() // Float1..4, UByte4Norm, Short2/4, UShort2/4, Int1/2, UInt1/2
PipelineDesc pdesc = PipelineDesc.standard_3d(shader, layout)
// BlendMode: Opaque, Alpha, Additive, PremultipliedAlpha, Multiply
// CullMode:  None, Back, Front
// Topology:  Triangles, Lines, Points
Result[PipelineHandle, GfxError] pres = dev.create_pipeline(pdesc)
```

Dynamic state helpers inside/around a pass:

- `set_viewport(Viewport)` / `set_scissor(enabled, Rect2i)`
- `set_color_mask(ColorMask)`
- `set_stencil(StencilState)` / `clear_stencil(value)`
- `set_polygon_mode(PolygonMode)` / `set_polygon_offset(enabled, factor, units)` / `set_line_width(w)`
- `set_srgb_framebuffer(enabled)`

### Framebuffers, MSAA & Readback

```python
// Single color + depth
dev.create_framebuffer(FramebufferDesc(color_tex: ctex, depth_tex: dtex))

// Multiple Render Targets (up to 8 color attachments, optional layer index)
FramebufferMrtDesc mrt = FramebufferMrtDesc.empty().with_color(c0, -1).with_color(c1, -1).with_depth(dtex, -1)
dev.create_framebuffer_mrt(mrt)

// MSAA offscreen target + resolve
dev.create_framebuffer_msaa(w, h, TextureFormat.RGBA8, TextureFormat.Depth24Stencil8, 4)
dev.blit_framebuffer(msaa_fbo, dst_fbo, 0, 0, w, h, 0, 0, w, h, true, false, false)

// Pixel readback
dev.read_pixels_raw(fbo, 0, x, y, w, h, TextureFormat.RGBA8, out_ptr, out_len)
```

### Passes, Drawing & Fences

```python
dev.begin_pass(RenderPassDesc.clear_default(fbw, fbh, Color.dark_slate(), true))
dev.bind_pipeline(pipe)
dev.bind_texture(0u32, tex, samp)
dev.bind_vertex_buffer(vbo, 0usize)
dev.bind_index_buffer(ebo, IndexType.U16, 0usize)
dev.bind_instance_buffer(inst_vbo, inst_layout, 0usize)

dev.draw(vertex_count, first_vertex)
dev.draw_instanced(vertex_count, instance_count, first_vertex)
dev.draw_indexed(index_count, base_vertex)
dev.draw_indexed_instanced(index_count, instance_count, base_vertex)
dev.draw_arrays_indirect(cmd_buf, offset)
dev.draw_indexed_indirect(cmd_buf, offset)
dev.multi_draw_elements_indirect(cmd_buf, offset, draw_count, stride)
dev.end_pass()
win.swap_buffers()

// Explicit GPU fence sync
Result[SyncHandle, GfxError] fh = dev.create_fence()
SyncStatus st = dev.wait_fence(fence, 1000000000u64) // Signaled | Timeout | Failed
dev.destroy_fence(fence)
```

## High-Level Helpers (`artha.gfx.render`)

- `begin_default_frame(dev, win, color, clear_depth)` / `end_default_frame(dev, win)`
- `Camera` (`Camera.perspective`, `view_proj_gl`, `forward`, `right`)
- `Mesh` & `Material` (`draw_mesh_mvp`)
- `RenderTarget` (offscreen convenience wrapper)
- `VertexBatchP3N3U2` (CPU geometry batching)
- `InstanceRing4f` — multi-buffered persistent-coherent instance streaming ring with optional fence sync (`begin_frame_fenced`, `push`, `end_frame_fenced`, `close`)
