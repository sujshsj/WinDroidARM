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
| `test_virtual_disk` | 22 | **PASS** | IEEE CRC32 vector, sparse 24 GiB raw GPT disk creation (Protective MBR, primary+backup GPT, ESP/MSR/BasicData), QCOW2 v3 header inspection |
| `test_uefi_tpm_preflight` | 20 | **PASS** | Synthetic & real EDK2 `AAVMF_CODE.ms.fd` / `AAVMF_VARS.ms.fd` page-aligned `_FVH` checksum validation, NVRAM clone, TPM probe honesty, 10-gate `BootPreflightChecker`, policy enforcement |

**Total Native Checks**: **172/172 PASS (8/8 suites, 0.16s)**.

## Static Analysis

- `cppcheck --enable=warning,performance,portability --std=c++20 -I native/include --quiet native/src`
- Re-run after adding `virtual_disk`, `uefi_manager`, `tpm_interface`, `boot_preflight`: **0 findings**.

## Shader Compilation

- `glslangValidator -V --target-env vulkan1.1`:
  - `native/shaders/fullscreen_quad.vert` -> valid SPIR-V (`0x07230203`) — **PASS**
  - `native/shaders/framebuffer_blit.frag` -> valid SPIR-V (`0x07230203`) — **PASS**

## Host QEMU ARM64 UEFI + TPM 2.0 + Sparse GPT Disk Smoke Test (Non-Windows)

Verified inside this Ubuntu 24.04 VM using `qemu-system-aarch64` `8.2.2`, `qemu-efi-aarch64` `2024.02`, and `swtpm` `0.7.3`:

- `VirtualDiskManager::CreateSparseRawDisk(32 GiB, initGpt=true)`: **PASS** (`34,359,738,368` bytes logical, **`40,960` bytes allocated on disk**, valid Protective MBR + primary/backup GPT + CRC32 + ESP 260 MiB + MSR 16 MiB + Basic Data).
- `UefiFirmwareManager`: **PASS** (validated real `/usr/share/AAVMF/AAVMF_CODE.ms.fd` `_FVH` at `0x1000` and cloned `AAVMF_VARS.ms.fd`).
- `TpmProbe` + `swtpm --tpm2`: **PASS** (socket detected `accessibleTpmAvailable=true`; QEMU performed live `SWTPM_IO_Read`/`Write` handshake).
- Real EDK2 AArch64 UEFI Boot (`-machine virt,gic-version=3 -cpu cortex-a72 -smp 2 -m 2048M`): **PASS** — Serial output:
  - `UEFI firmware (version 2024.02-2ubuntu0.10 built at 15:40:28 on Sep 23 2026)`
  - `BdsDxe: failed to load Boot0001 "UEFI Misc Device" from PciRoot(0x0)/Pci(0x3,0x0): Not Found` (expected: no Windows ISO / `bootaa64.efi` attached yet)
  - `>>Start PXE over IPv4.`
- **Windows 11 ARM64 OS Boot:** **NOT TESTED** (no official Microsoft Windows 11 ARM64 ISO supplied; requires explicit user confirmation before any multi-GB download).
- Real-world fix discovered during smoke test: added `,romfile=` to `virtio-net-pci` in `BuildQemuDiagnosticCommand()` so stripped hosts without `efi-virtio.rom` boot cleanly into UEFI.

## Android JVM Unit Tests

Command: `gradle --no-daemon testDebugUnitTest`

| Suite | Tests | Failures | Errors | Skipped | Time |
|---|---|---|---|---|---|
| `org.windroid.arm.VmAndIsoUnitTest` | 7 | 0 | 0 | 0 | 0.421s |

Includes `VirtualDisk`/`UefiFirmware`/`BootPreflight` JSON parsers, `LogExportManager` URL redaction/formatting, `OfficialMicrosoftDownloadPolicy` allowlist/spoof-rejection, ISO detection, filename sanitization, metered warning, `VmController` security policies, and `NativeJsonParser` tests.

## Physical Android Device Tests

Real-device user test on **Qualcomm `SM6375` (Snapdragon 695 / 6s Gen 3)**, Dec 24, 2026:

- APK install & launch (`arm64-v8a`, `libwindroid_jni.so` JNI load): **PASS**
- On-device hardware scanner (`[Scanner] Scanned host arch=aarch64 soc=SM6375 cores=8`): **PASS**
- On-device dynamic Vulkan loader & GPU detection (`[Vulkan] Detected GPU: Adreno (TM) 619 API 1.3.128`): **PASS**
- On-device Vulkan `ANativeWindow` swapchain rendering (M0 surface): **NOT TESTED** (pending user confirmation / exported logcat)
- On-device RAM, storage, AVF/pKVM/Gunyah/GenieZone permission probe: **NOT TESTED** (export full diagnostic log via `v0.2.0-m1`)
- VM launch / Windows 11 installer boot / Windows 11 desktop boot: **NOT TESTED**
- Guest display, keyboard, mouse, touch, audio, networking: **NOT TESTED**
- Sustained thermal & FPS benchmarks: **NOT TESTED**
