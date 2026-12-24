# WinDroid ARM — Test Results

## Automated Host-Side Native Tests (CTest)

Command: `ctest --test-dir native/build-host --output-on-failure`

| Suite | Checks | Result | Coverage |
|---|---|---|---|
| `test_core` | 32 | **PASS** | `Logger` ring cap, `SessionManager` transitions, `RecoveryManager` backoff/breaker/non-retryable filtering, `ResourceManager` budget & leak checks, `PerformanceEngine` frame pacing & thermal vCPU caps |
| `test_scanner_compat` | 104 | **PASS** | ARM64 `/proc/cpuinfo` & `/proc/meminfo` parsing, SoC vendor inference, **18-profile** anti-overclaim invariants (ZERO claim Windows boot/3D accel), Dimensity/Exynos/Pixel 9/SM6375/SM8650 matching |
| `test_vm_backends` | 23 | **PASS** | `VmConfig` policy validation, modular `RegisterBackend`, `VmmCapabilityDescriptor` JSON, `BuildNotImplementedStatus`, honest backend reporting |
| `test_iso_verifier` | 14 | **PASS** | NIST FIPS 180-4 SHA-256 test vectors, constant-time checksum compare, synthetic ISO-9660 PVD parsing & file inspection |
| `test_iso_boot_analyzer` | 21 | **PASS** | Strictly read-only ISO-9660 El Torito Boot Record/Catalog (UEFI `0xEF`), ECMA-167 UDF AVDP, FAT12/16 `EFI/BOOT/BOOTAA64.EFI`, PE32+ `0xAA64`/`Subsystem=10`/Authenticode `DataDirectory[4]`, `canRunDirectlyWithoutHypervisor == false` invariant |
| `test_display_input` | 19 | **PASS** | `DisplayBuffer` dimension checks, stride packing, dirty-rect clamping, `InputEventQueue` bounded FIFO drop count |
| `test_vulkan_m0` | 17 | **PASS** | Embedded SPIR-V magic/size checks, `VulkanDetector` version/vendor formatters, live host Vulkan probe, safe host `AttachSurface` rejection, JSON serialization, zero resource leaks |
| `test_virtual_disk` | 40 | **PASS** | IEEE CRC32 vector, sparse 24 GiB raw GPT creation, **deep `ValidateGptDisk()`** (MBR, primary+backup CRCs, mirror symmetry, byte-for-byte array equality, overlap check, corruption detection), QCOW2 v3 header inspection |
| `test_uefi_tpm_preflight` | 53 | **PASS** | Synthetic & real EDK2 `_FVH` validation, NVRAM clone, **UEFI SPDX catalog** (`BSD-2-Clause-Patent`, `bundledInApk=false`), **software TPM 2.0 catalog** (`BSD-3-Clause`, `NOT_IMPLEMENTED`), **TPM2 header framing validator**, `UnavailableSwtpmBackend` honesty, 10-gate `BootPreflightChecker` |

**Total Native Checks**: **323/323 PASS (9/9 suites, 0.17s)**.

## Static Analysis

- `cppcheck --enable=warning,performance,portability --std=c++20 -I native/include --quiet native/src`
- Re-run for `v0.4.0-m3`: **0 findings**.

## Shader Compilation

- `glslangValidator -V --target-env vulkan1.1`:
  - `native/shaders/fullscreen_quad.vert` -> valid SPIR-V (`0x07230203`) — **PASS**
  - `native/shaders/framebuffer_blit.frag` -> valid SPIR-V (`0x07230203`) — **PASS**

## Historical Host-VM EDK2 ARM64 UEFI + TPM 2.0 + Sparse GPT Disk Smoke Test (Non-Windows)

> Note: As of `v0.3.0-m2`+, **QEMU is not used or referenced inside WinDroid ARM app launch specs** (native AVF / `crosvm` specs only). The test below is preserved solely as historical validation of our generated GPT disk, `_FVH` firmware parser, and TPM 2.0 handshake.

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
| `org.windroid.arm.VmAndIsoUnitTest` | 8 | 0 | 0 | 0 | 0.302s |

Includes `PersistedIsoVerification` file matching + strict 64-hex SHA-256 validation, `GptValidation`/`CatalogEntry`/`VmmCapability`/`VirtualDisk`/`UefiFirmware`/`BootPreflight` JSON parsers, `LogExportManager` URL redaction/formatting, `OfficialMicrosoftDownloadPolicy`, `VmController` security policies, and `NativeJsonParser` tests.

## Physical Android Device Tests (Xiaomi `25057RN09I` — `SM6375`, Android 16 / API 36)

Verified across user-exported diagnostic reports on `v0.2.0-m1`, `v0.3.0-m2`, and **`v0.4.0-m3`** (`2026-12-24T07:29:49Z`, kernel `6.1.157-android14-11-g78a0a76cd7b7-ab15497637`, PID `11885`):

- APK install & launch (`arm64-v8a`, `libwindroid_jni.so` JNI load): **PASS** (`v0.4.0-m3`, zero crashes/ANRs)
- On-device hardware scanner (`SM6375 (Qualcomm)`, `8 cores`, `7.3 GiB usable` RAM, `50 GiB free` storage): **PASS**
- On-device dynamic Vulkan loader & GPU detection (`Adreno (TM) 619`, inst `1.4.0`, dev `1.3.128`, `maxImage2D=16384`, `ExtCount=93`, driver **`0762.40`**, shader compiler `E031.45.02.26`, build date `07/16/25`): **PASS**
- **LEVEL 2 — On-device Vulkan `ANativeWindow` swapchain rendering (M0 surface)**: **PASS** (`v0.2.0-m1`: `FramesPresented=47`, **`Dropped=0`**, `AvgMs=32.319`, `P95Ms=33.9623`, **`MeasuredFps=30.9416`**; `v0.4.0-m3`: clean `IDLE -> INITIALIZING -> ACTIVE -> STOPPING -> STOPPED`, `Vulkan surface detached cleanly.`)
- **Official Microsoft Windows 11 ARM64 ISO auto-download**: **PASS** (`Windows11_Client_arm64_en-us_26300_9457.iso`, `CCCOMA_A64FRE_EN-US_DV9`, `8,528,523,264` bytes / `8133 MiB`)
- **Read-only `IsoBootAnalyzer` full report (`v0.4.0-m3`)**: **PASS** — `ElTorito=true CatalogValid=true Uefi0xEF=true UdfAVDP=true`, `BOOTAA64.EFI=true PE32+=true Machine=0xaa64 Subsystem=10 Signed=true (9632 bytes)`, `GenuineArm64UefiIso=true CanRunWithoutHypervisor=false`
- **Sparse 32 GiB GPT Disk creation & deep `ValidateGptDisk()` (`v0.4.0-m3`)**: **PASS** — `AllChecksPassed=true Partitions=3 GUID=57494E27-4131-4063-A34D-631041A66311`, `MBR=true PrimaryHdr=true BackupHdr=true MirrorSym=true PrimaryCRC=true BackupCRC=true ArraysMatch=true NonOverlap=true ESP=true MSR=true BasicData=true`, `0 MiB allocated`
- **Boot Pre-Flight evaluation (`v0.4.0-m3`)**: **`5/10 PASS`** (`BLOCKED_PLATFORM_OR_ASSETS`) — ARM64, Storage, Vulkan M0, ISO (Read-Only), Virtual Disk (GPT) all **PASS**; RAM warned; UEFI CODE/VARS not configured; Hypervisor (No QEMU) & TPM 2.0 **BLOCKED**
- **Android 16 non-root PID logcat + predictive back fix (`v0.4.0-m3`)**: **PASS** (zero timeout, `OnBackInvokedCallback` warning completely gone; non-fatal `qdgralloc` format `0x3b` probe logged during Adreno Vulkan init)
- Persisted ISO SHA-256 verification on `v0.4.0-m3`: **PENDING** (tap **Verify ISO** in `v0.4.0-m3` to compute & persist hash)
- On-device AVF/hypervisor probe: `/dev/{kvm,gunyah,gzvm}` absent (`errno=2`), `vmSupported=false`, `AVF APEX=true`, **`feature=false`**, `managePerm=false`, `customPerm=false`
- VM launch / Windows 11 installer boot / Windows 11 desktop boot: **INTENTIONALLY HALTED / BLOCKED** on stock Xiaomi `SM6375`
