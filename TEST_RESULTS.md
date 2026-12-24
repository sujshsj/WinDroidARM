# WinDroid ARM — Test Results

## Automated Host-Side Native Tests (CTest)

Command: `ctest --test-dir native/build-host --output-on-failure`

| Suite | Checks | Result | Coverage |
|---|---|---|---|
| `test_core` | 32 | **PASS** | `Logger` ring cap, `SessionManager` transitions, `RecoveryManager` backoff/breaker/non-retryable filtering, `ResourceManager` budget & leak checks, `PerformanceEngine` frame pacing & thermal vCPU caps |
| `test_scanner_compat` | 28 | **PASS** | ARM64 `/proc/cpuinfo` & `/proc/meminfo` parsing, SoC vendor inference, `CompatibilityDatabase` profile matching (incl. real `SM6375` profile), dynamic unknown-ARM64 evaluation, anti-overclaim invariants |
| `test_vm_backends` | 20 | **PASS** | `VmConfig` policy validation (ARM64, RAM <=75%, Secure Boot/TPM 2.0 locked ON, experimental 3D blocked), `BackendRegistry` honest `NOT_AVAILABLE` / `NOT_IMPLEMENTED` / `HARDWARE_ONLY_NO_PERMISSION` reporting |
| `test_iso_verifier` | 14 | **PASS** | NIST FIPS 180-4 SHA-256 test vectors, constant-time checksum compare, synthetic ISO-9660 PVD parsing & file inspection |
| `test_display_input` | 19 | **PASS** | `DisplayBuffer` dimension checks, stride packing, dirty-rect clamping, `InputEventQueue` bounded FIFO drop count |
| `test_vulkan_m0` | 17 | **PASS** | Embedded SPIR-V magic/size checks, `VulkanDetector` version/vendor formatters, live host Vulkan probe, safe host `AttachSurface` rejection, JSON serialization, zero resource leaks |

**Total Native Checks**: **130/130 PASS (6/6 suites, 0.07s)**.

## Static Analysis

- `cppcheck --enable=warning,performance,portability --std=c++20 -I native/include --quiet native/src`
- Re-run after adding `SM6375` profile: **0 findings**.

## Shader Compilation

- `glslangValidator -V --target-env vulkan1.1`:
  - `native/shaders/fullscreen_quad.vert` -> valid SPIR-V (`0x07230203`) — **PASS**
  - `native/shaders/framebuffer_blit.frag` -> valid SPIR-V (`0x07230203`) — **PASS**

## Android JVM Unit Tests

Command: `gradle --no-daemon testDebugUnitTest`

| Suite | Tests | Failures | Errors | Skipped | Time |
|---|---|---|---|---|---|
| `org.windroid.arm.VmAndIsoUnitTest` | 6 | 0 | 0 | 0 | 0.256s |

Includes `LogExportManager` URL redaction/formatting, `OfficialMicrosoftDownloadPolicy` allowlist/spoof-rejection, ISO detection, filename sanitization, metered warning, `VmController` security policies, and `NativeJsonParser` tests.

## Physical Android Device Tests

Real-device user test on **Qualcomm `SM6375` (Snapdragon 695 / 6s Gen 3)**, Dec 24, 2026:

- APK install & launch (`arm64-v8a`, `libwindroid_jni.so` JNI load): **PASS**
- On-device hardware scanner (`[Scanner] Scanned host arch=aarch64 soc=SM6375 cores=8`): **PASS**
- On-device dynamic Vulkan loader & GPU detection (`[Vulkan] Detected GPU: Adreno (TM) 619 API 1.3.128`): **PASS**
- On-device Vulkan `ANativeWindow` swapchain rendering (M0 surface): **NOT TESTED** (pending user confirmation / exported logcat)
- On-device RAM, storage, AVF/pKVM/Gunyah/GenieZone permission probe: **NOT TESTED** (export full diagnostic log via `v0.1.1-m0`)
- VM launch / Windows 11 installer boot / Windows 11 desktop boot: **NOT TESTED**
- Guest display, keyboard, mouse, touch, audio, networking: **NOT TESTED**
- Sustained thermal & FPS benchmarks: **NOT TESTED**
