# WinDroid ARM — Test Results

## Automated Host-Side Native Tests (CTest)

Command: `ctest --test-dir native/build-host --output-on-failure`

| Suite | Checks | Result | Coverage |
|---|---|---|---|
| `test_core` | 32 | **PASS** | `Logger` ring cap, `SessionManager` transitions, `RecoveryManager` backoff/breaker/non-retryable filtering, `ResourceManager` budget & leak checks, `PerformanceEngine` frame pacing & thermal vCPU caps |
| `test_scanner_compat` | 25 | **PASS** | ARM64 `/proc/cpuinfo` & `/proc/meminfo` parsing, SoC vendor inference, `CompatibilityDatabase` profile matching, dynamic unknown-ARM64 evaluation, anti-overclaim invariants |
| `test_vm_backends` | 20 | **PASS** | `VmConfig` policy validation (ARM64, RAM <=75%, Secure Boot/TPM 2.0 locked ON, experimental 3D blocked), `BackendRegistry` honest `NOT_AVAILABLE` / `NOT_IMPLEMENTED` / `HARDWARE_ONLY_NO_PERMISSION` reporting |
| `test_iso_verifier` | 14 | **PASS** | NIST FIPS 180-4 SHA-256 test vectors, constant-time checksum compare, synthetic ISO-9660 PVD parsing & file inspection |
| `test_display_input` | 19 | **PASS** | `DisplayBuffer` dimension checks, stride packing, dirty-rect clamping, `InputEventQueue` bounded FIFO drop count |
| `test_vulkan_m0` | 17 | **PASS** | Embedded SPIR-V magic/size checks, `VulkanDetector` version/vendor formatters, live host Vulkan probe, safe host `AttachSurface` rejection, JSON serialization, zero resource leaks |

**Total Native Checks**: **127/127 PASS (6/6 suites, 0.03s)**.

## Static Analysis

- `cppcheck --enable=warning,performance,portability --std=c++20 -I native/include --quiet native/src`
- Initial run reported 1 performance finding (`profiles_` assigned in constructor body in `compatibility_db.cpp`).
- Fixed using constructor member initializer list; re-run: **0 findings (`CPPCHECK_EXIT=0`)**.

## Shader Compilation

- `glslangValidator -V --target-env vulkan1.1`:
  - `native/shaders/fullscreen_quad.vert` -> valid SPIR-V (`0x07230203`) — **PASS**
  - `native/shaders/framebuffer_blit.frag` -> valid SPIR-V (`0x07230203`) — **PASS**

## Android JVM Unit Tests

Command: `gradle --no-daemon testDebugUnitTest`

| Suite | Tests | Failures | Errors | Skipped | Time |
|---|---|---|---|---|---|
| `org.windroid.arm.VmAndIsoUnitTest` | 5 | 0 | 0 | 0 | 0.116s |

Includes `OfficialMicrosoftDownloadPolicy` allowlist/spoof-rejection, ISO detection, filename sanitization, metered warning, `VmController` security policies, and `NativeJsonParser` tests.

## Physical Android Device Tests (NOT TESTED)

No physical ARM64 Android device is attached to this `x86_64` VM environment. The following are explicitly marked **NOT TESTED**:

- On-device scanner accuracy (`HardwareDetector` + `DeviceInfoCollector`): **NOT TESTED**
- On-device Vulkan `ANativeWindow` initialization & rendering (M0): **NOT TESTED**
- On-device session start/stop & thermal throttling callbacks: **NOT TESTED**
- On-device AVF/pKVM/Gunyah/GenieZone backend permission probing: **NOT TESTED**
- VM launch / Windows 11 installer boot / Windows 11 desktop boot: **NOT TESTED**
- Guest display, keyboard, mouse, touch, audio, networking: **NOT TESTED**
- Sustained thermal & FPS benchmarks: **NOT TESTED**
