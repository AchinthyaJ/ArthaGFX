# ArthaGFX

A general-purpose, low-overhead graphics library written primarily in [Artha](https://github.com/AchinthyaJ/Artha) for 3D games, voxel engines, desktop software, visualization tools, and native applications.

ArthaGFX targets **OpenGL 3.3+ Core Profile** on x86-64 Linux (Wayland and X11) with optional runtime fast paths for OpenGL 4.2–4.6 capabilities. A Vulkan backend is planned separately and is not yet implemented.

ArthaGFX is a graphics library, not a game engine. Scene graphs, ECS, physics, audio, asset importers, and voxel meshing/chunking belong in applications built on top of it.

## Overview

- **Platform (`artha.gfx.platform`)** — GLFW 3.5+ windowing, HiDPI framebuffer sizing and content scale, keyboard/mouse/cursor input, standard cursor shapes, focus/iconify queries, clipboard, monitor/video-mode queries, present-mode/fullscreen control, and a fixed-size polled event ring buffer (Wayland/EGL and X11/GLX).
- **Math (`artha.gfx.math`)** — Standalone right-handed, column-major `f32` math (`Vec2`, `Vec3`, `Vec4`, `Mat3`, `Mat4`, `Quat`, `Aabb`, `Sphere`, `Plane`, `Frustum`, `look_at_rh`, and OpenGL/Vulkan projection helpers).
- **Graphics Core (`artha.gfx.core`)** — Backend-independent descriptors, `BackendCaps`, `FrameStats`, `ColorMask`, `StencilState`, `BlendMode`, `PolygonMode`, `TextureType`, HDR/float/uint formats, packed/integer `VertexFormat`, indirect draw command structs, and 8-byte generation-checked typed handles (`BufferHandle`, `TextureHandle`, `SamplerHandle`, `ShaderHandle`, `PipelineHandle`, `FramebufferHandle`, `SyncHandle`).
- **OpenGL Backend (`artha.gfx.backend.gl`)** — Shadowed state cache (scissor, color mask, stencil, blend modes, polygon mode/offset, sRGB), `calloc`-backed slot pools with shader refcounting, buffers, 2D/2D-array/3D/cubemap/HDR textures, border/shadow-compare samplers, GLSL & optional compute shaders, program binary caching, uniforms (`f32`/`i32`/`u32`/`vec2`/`vec3`/`vec4`/`mat3`/`mat4`/arrays/UBOs/SSBOs), pipelines/VAOs (including integer attributes), MRT & MSAA framebuffers with blit/readback, fence sync, instanced and indirect/MDI draws, orphan and persistent coherent uploads (`GL_ARB_buffer_storage`), non-stalling `GL_TIME_ELAPSED` timer ring, and an opt-in native GL escape hatch.
- **High-Level Helpers (`artha.gfx.render`)** — `Camera`, `Mesh`, `Material`, `RenderTarget`, basic cube/checkerboard primitives, `VertexBatchP3N3U2` for CPU geometry batching, and fence-synced `InstanceRing4f` for multi-buffered persistent-coherent instanced streaming.

A minimal C shim (`native/artha_gfx_shim.{h,c}`) handles OpenGL function loading via `glfwGetProcAddress` and GLFW/`GL_KHR_debug` callback bridging where `arthac 0.2.0` lacks function pointers, callbacks, and mutable module globals. All pools, state tracking, math, and rendering logic live in Artha.

## Architecture

```text
Application
  -> High-Level Helpers  (artha.gfx.render)
  -> Graphics Core       (artha.gfx.core)
  -> Backend             (artha.gfx.backend.gl)
  -> Native Graphics API (OpenGL 3.3+ Core)
  -> GPU

Independent modules:
  - Platform  (artha.gfx.platform — GLFW 3.5+)
  - Math      (artha.gfx.math — f32, no GPU/platform deps)
```

## Requirements

- **Compiler:** `arthac 0.2.0` (LLVM 23.1.5 C API)
- **Toolchain:** `clang`, `make`, `mold` (or `ld.lld` / `ld`)
- **System libraries:** GLFW 3.5+, GLVND `libGL` (`<GL/glcorearb.h>`), `libm`, `libdl`, `libpthread` (Wayland and/or X11)

## Installing Globally

```sh
./install.sh
```

This builds `libartha_gfx_shim.a`, installs the `artha.gfx.*` modules, and puts the `artha-gfx` CLI helper in `~/.local/bin` so you can compile and run ArthaGFX programs from any directory:

```sh
artha-gfx build main.artha -o app
./app
# or build & run in one step
artha-gfx run main.artha --opt=o2
```

See [docs/GETTING_STARTED.md](docs/GETTING_STARTED.md) for prerequisites, custom prefixes, and uninstall instructions.

## Project Layout

```text
src/artha/gfx/   Library source (platform, math, core, OpenGL backend, render helpers)
native/          Minimal C shim for OpenGL loading & GLFW callbacks
examples/        Runnable examples (clear, triangle, cube, voxel demo)
tests/           Unit, ABI, and OpenGL integration tests
benchmarks/      Matched C/OpenGL vs ArthaGFX benchmarks and results
builds/          Generated build outputs (ignored by git)
docs/            User guides and API reference
install.sh       Global installer and `artha-gfx` helper generator
```

## Building & Running (From Source)

```sh
# Build all examples (clear, triangle, cube)
make all

# Run examples
./builds/clear
./builds/triangle
./builds/cube

# Build & run isolated voxel demo (camera/movement, texture atlas, chunk meshing)
make voxel
./builds/voxel
# Controls: WASD fly, Space/E up, Shift/Q down, Arrows or M/Tab mouse-look, R reset, Esc exit
```

### Tests

```sh
make test-unit          # Math, projection, handle packing, generation retirement
make test-abi           # #[repr(C)] layout & SysV AMD64 roundtrip (ASan + UBSan)
make test-integration   # Real OpenGL context, triangle pixels, shader errors, 20x cycles
make test-phase2        # Handles, state cache, FBO, UV quad, depth-tested cube
make test-phase3        # Instancing, upload modes, batching, SSBO gating, 2k churn
make test-essentials    # Scissor, color mask, stencil, MRT, MSAA/blit, arrays/3D/cube, fences, compute, program binary
```

### Benchmarks

```sh
make bench-build
./builds/bench_c_gl
./builds/bench_artha

# NVIDIA PRIME (X11/GLX)
AGFX_FORCE_X11=1 prime-run ./builds/bench_c_gl
AGFX_FORCE_X11=1 prime-run ./builds/bench_artha
```

Matched C/OpenGL comparison results are recorded in [benchmarks/results/2026-12-25_phase3.md](benchmarks/results/2026-12-25_phase3.md).

## Minimal Example

```python
import artha.gfx.error
import artha.gfx.platform.key
import artha.gfx.platform
import artha.gfx.core.types
import artha.gfx.backend.gl
import artha.gfx.render

fn i32 main():
    WindowDesc desc = WindowDesc.create(1280, 720, "ArthaGFX")
    WindowOpenResult wres = Window.open(desc)
    if(!wres.ok):
        output(wres.error.message())
        return 1
    Window win = wres.take_window()

    GlDeviceCreateMeta meta = GlDevice.init_for_window(win, false)
    if(!meta.ok):
        output(meta.error.message())
        win.close()
        return 2
    GlDevice dev = GlDevice.from_meta(meta)

    while(win.is_open()):
        win.poll_events()
        if(win.key_down(KEY_ESCAPE)):
            win.request_close()
        begin_default_frame(dev, win, Color.dark_slate(), true)
        end_default_frame(dev, win)

    dev.close()
    win.close()
    return 0
```

Compile globally with `artha-gfx build app.artha -o app` (after `./install.sh`), or from source with `ARTHA_STDLIB="$(pwd)/src" arthac app.artha --opt=o2 --verify-ir --emit-obj -o app.o` and link against `builds/artha_gfx_shim.o -lglfw -lGL -lm -ldl -lpthread`.

## Syntax & Usage

ArthaGFX uses `arthac 0.2.0` indentation syntax (`:` + 4 spaces), type-first declarations, named struct literals, `f32` suffixes for graphics floats, and `case <pattern>:` match arms.

### Buffers, Shaders & Pipelines

```python
// Vertex & index buffers (Slice[u8] or raw ptr + byte length)
Result[BufferHandle, GfxError] vres = dev.create_buffer_raw(
    BufferDesc.vertex(BufferUsage.Static, vbytes), verts_ptr, vbytes
)
Result[BufferHandle, GfxError] ires = dev.create_buffer_raw(
    BufferDesc.index(BufferUsage.Static, ibytes), indices_ptr, ibytes
)

// Shaders: escape literal `{`/`}` as `{{`/`}}` inside inline Artha strings
str vert = "#version 330 core\nlayout(location = 0) in vec3 aPos;\nuniform mat4 uMVP;\nvoid main() {{\n    gl_Position = uMVP * vec4(aPos, 1.0);\n}}\n"
str frag = "#version 330 core\nout vec4 FragColor;\nvoid main() {{\n    FragColor = vec4(1.0, 0.5, 0.2, 1.0);\n}}\n"

ShaderHandle shader = ShaderHandle.invalid()
match(dev.create_shader(vert, frag)):
    case Result::[ShaderHandle, GfxError].Ok(h):
        shader = h
    case Result::[ShaderHandle, GfxError].Err(e):
        output(e.message())

PipelineHandle pipe = PipelineHandle.invalid()
match(dev.create_pipeline(PipelineDesc.standard_3d(shader, VertexLayout.p3n3u2()))):
    case Result::[PipelineHandle, GfxError].Ok(h):
        pipe = h
    case Result::[PipelineHandle, GfxError].Err(e):
        output(e.message())
```

### Textures, Samplers & Drawing

```python
// Textures & samplers
Result[TextureHandle, GfxError] tres = dev.create_texture_raw(
    TextureDesc.rgba8(64, 64, true), pixels_ptr, 16384usize
)
Result[SamplerHandle, GfxError] sres = dev.create_sampler(SamplerDesc.linear_repeat())

// Partial update (bounds-checked, UNPACK_ALIGNMENT = 1)
GfxError uerr = dev.update_texture_2d_raw(tex, 0, 0, 16, 16, sub_ptr, 1024usize)

// Low-level pass & draw submission
i32 loc_mvp = dev.get_uniform_location(shader, "uMVP")
dev.begin_pass(RenderPassDesc.clear_default(fbw, fbh, Color.dark_slate(), true))
dev.bind_pipeline(pipe)
dev.set_uniform_mat4(shader, loc_mvp, mvp)
dev.bind_texture(0u32, tex, samp)
dev.bind_vertex_buffer(vbo, 0usize)
dev.bind_index_buffer(ebo, IndexType.U16, 0usize)
dev.draw_indexed(36u32, 0)
dev.end_pass()
win.swap_buffers()
```

### High-Level Helpers, Math & Streaming

```python
// Camera & column-major right-handed transforms
Camera cam = Camera.perspective(Vec3.new(0.0f32, 0.8f32, 2.8f32), 55.0f32, 0.1f32, 100.0f32)
Quat rot = Quat.from_euler_yxz(yaw, pitch, 0.0f32)
Mat4 model = mat4_from_trs(Vec3.zero(), rot, Vec3.one())
Mat4 mvp = cam.view_proj_gl(aspect).mul(model)

// High-level mesh draw
begin_default_frame(dev, win, Color.dark_slate(), true)
draw_mesh_mvp(dev, cube, mat, mvp)
end_default_frame(dev, win)

// Instancing, persistent uploads & batching
dev.bind_instance_buffer(inst_vbo, inst_layout, 0usize)
dev.draw_indexed_instanced(36u32, 10000u32, 0)

Result[BufferHandle, GfxError] pbuf = dev.create_persistent_buffer(
    BufferDesc.vertex(BufferUsage.Stream, size)
)
*mut u8 mapped = dev.persistent_ptr(buf)

VertexBatchP3N3U2 batch = VertexBatchP3N3U2.with_capacity(1024usize, 2048usize)
batch.push_cube_at(Vec3.new(0.0f32, 0.0f32, 0.0f32), 0.5f32)
batch.reset()
batch.close()

InstanceRing4f ring = InstanceRing4f.create(dev, 500usize, 3usize)
ring.begin_frame()
ring.push(x, y, z, scale)
dev.bind_instance_buffer(ring.buffer, inst_layout, ring.byte_offset())
dev.draw_indexed_instanced(36u32, ring.count as u32, 0)
ring.close(dev)
```

## Documentation

- [docs/GETTING_STARTED.md](docs/GETTING_STARTED.md) — Installation, first program, and troubleshooting
- [docs/API.md](docs/API.md) — Public API reference for windows, rendering, textures, framebuffers, and helpers
- [docs/MATH.md](docs/MATH.md) — Coordinate conventions, vectors, matrices, quaternions, and camera math
- [docs/PLATFORM.md](docs/PLATFORM.md) — Wayland/X11, HiDPI, input, cursors, clipboard, and hybrid GPU usage
- [AGENTS.md](AGENTS.md) — Engineering rules and compiler constraints for contributors

# Transparency
This project uses AI
