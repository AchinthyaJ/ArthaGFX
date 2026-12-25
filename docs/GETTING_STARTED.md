# Getting Started with ArthaGFX

This guide walks you through installing ArthaGFX, creating your first window, and running programs from anywhere on your system.

## Prerequisites

You need **Linux (x86-64)** with:

- **Artha compiler (`arthac 0.2.0`)** on your `PATH`
- **C compiler & linker:** `clang` (or `gcc`), `binutils` (`ar`), and `mold` (optional, faster linking)
- **System libraries:** GLFW 3.5+ and OpenGL (`libGL` / GLVND)

Install the system packages:

```sh
# Arch Linux / CachyOS
sudo pacman -S clang lld mold binutils glfw libglvnd mesa pkgconf

# Ubuntu / Debian
sudo apt install clang lld binutils libglfw3-dev libgl-dev pkg-config

# Fedora
sudo dnf install clang lld binutils glfw-devel libglvnd-devel pkgconfig
```

## Installing Globally

From the repository root, run:

```sh
./install.sh
```

This installs:

- Artha modules (`artha.gfx.*`) to `~/.local/share/artha-gfx/stdlib/artha/gfx` (and registers them inside `~/.local/share/artha/stdlib/artha/gfx` if that directory exists)
- Static native shim library to `~/.local/share/artha-gfx/lib/libartha_gfx_shim.a`
- Header file to `~/.local/share/artha-gfx/include/artha_gfx_shim.h`
- `artha-gfx` CLI build helper to `~/.local/bin/artha-gfx`

Make sure `~/.local/bin` is on your `PATH`:

```sh
export PATH="$HOME/.local/bin:$PATH"
```

### Custom Install Locations & Uninstall

```sh
./install.sh --prefix=/opt/artha-gfx --bin-dir=/usr/local/bin
./install.sh --uninstall
```

## Your First Program

Save this as `main.artha` anywhere on your computer:

```python
import artha.gfx.error
import artha.gfx.platform.key
import artha.gfx.platform
import artha.gfx.core.types
import artha.gfx.backend.gl
import artha.gfx.render

fn i32 main():
    WindowDesc desc = WindowDesc.create(1280, 720, "Hello ArthaGFX")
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

Build and run it from anywhere:

```sh
artha-gfx build main.artha -o app
./app

# Or build and run in one step
artha-gfx run main.artha --opt=o2
```

### Using `arthac` Directly

If you have your own `Makefile` or build script:

```sh
. "$HOME/.local/share/artha-gfx/env.sh"
arthac main.artha --opt=o2 --emit-obj -o main.o
clang main.o $(artha-gfx flags) -o app
```

## Running the Built-In Examples

From the repository root:

```sh
make all
./builds/clear
./builds/triangle
./builds/cube

# Interactive voxel demo
make voxel
./builds/voxel
```

## Troubleshooting

- **`arthac` not found:** Install Artha and make sure `~/.local/bin` is on your `PATH`.
- **Hybrid laptops (Intel + NVIDIA):** On Wayland, apps default to Intel UHD via EGL. To run on NVIDIA with `prime-run`, force X11/GLX:
  ```sh
  AGFX_FORCE_X11=1 prime-run ./builds/voxel
  ```
- **Window resized differently than requested:** Tiling Wayland compositors (e.g., Hyprland, Sway) override the initial window size. Always pass `win.framebuffer_size()` to your viewport and projection aspect ratio.
- **Shaders fail to compile:** Inside Artha double-quoted strings, `{` and `}` must be escaped as `{{` and `}}`.
