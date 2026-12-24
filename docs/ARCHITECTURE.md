# WinDroid ARM — Architecture

> Note on baseline provenance: Commit `46633f9` referenced in the mission prompt was not present in this VM environment or in the connected GitHub account (`sujshsj`). After confirming with the user, this repository was initialized at `/home/antigravity/WinDroidARM` preserving the full requested layered architecture.

## System Layers

```text
+-------------------------------------------------------------------+
| A. Android Application Layer (Kotlin, Jetpack Compose, M3)        |
|    DashboardScreen | MainViewModel | WindowsIsoManager            |
|    DeviceInfoCollector | VmController | VmForegroundService       |
|    AvfRuntimeProbe (reflective @SystemApi probe)                  |
|    VulkanSurfaceHost (SurfaceView + ANativeWindow + input events) |
+---------------------------------+---------------------------------+
                                  | JNI (NativeBridge)
+---------------------------------v---------------------------------+
| B. Native Driver Core (C++20, arm64-v8a NDK r27c + Host Builds)   |
|    Logger | SessionManager | RecoveryManager | PerformanceEngine  |
|    ResourceManager | IsoVerifier (SHA-256 + ISO-9660 parser)      |
|    DisplayBuffer + InputEventQueue (lock-bounded 2D path)         |
+----------------+----------------------------------+---------------+
                 |                                  |
+----------------v----------------+ +---------------v---------------+
| C. Device & Compatibility       | | D. Virtualization Engine      |
|    HardwareDetector             | |    IVmBackend interface       |
|    CompatibilityDatabase        | |    AvfPkvmBackend             |
|    (7 capability status tiers)  | |    GunyahBackend              |
|                                 | |    GenieZoneBackend           |
| M0 Graphics Core                | |    UserspaceArm64Backend      |
|    VulkanDetector (dlopen)      | |    (honest capability probes) |
|    VulkanRenderer (SPIR-V)      | |                               |
+---------------------------------+ +-------------------------------+
```

## Key Design Principles

1. **Strict honesty on capabilities**: Every backend probe separates hardware detection from runtime APK accessibility. Any unavailable or unimplemented backend returns `NOT_AVAILABLE` or `NOT_IMPLEMENTED` — never a simulated running VM.
2. **Host graphics vs. guest GPU acceleration separation**: Android Vulkan rendering (M0) presents frames on the Android `Surface`. Guest Windows 11 3D acceleration (WDDM/Virtio-GPU) is tracked separately and is never conflated with host Vulkan availability.
3. **2D display path first**: Guest output prioritizes a reliable framebuffer/scanout ring buffer (`DisplayBuffer`) presented via a fullscreen Vulkan textured quad (SPIR-V shader with BGRA/RGBA format handling and aspect-ratio fit).
4. **No security weakening**: No root, no bootloader unlock, no SELinux bypass, no Secure Boot / TPM / Windows activation bypass, no unauthorized private API access, and no automatic multi-GB ISO downloads.
5. **Bounded recovery & thermal awareness**: `RecoveryManager` enforces a bounded retry budget with exponential backoff and a circuit breaker; `PerformanceEngine` tracks frame timing and thermal throttling hints.
