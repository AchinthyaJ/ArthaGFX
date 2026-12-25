# Platform & Windowing Guide (`artha.gfx.platform`)

ArthaGFX uses **GLFW 3.5+** on Linux (x86-64) with automatic **Wayland** and **X11** support.

## Wayland vs X11

By default, `WindowDesc.create(...)` uses `PLATFORM_ANY`, which picks Wayland on Wayland desktops and X11 on X11 desktops.

To force a specific backend:

```python
WindowDesc desc = WindowDesc.create(1280, 720, "App")
desc.platform_hint = PLATFORM_X11     // or PLATFORM_WAYLAND
```

- **Tiling compositors (Hyprland, Sway):** The compositor may override your requested window size. Always use `win.framebuffer_size()` (physical pixels) for viewports and aspect ratios.
- **Window position:** Absolute positioning is unsupported on Wayland; avoid relying on screen coordinates.
- **Minimized windows:** Framebuffer width or height can be `0`. Skip rendering when either dimension is `0`.

## Hybrid GPUs (Intel + NVIDIA)

On Linux Wayland laptops with dual GPUs:

- Default launches typically pick Intel UHD (EGL).
- `prime-run` configures GLX (X11). To run on NVIDIA, force X11:
  ```sh
  AGFX_FORCE_X11=1 prime-run ./builds/voxel
  ```

## High-DPI & Present Modes

- `win.framebuffer_size()` returns physical pixels; `win.window_size()` returns logical coordinates; `win.content_scale()` returns the DPI multiplier.
- Control swap timing via `win.set_present_mode(...)`:
  - `PRESENT_IMMEDIATE` — uncapped (VSync off)
  - `PRESENT_FIFO` — VSync on
  - `PRESENT_ADAPTIVE` — adaptive VSync when supported by the driver

## Input, Cursors & Clipboard

- **Keyboard & mouse:** Poll with `win.key_down(KEY_W)` / `win.mouse_button_down(MOUSE_BUTTON_LEFT)` or drain queued `RawEvent` entries with `win.pop_event(ev)`.
- **Mouse-look cameras:** Lock and hide the cursor with `win.set_cursor_mode(CURSOR_DISABLED)`.
- **Standard cursor shapes:** `win.set_cursor_shape(CURSOR_SHAPE_HAND)` (`ARROW`, `IBEAM`, `CROSSHAIR`, `HAND`, `HRESIZE`, `VRESIZE`).
- **Clipboard:** `win.set_clipboard_text("hello")` and `win.clipboard_text_cstr()`.
- **Displays:** `win.monitor_count()` and `win.primary_video_mode(vm)`.

## Threading Rule

Always create windows, poll events, and call GPU operations on the **same thread** that opened the window.
