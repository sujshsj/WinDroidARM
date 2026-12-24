# WinDroid ARM — Graphics Pipeline (M0 & Guest Path)

## M0 Host Graphics Core (Implemented)

The M0 graphics core operates entirely on Android's existing Vulkan driver (`libvulkan.so` loaded dynamically via `dlopen`/`dlsym`, zero replacement of system GPU drivers):

1. **`VulkanDetector`**: Dynamically loads `libvulkan.so` (Android) or `libvulkan.so.1` (Linux host), enumerates instance version, instance extensions, physical devices, device properties (vendor ID, device ID, driver version, API version, device type, max image dimension), queue families, and device extensions (e.g., `VK_KHR_swapchain`, `VK_ANDROID_external_memory_android_hardware_buffer`, `VK_KHR_external_memory_fd`).
2. **`ResourceManager`**: Manages bounded CPU-side staging/frame pools and tracks allocated Vulkan memory/image budgets with strict RAII teardown and leak counters.
3. **`VulkanRenderer`**:
   - Creates `VkInstance` (optional validation layer when debuggable and present).
   - Selects best physical device (discrete > integrated > virtual > CPU, requiring graphics + swapchain support).
   - Creates logical `VkDevice` and graphics/present queues.
   - Binds Android `ANativeWindow` via `VK_KHR_android_surface` (`vkCreateAndroidSurfaceKHR`).
   - Builds swapchain (`VK_FORMAT_B8G8R8A8_UNORM` / `R8G8B8A8_UNORM` preference, `MAILBOX` or `FIFO` present mode), image views, render pass, framebuffer, command pool/buffers, sync primitives (fences + semaphores).
   - Loads precompiled SPIR-V shaders (`fullscreen_quad.vert` and `framebuffer_blit.frag`).
   - Uploads 2D guest scanout frames from `DisplayBuffer` to a staging buffer -> device-local texture (with dirty-rect tracking) and draws a fullscreen triangle with aspect-ratio fitting and optional diagnostic test pattern when no guest frame is attached (clearly labeled as M0 host diagnostic surface — **never** a fake Windows screen).
   - Handles `VK_ERROR_OUT_OF_DATE_KHR` / `VK_SUBOPTIMAL_KHR` swapchain recreation and clean shutdown via `vkDeviceWaitIdle`.

## Separation of Capabilities

- **Host Vulkan (M0)** verifies Android GPU presentation readiness (`HARDWARE_CAPABLE` / `BACKEND_ACCESSIBLE`).
- **Guest 2D Scanout** accepts BGRA8/RGBA8 frames from a real VM backend's virtual display (`ramfb` / UEFI GOP / `virtio-gpu` 2D).
- **Guest 3D Acceleration** remains `UNKNOWN` / unavailable until a signed WDDM ARM64 virtual GPU driver and host command-stream backend are tested on real hardware.
