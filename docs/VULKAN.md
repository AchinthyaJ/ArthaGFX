# VULKAN.md — Future Vulkan Backend Architecture

> **Status:** `DEFERRED` — Target start: **January 2027** (Phase 5).  
> **Do NOT implement Vulkan during the initial OpenGL milestone.**  
> This document records the clean architectural seams and technical requirements so the OpenGL baseline does not block Vulkan later, without prematurely forcing Vulkan's complexity onto Phase 1–3.

---

## 1. Verified Host Vulkan Environment (2026-12-25, Outside Sandbox)

All three local Vulkan ICDs are **healthy Vulkan 1.4 devices** (the `libGLX_nvidia.so.0` ICD loader error seen earlier was strictly a sandbox restriction):

| Device | Type | Vulkan API | Driver | Key Vulkan 1.3 Core Features |
|---|---|---|---|---|
| **GPU0:** `Intel(R) UHD Graphics (CML GT2)` | Integrated | `1.4.354` | Mesa `26.2.6-arch3.1` (`intel_icd.json`) | `dynamicRendering=true`, `synchronization2=true`, `timelineSemaphore=true`, `bufferDeviceAddress=true` |
| **GPU1:** `Quadro P620` | Discrete (4 GB) | `1.4.312` | NVIDIA `580.196.07` (`nvidia_icd.json`) | `dynamicRendering=true`, `synchronization2=true`, `timelineSemaphore=true`, `bufferDeviceAddress=true` |
| **GPU2:** `llvmpipe (LLVM 23.1.4, 256 bits)` | Software (CI) | `1.4.354` | Mesa (`lvp_icd.json`) | `dynamicRendering=true`, `synchronization2=true`, `timelineSemaphore=true`, `bufferDeviceAddress=true` |

### Verified Loader, Extensions & Offline Shader Tools
- **Vulkan loader:** `1.4.363` (`/usr/lib/libvulkan.so`), headers `/usr/include/vulkan/`.
- **Instance extensions (27):** includes `VK_KHR_surface`, `VK_KHR_wayland_surface`, `VK_KHR_xlib_surface`, `VK_KHR_xcb_surface`, `VK_EXT_debug_utils`, `VK_KHR_swapchain_colorspace`.
- **Offline shader toolchain (verified end-to-end):**
  - `glslc` (`2026.4`, targeting `1:1.4.363.0`), `glslangValidator` (`11:16.6.0`), `spirv-val` (`--target-env vulkan1.3`).
  - Verified compiling a `#version 450` triangle shader pair to valid SPIR-V (`vert=1072B`, `frag=568B`, `spirv-val` exit 0).
  - `spirv-cross` is not installed (not needed for Phase 5 GLSL → SPIR-V workflow).

### Pre-Phase 5 Environment Gaps Found
1. **`VK_LAYER_KHRONOS_validation` is MISSING:** `/usr/share/vulkan/explicit_layer.d/` does not exist yet. Install the distro package (`vulkan-validation-layers` on Arch/CachyOS) **before** starting Phase 5 bring-up!
2. **Implicit post-processing layers present:** `MangoHud`, `vkBasalt`, `vkShade`, and `reshade` are installed as implicit layers (and `vkShade`/`vkBasalt` emit duplicate-layer loader warnings). Always run Phase 5 benchmarks with `VK_LOADER_LAYERS_DISABLE=~implicit~` so measurements aren't skewed by overlays.

Feature parity and production readiness will be staged milestones after initial bring-up (triangle → indexed cube → textures → dynamic uploads → validation clean → benchmark vs OpenGL & C/Vulkan).

---

## 2. Clean Seams Preserved Today (Zero OpenGL Penalty)

| Layer | Seam Ready for Vulkan |
|---|---|
| **`artha.gfx.platform`** | `WindowDesc` supports `ClientApi.NoAPI` (skip GL context creation) + future `get_required_vulkan_instance_extensions()` and `create_vulkan_surface(...)` via GLFW 3.5 `glfwCreateWindowSurface`. |
| **`artha.gfx.math`** | Includes both `perspective_gl_rh` (NDC Z `[-1, +1]`) and reserved `perspective_vk_rh` (NDC Z `[0, +1]`). Right-handed space and column-major `Mat4` stay identical; Y-flip is handled cleanly via projection or negative viewport height (`VK_KHR_maintenance1`, core in VK 1.1). |
| **`artha.gfx.core.handles`** | Typed 64-bit generation-checked handles (`BufferHandle`, `TextureHandle`, `SamplerHandle`, `ShaderHandle`, `PipelineHandle`, `FramebufferHandle`) are completely API-agnostic. |
| **`artha.gfx.core.types`** | Immutable descriptors (`BufferDesc`, `TextureDesc`, `SamplerDesc`, `PipelineDesc`, `RenderPassDesc`) describe *what* is needed rather than GL bind-to-edit calls. |
| **`artha.gfx.core.device`** | Separates `SamplerHandle` from `TextureHandle`, encourages explicit resource lifetimes, and requires explicit `begin_pass` / `end_pass`. |
| **`Backend` enum** | Reserves `Backend.Vulkan` (currently returns `Err(GfxError.UnsupportedBackend)`). |

---

## 3. Architectural Differences NOT Hidden Behind Fake Parity

Do **not** pretend OpenGL 3.3 and Vulkan have identical execution models:

| Concern | OpenGL 3.3+ | Vulkan 1.1–1.4 |
|---|---|---|
| Function loading | `glfwGetProcAddress` (per-context) | `vkGetInstanceProcAddr` → `vkGetDeviceProcAddr` (or `libvulkan.so`) |
| Command submission | Immediate-mode driver stream | Explicit `VkCommandPool` / `VkCommandBuffer` recording + `vkQueueSubmit` |
| Synchronization | Implicit driver tracking | Explicit `VkFence` (CPU↔GPU), `VkSemaphore` (GPU↔GPU), pipeline barriers (`VkImageMemoryBarrier`, `VkBufferMemoryBarrier` / `sync2`) |
| Memory allocation | Driver-managed per object | Explicit `VkDeviceMemory` pools / sub-allocator (arena/TLSF/slab inside backend) |
| Shaders | Runtime GLSL text compilation | Precompiled **SPIR-V** binaries (`VkShaderModule`), pipeline layout + descriptor sets |
| Swapchain & resize | Implicit default FBO 0 | Explicit `VkSwapchainKHR`, image views, `VK_ERROR_OUT_OF_DATE_KHR` / `VK_SUBOPTIMAL_KHR` recreation |
| Resource destruction | Immediate `glDelete*` when context alive | **Deferred deletion queue** indexed by frame-in-flight fence value (cannot destroy resources still referenced by an in-flight command buffer!) |
| Pipeline state | Mutable global state machine (cached) | Immutable `VkPipeline` objects (or dynamic state / shader objects later) |
| Validation | `GL_KHR_debug` / `glGetError` | `VK_LAYER_KHRONOS_validation` + `VK_EXT_debug_utils` |

---

## 4. Planned Vulkan Backend Structure (Phase 5)

```text
src/artha/gfx/backend/vk/
├── mod.artha          # Backend entry point, instance/device/queue setup
├── vk_ffi.artha       # extern "C" bindings (or shim while CR-02 is open)
├── allocator.artha    # Sub-allocator over VkDeviceMemory (HOST_VISIBLE / DEVICE_LOCAL)
├── swapchain.artha    # VkSwapchainKHR, acquire/present, resize handling
├── sync.artha         # Frames-in-flight fences, semaphores, barrier helpers
├── descriptors.artha  # Descriptor pool / layout cache (or push descriptors)
├── pipeline.artha     # SPIR-V VkShaderModule, VkPipeline / dynamic rendering
├── deletion.artha     # Deferred destruction ring tied to completed fence values
└── native.artha       # Escape hatch: VkInstance, VkDevice, VkBuffer, VkImage, etc.
```

### Key Technical Decisions Ready for Phase 5
1. **Rendering model:** **Confirmed feasible** — `Intel UHD`, `Quadro P620`, and `llvmpipe` all expose `dynamicRendering = true` (Vulkan 1.3 core!). Use `vkCmdBeginRendering` / `vkCmdEndRendering` and skip legacy `VkRenderPass`/`VkFramebuffer` boilerplate in Phase 5 v0.
2. **Synchronization:** **Confirmed feasible** — all three devices expose `synchronization2 = true` and `timelineSemaphore = true`. Use `vkCmdPipelineBarrier2` for cleaner, less error-prone barriers.
3. **Shader workflow:** Compile GLSL → SPIR-V **offline** via `glslc` (verified working with `spirv-val --target-env vulkan1.3`). No runtime `shaderc` library linkage required in Phase 5 v0. Do **not** invent a custom shader language.
4. **Frames in flight:** Default 2 frames in flight with per-frame command pool, fences, semaphores, and deferred-delete ring buffer.
5. **GPU memory sub-allocator:** Simple block allocator grouped by memory type flags (`DEVICE_LOCAL`, `HOST_VISIBLE | HOST_COHERENT`, staging ring) — implemented in Artha (note: all three local drivers report `maxMemoryAllocationCount = 4294967295`, still sub-allocate for real-world portability and lower driver overhead!).
6. **Exact platform seam diff (do not implement until Jan 2027):**
   - Add `ClientApi` (`OpenGL` / `NoAPI`) to `WindowDesc` in `src/artha/gfx/platform/mod.artha`.
   - When `ClientApi.NoAPI`, `agfx_win_open` sets `GLFW_CLIENT_API = GLFW_NO_API` and skips `glfwMakeContextCurrent` / `glfwSwapInterval`.
   - Add `agfx_vk_get_required_instance_extensions` and `agfx_vk_create_window_surface` to `native/artha_gfx_shim.{h,c}` wrapping `glfwGetRequiredInstanceExtensions` and `glfwCreateWindowSurface`.
7. **C glue vs pure Artha:** By January 2027, reassess `CR-02` (`fn(...)` + `CallIndirect`). If resolved in `arthac`, load Vulkan functions directly in Artha without a large C shim!

---

## 4b. January 2027 Phase 5 Bring-Up Checklist

- [x] Verify host Vulkan ICDs outside sandbox (`Intel UHD 1.4.354`, `Quadro P620 1.4.312`, `llvmpipe 1.4.354` all healthy).
- [x] Verify `dynamicRendering`, `synchronization2`, and `timelineSemaphore` on all three devices.
- [x] Verify offline `glslc` → `spirv-val --target-env vulkan1.3` shader pipeline.
- [x] Verify `perspective_vk_rh` / `ortho_vk_rh` (`[0, +1]` NDC Z) unit tests pass in `artha.gfx.math`.
- [x] Verify `Backend.Vulkan` enum and GL-free `artha.gfx.core` handles/descriptors are ready.
- [ ] Install `vulkan-validation-layers` so `VK_LAYER_KHRONOS_validation` is available.
- [ ] Reassess `arthac` for `CR-01` (`-lvulkan`), `CR-02` (`fn(...)` + `CallIndirect`), and `CR-10` (`Result[(), E]` segfault).
- [ ] Add `ClientApi.NoAPI` + `glfwCreateWindowSurface` seam in `platform` / C shim.
- [ ] Bring up Vulkan instance → validation messenger → device/queue → swapchain → first SPIR-V triangle (0 validation errors).
- [ ] Add sub-allocator, staging ring, deferred-delete queue, textures, descriptors, indexed cube.
- [ ] Benchmark ArthaGFX OpenGL vs ArthaGFX Vulkan vs C/Vulkan (`VK_LOADER_LAYERS_DISABLE=~implicit~`).

---

## 5. Explicit Vulkan Resource Lifetime Rules

1. **Before `vkDestroyDevice`:** Wait for device idle (`vkDeviceWaitIdle`), flush the entire deferred-deletion ring, destroy swapchain, pipelines, buffers, images, memory blocks, command pools, and sync objects **before** destroying `VkDevice`, `VkSurfaceKHR`, and `VkInstance` (strict reverse creation order).
2. **During active frames:** Calling `destroy_buffer(h)` invalidates the handle generation **immediately** (preventing any further use-after-destroy from Artha code!) and enqueues the underlying `VkBuffer` + memory slice into the deferred-deletion ring tagged with the current frame fence value. It is physically freed only after that fence signals complete.
3. **On swapchain resize / minimize:** Skip rendering when framebuffer extent is `(0, 0)`; recreate swapchain cleanly on `OUT_OF_DATE_KHR` / `SUBOPTIMAL_KHR` or framebuffer resize event.
4. **Validation gate:** Every Vulkan integration test MUST run with `VK_LAYER_KHRONOS_validation` enabled and fail on any validation error.

---

## 6. Compiler Prerequisites Helpful Before Phase 5

- `CR-02`: Function pointer types (`fn(...)`) + `CallIndirect` (massive win for Vulkan loader).
- `CR-05`: `Send`/`Sync` + `core.atomic` (only if multi-threaded secondary command buffer recording is needed later).
- `CR-01`: `-l`/`-L` linker flags in `arthac` (`-lvulkan`).
- Bitflags/enum ergonomics (already adequate with integer constants and `u32`/`u64` bitwise ops).
