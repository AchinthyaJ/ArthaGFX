# PLATFORM.md — Platform & Windowing Layer

> **Status:** `PROPOSED` design baseline (December 25, 2026).  
> **Primary target:** x86-64 Linux (Wayland and X11).  
> **Initial windowing library:** GLFW `3.5+` (verified installed locally: `3.5.1`).

---

## 1. Scope & Independence

`artha.gfx.platform` owns all OS windowing, display, input, cursor, and context/surface creation concerns. It is **strictly independent** of:

- Game-specific logic (action bindings, key remapping configs, camera controllers).
- Rendering API specifics (meshes, shaders, materials, clear colors).
- Voxel engines or UI toolkits.

This independence allows both OpenGL (Phase 1) and Vulkan (January 2027) — as well as future headless or OS-level tools — to share the exact same platform module.

---

## 2. Verified Linux Host Environment (2026-12-25)

| Component | Installed Version / Path | Notes |
|---|---|---|
| OS / Kernel | Linux `7.3.4-1-cachyos` x86-64 | Wayland session (`Hyprland`, `WAYLAND_DISPLAY=wayland-1`) |
| GLFW | `3.5.1` (`/usr/lib/libglfw.so.3.5`, `/usr/include/GLFW/glfw3.h`, `glfw3native.h`) | Native Wayland + X11 support in GLFW 3.4+/3.5+ |
| Wayland / X11 | `wayland-client 1.26.0`, `x11 1.8.14`, `xkbcommon 1.13.2` | Both display stacks present |
| EGL / GLX | `egl 1.5`, `libGL.so.1.7.0` (GLVND), `gbm 26.2.6-arch3.1` | Mesa Intel + NVIDIA `580.196.07` installed |
| Vulkan loader | `1.4.363` (`/usr/lib/libvulkan.so`) | Supports `VK_KHR_wayland_surface` & `VK_KHR_xlib_surface` |

---

## 3. Responsibilities

| Capability | Design |
|---|---|
| **GLFW initialization & shutdown** | Refcounted inside `artha_gfx_shim.c` (`glfwInit` on first window, `glfwTerminate` when live window count reaches zero). Allows repeated init/shutdown cycles cleanly. |
| **Platform selection (Wayland / X11)** | Uses GLFW 3.5 runtime platform selection (`GLFW_PLATFORM_WAYLAND`, `GLFW_PLATFORM_X11`, or `GLFW_ANY_PLATFORM` default). Optional `PlatformHint` in `WindowDesc` lets tests or users force X11/Wayland (e.g., for RenderDoc or driver quirks). |
| **Native window creation & destruction** | Creates `*mut GLFWwindow`, assigns a unique monotonic non-zero `u32 window_id` in the shim's fixed alive table (e.g., up to 16 concurrent windows), stores `window_id` via `glfwSetWindowUserPointer`. On `close()`, marks slot dead, clears callbacks, calls `glfwDestroyWindow`. |
| **Window resizing** | Tracks both logical window size (`glfwGetWindowSize`) and physical framebuffer size (`glfwGetFramebufferSize`). Emits `Event.FramebufferResized(w, h)` and `Event.WindowResized(w, h)`. |
| **High-DPI behavior** | Always expose `framebuffer_size()` separately from `window_size()`, plus `content_scale()` (`glfwGetWindowContentScale`). Set `GLFW_SCALE_TO_MONITOR` / Wayland buffer scale accurately. `glViewport` and swapchain extents MUST use **framebuffer** pixels, never logical size. |
| **Keyboard input** | Key press/release/repeat events with typed `Key` enum (mapped from GLFW scancode/key constants) and `Modifiers` bitfield (Shift/Ctrl/Alt/Super), plus polled `key_down(Key)` state. Text input (`CharTyped(char)`) mapped from GLFW codepoint callback. |
| **Mouse input** | Button press/release (`Left`, `Right`, `Middle`, `Extra`), cursor position (`f64`/`f32`), scroll delta (`dx`, `dy`), cursor enter/leave events, plus polled helpers. |
| **Cursor management** | `CursorMode.Normal`, `CursorMode.Hidden`, `CursorMode.Disabled` (raw/locked motion for 3D cameras; checks `glfwRawMouseMotionSupported()` before enabling `GLFW_RAW_MOUSE_MOTION`). |
| **Display resolution & monitors** | Enumerate primary/all monitors, current video mode (`width`, `height`, `refresh_rate`, bit depths), and monitor workarea via `#[repr(C)]` structs matching `GLFWvidmode`. |
| **Fullscreen** | Toggle windowed ↔ borderless fullscreen (matching monitor mode) ↔ exclusive fullscreen, saving previous window pos/size so exiting restores accurately. |
| **Event polling & callbacks** | `glfwPollEvents()` invokes C trampolines in `artha_gfx_shim.c` which append fixed-size `#[repr(C)]` `RawEvent` records into a ring buffer (e.g., 1024 entries; overflow increments a `dropped_events` counter and logs warning in Dev). Artha drains events cleanly with zero heap allocation. |
| **OpenGL context creation** | Sets `GLFW_CLIENT_API = GLFW_OPENGL_API`, `GLFW_CONTEXT_VERSION_MAJOR/MINOR` (default `3.3`), `GLFW_OPENGL_PROFILE = GLFW_OPENGL_CORE_PROFILE`, `GLFW_OPENGL_FORWARD_COMPAT = GLFW_TRUE`, optional `GLFW_OPENGL_DEBUG_CONTEXT` in Dev, `glfwMakeContextCurrent`, `glfwSwapInterval(vsync ? 1 : 0)`. |
| **Vulkan surface creation (future Jan 2027)** | Sets `GLFW_CLIENT_API = GLFW_NO_API` when `WindowDesc.api == ClientApi.Vulkan`; exposes `get_required_vulkan_instance_extensions()` and `create_vulkan_surface(instance, allocator, out_surface)` wrapping `glfwCreateWindowSurface`. Zero OpenGL context created in Vulkan mode. |

---

## 4. Minimal C Shim Event Bridge (`native/artha_gfx_shim.c`)

Because `arthac 0.2.0` lacks function pointer types, C-callable callbacks, and mutable module-level `static` globals, GLFW callbacks cannot be written directly in Artha today.

```c
// Conceptual C ABI layout shared with artha.gfx.platform (exact fields finalized in Phase 1).
typedef struct {
    uint32_t window_id;
    uint32_t kind;     // Resize, FramebufferResize, Close, Key, Char, MouseBtn, CursorPos, Scroll, Focus
    int32_t  i0, i1;   // key/button/action/width/height
    int32_t  i2, i3;   // scancode/mods
    double   d0, d1;   // cursor x/y or scroll dx/dy
} ArthaRawEvent;
```

- **Queue size:** 1024 entries per process (40 KiB static BSS, `1024 × 40 B`, zero heap allocation).
- **Overflow behavior:** Never blocks or corrupts memory; drops newest event (or overwrites oldest with `dropped_count++` — **policy:** drop newest except `Close`/`FramebufferResize`, which always overwrite the tail or set sticky window flags so resize and close are never lost!).
- **Exit path:** Once `arthac` implements `CR-02` + `CR-03` (`extern "C" fn` callbacks + `static` globals), callback registration can move to pure Artha if desired.

---

## 5. Wayland & X11 Compatibility Notes

1. **Wayland compositor quirks (Hyprland / Sway / GNOME / KDE):**
   - `glfwSetWindowPos` and `glfwGetWindowPos` are unsupported/no-ops on Wayland; never depend on absolute screen coordinates for window management.
   - Minimized/unmapped windows can report framebuffer size `(0, 0)`. `Renderer` / `Device` MUST skip drawing/viewport resize (or pause swapchain recreation in Vulkan) when width or height is `0`.
   - Under Wayland + GLVND, GLFW 3.5 typically creates an **EGL** context automatically. Using `glfwGetProcAddress` for GL function loading works uniformly across **both** EGL (Wayland) and GLX (X11).
   - **Window title:** Runtime `str` values are converted through a checked NUL-terminated buffer before `glfwSetWindowTitle`.
2. **Hybrid GPU laptop (Intel UHD + NVIDIA Quadro P620):**
   - Under Wayland/EGL, Mesa Intel UHD is often selected by default unless PRIME offload environment vars are set (`__NV_PRIME_RENDER_OFFLOAD=1 __GLX_VENDOR_LIBRARY_NAME=nvidia` for GLX, or `__EGL_VENDOR_LIBRARY_FILENAMES=...nvidia_icd...` / Vulkan `VkPhysicalDevice` selection).
   - Always query and log `GL_VENDOR`, `GL_RENDERER`, and `GL_VERSION` at startup so benchmarks and bug reports never confuse Intel UHD with Quadro P620!
3. **Headless / CI windowing:**
   - Automated GL tests on Linux without a live display use `xvfb-run` (X11) or Wayland headless compositor (`cage`/`weston --backend=headless-backend.so`) or EGL surfaceless context when testing pure offscreen GL. See [TESTING.md](TESTING.md).

---

## 6. Window / Context Lifetime Rules

1. **Single-thread affinity:** `glfwPollEvents`, `glfwCreateWindow`, `glfwDestroyWindow`, `glfwMakeContextCurrent`, and `glfwSwapBuffers` run strictly on the main/context thread.
2. **Current-context safety:** Before creating, binding, or destroying GL resources, verify `window_id` is still alive in the shim's alive table. If multiple windows exist in a future milestone, `Device` calls `make_current(window_id)` only when the active context ID differs (cached in shim).
3. **No dangling pointers:** `Window` stores `u32 window_id` and `u32 gen` alongside `*mut GLFWwindow`. On `close()`, the shim clears the alive slot immediately so any stale reference fails cleanly with `GfxError.ContextDestroyed`.
4. **Error callback:** `glfwSetErrorCallback` logs errors into a fixed diagnostic buffer inside the shim (readable by Artha on `Result.Err` returns) so `Window.open` always reports the real GLFW failure reason (e.g., Wayland socket missing or driver refused GL 3.3 Core).
