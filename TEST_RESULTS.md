# WinDroid ARM — Test Results

## Automated Host-Side Native Tests (CTest)

Command: `ctest --test-dir native/build-host --output-on-failure`

| Suite | Checks | Result | Coverage |
|---|---|---|---|
| `test_core` | 32 | **PASS** | `Logger` ring cap, `SessionManager` transitions, `RecoveryManager` backoff/breaker/non-retryable filtering, `ResourceManager` budget & leak checks, `PerformanceEngine` frame pacing & thermal vCPU caps |
| `test_scanner_compat` | 29 | **PASS** | ARM64 `/proc/cpuinfo` & `/proc/meminfo` parsing, SoC vendor inference (incl. `SM6375` -> `Qualcomm`), `CompatibilityDatabase` profile matching, dynamic unknown-ARM64 evaluation, anti-overclaim invariants |
| `test_vm_backends` | 20 | **PASS** | `VmConfig` policy validation (ARM64, RAM <=75%, Secure Boot/TPM 2.0 locked ON, experimental 3D blocked), `BackendRegistry` honest `NOT_AVAILABLE` / `NOT_IMPLEMENTED` / `HARDWARE_ONLY_NO_PERMISSION` reporting |
| `test_iso_verifier` | 14 | **PASS** | NIST FIPS 180-4 SHA-256 test vectors, constant-time checksum compare, synthetic ISO-9660 PVD parsing & file inspection |
| `test_iso_boot_analyzer` | 21 | **PASS** | Strictly read-only ISO-9660 El Torito Boot Record/Catalog (UEFI `0xEF`), ECMA-167 UDF AVDP, FAT12/16 `EFI/BOOT/BOOTAA64.EFI`, PE32+ `0xAA64`/`Subsystem=10`/Authenticode `DataDirectory[4]`, `canRunDirectlyWithoutHypervisor == false` invariant |
| `test_display_input` | 19 | **PASS** | `DisplayBuffer` dimension checks, stride packing, dirty-rect clamping, `InputEventQueue` bounded FIFO drop count |
| `test_vulkan_m0` | 17 | **PASS** | Embedded SPIR-V magic/size checks, `VulkanDetector` version/vendor formatters, live host Vulkan probe, safe host `AttachSurface` rejection, JSON serialization, zero resource leaks |
| `test_virtual_disk` | 22 | **PASS** | IEEE CRC32 vector, sparse 24 GiB raw GPT disk creation (Protective MBR, primary+backup GPT, ESP/MSR/BasicData), QCOW2 v3 header inspection |
| `test_uefi_tpm_preflight` | 20 | **PASS** | Synthetic & real EDK2 `AAVMF_CODE.ms.fd` / `AAVMF_VARS.ms.fd` page-aligned `_FVH` checksum validation, NVRAM clone, TPM probe honesty, 10-gate `BootPreflightChecker` (with `IsoBootAnalyzer` + native AVF/`crosvm` spec), policy enforcement |

**Total Native Checks**: **194/194 PASS (9/9 suites, 0.16s)**.

## Static Analysis

- `cppcheck --enable=warning,performance,portability --std=c++20 -I native/include --quiet native/src`
- Re-run after adding `iso_boot_analyzer` and updating `hardware_detector` / `boot_preflight` / `vm_backends`: **0 findings**.

## Shader Compilation

- `glslangValidator -V --target-env vulkan1.1`:
  - `native/shaders/fullscreen_quad.vert` -> valid SPIR-V (`0x07230203`) — **PASS**
  - `native/shaders/framebuffer_blit.frag` -> valid SPIR-V (`0x07230203`) — **PASS**

## Historical Host-VM EDK2 ARM64 UEFI + TPM 2.0 + Sparse GPT Disk Smoke Test (Non-Windows)

> Note: As of `v0.3.0-m2`, **QEMU is not used or referenced inside WinDroid ARM app launch specs** (native AVF / `crosvm` specs only). The test below is preserved solely as historical validation of our generated GPT disk, `_FVH` firmware parser, and TPM 2.0 handshake.

Verified on `v0.2.0-m1` inside this Ubuntu 24.04 VM using `qemu-system-aarch64` `8.2.2`, `qemu-efi-aarch64` `2024.02`, and `swtpm` `0.7.3`:

- `VirtualDiskManager::CreateSparseRawDisk(32 GiB, initGpt=true)`: **PASS** (`34,359,738,368` bytes logical, **`40,960` bytes allocated on disk**, valid Protective MBR + primary/backup GPT + CRC32 + ESP 260 MiB + MSR 16 MiB + Basic Data).
- `UefiFirmwareManager`: **PASS** (validated real `/usr/share/AAVMF/AAVMF_CODE.ms.fd` `_FVH` at `0x1000` and cloned `AAVMF_VARS.ms.fd`).
- `TpmProbe` + `swtpm --tpm2`: **PASS** (socket detected `accessibleTpmAvailable=true`; live `SWTPM_IO_Read`/`Write` handshake).
- Real EDK2 AArch64 UEFI Boot: **PASS** — `UEFI firmware (version 2024.02-2ubuntu0.10 built at 15:40:28 on Sep 23 2026)`, `PciRoot(0x0)/Pci(0x3,0x0): Not Found` (no ISO attached).
- **Windows 11 ARM64 OS Boot:** **NOT TESTED** in host VM.

## Android JVM Unit Tests

Command: `gradle --no-daemon testDebugUnitTest`

| Suite | Tests | Failures | Errors | Skipped | Time |
|---|---|---|---|---|---|
| `org.windroid.arm.VmAndIsoUnitTest` | 7 | 0 | 0 | 0 | 0.352s |

Includes `VirtualDisk`/`UefiFirmware`/`BootPreflight` (AVF/`crosvm` spec) JSON parsers, `LogExportManager` URL redaction/formatting, `OfficialMicrosoftDownloadPolicy` allowlist/spoof-rejection, ISO detection, filename sanitization, metered warning, `VmController` security policies, and `NativeJsonParser` tests.

## Physical Android Device Tests (Xiaomi `25057RN09I` — `SM6375`, Android 16 / API 36)

Verified across user-exported diagnostic reports on **`v0.2.0-m1`** (`2026-12-24T06:55:59Z`) and **`v0.3.0-m2`** (`2026-12-24T07:07:05Z`, kernel `6.1.157-android14-11-g78a0a76cd7b7-ab15497637`):

- APK install & launch (`arm64-v8a`, `libwindroid_jni.so` JNI load): **PASS** (`v0.3.0-m2`, PID `26078`, zero crashes/ANRs)
- On-device hardware scanner (`arch=arm64-v8a`, `soc=SM6375 (Qualcomm)`, `cores=8`, `RAM=7.3 GiB usable` / `7,812,030,464` B, `Storage avail=50 GiB` / `54,171,996,160` B): **PASS** *(Qualcomm vendor & decimal GiB RAM fixes verified on real device in `v0.3.0-m2`)*
- On-device dynamic Vulkan loader & GPU detection (`Adreno (TM) 619`, inst `1.4.0`, dev `1.3.128`, `maxImage2D=16384`, `ExtCount=93`, `graphicsQueue=true`, `swapchain=true`, `androidSurface=true`, `AHB=true`, `/vendor/lib64/hw/vulkan.adreno.so` driver **`0762.40`**, shader compiler `E031.45.02.26`, build date `07/16/25`): **PASS**
- **LEVEL 2 — On-device Vulkan `ANativeWindow` swapchain rendering (M0 surface)**: **PASS** (`v0.2.0-m1`: `FramesPresented=47`, **`Dropped=0`**, `AvgMs=32.319`, `P95Ms=33.9623`, **`MeasuredFps=30.9416`**, 3 clean attach/detach cycles)
- **Official Microsoft Windows 11 ARM64 ISO auto-download**: **PASS** (`Windows11_Client_arm64_en-us_26300_9457.iso`, `CCCOMA_A64FRE_EN-US_DV9`, `8,528,523,264` bytes / `8133 MiB`)
- **Read-only `IsoBootAnalyzer` on real Windows 11 `26300.9457` ISO (`v0.3.0-m2` Gate 6)**: **PASS** — `El Torito UEFI + PE32+ ARM64 BOOTAA64.EFI (signed)` (verified zero modification, zero bypass)
- On-device AVF/hypervisor permission & feature probe (`v0.3.0-m2`): **PASS** — `/dev/{kvm,gunyah,gzvm}` absent (`errno=2`), `vmSupported=false`, `AVF APEX=true`, **`android.software.virtualization_framework` `feature=false`**, `managePerm=false`, `customPerm=false`
- Boot Pre-Flight evaluation (`v0.3.0-m2`): `BLOCKED_PLATFORM_OR_ASSETS (4/10 PASS)` — ARM64, Storage, Vulkan M0, ISO (Read-Only Check) passed; RAM warned (`7.3 GiB usable`); Disk/UEFI/VARS not configured; Hypervisor (No QEMU) & TPM 2.0 `BLOCKED`
- **Android 16 non-root PID logcat capture (`v0.3.0-m2`)**: **PASS** (zero timeout, full PID `26078` threadtime logcat captured including `AdrenoVK-0` driver metadata)
- ISO full SHA-256 verification completion: `VERIFYING` in progress during export *(wait for completion on 8.53 GB file to record final SHA-256)*
- VM launch / Windows 11 installer boot / Windows 11 desktop boot: **BLOCKED / NOT TESTED** (platform lacks AVF feature, permissions, `/dev/{kvm,gunyah,gzvm}`, and TPM 2.0)
- Guest display, keyboard, mouse, touch, audio, networking: **NOT TESTED**
