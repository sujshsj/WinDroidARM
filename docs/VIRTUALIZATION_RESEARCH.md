# Virtualization Backend Research (December 2026)

This document records verified facts regarding legitimate ARM64 virtualization backends on Android for running genuine Windows 11 ARM64 (real Windows NT kernel) without root, bootloader unlock, SELinux bypass, or Secure Boot/TPM bypass.

## 1. Android Virtualization Framework (AVF) & pKVM

- **Source**: [AOSP Virtualization Overview](https://source.android.com/docs/core/virtualization), [Try AVF](https://source.android.com/docs/core/virtualization/tryavf), Android 15/16 CDD §9.17.
- **Architecture**: `com.android.virt` APEX provides `virtualizationservice`, `virtmgr`, and `crosvm` (Rust VMM) on top of pKVM (Pixel/GKI), Qualcomm Gunyah, or MediaTek GenieZone. ARM64 only.
- **APK Access Barrier**: `android.system.virtualmachine.VirtualMachineManager` is `@SystemApi` (not in the public Android SDK). Creating/managing VMs requires `android.permission.MANAGE_VIRTUAL_MACHINE` and custom VM configs require `android.permission.USE_CUSTOM_VIRTUAL_MACHINE`. Ordinary sideloaded/Play Store APKs do not hold these permissions by default. (On debug/dev workflows they may be granted via `adb shell pm grant`, which WinDroid ARM never assumes and checks honestly via `checkSelfPermission`.)
- **Windows 11 ARM64 Gaps in Stock AVF**:
  - Stock AVF is engineered around Microdroid/Linux guests (and the Android 15/16 Linux Terminal app).
  - Running genuine Windows 11 ARM64 requires ARM64 UEFI firmware (e.g., EDK2 `ArmVirtQemu` with Secure Boot certs), ACPI/GICv3/timer tables matching NT requirements, and a genuine TPM 2.0 device (or compliant vTPM).
  - Stock AVF does not expose a production Microsoft-signed Secure Boot UEFI + TPM 2.0 profile for Windows 11 guests to ordinary APKs.

## 2. Qualcomm Gunyah

- **Source**: [Qualcomm Gunyah Hypervisor](https://github.com/quic/gunyah-hypervisor), [Qualcomm Developer Blog (2024)](https://www.qualcomm.com/developer/blog/2024/01/gunyah-hypervisor-software-supporting-protected-vms-android-virtualization-framework).
- **Kernel Interface**: `/dev/gunyah` (upstream Linux/Qualcomm kernel driver).
- **APK Access Barrier**: On retail Snapdragon Android builds, `/dev/gunyah` is restricted by Unix permissions and SELinux policy to system VMM domains (`virtmgr`/`crosvm`), not `untrusted_app`. Normal APKs cannot open `/dev/gunyah` directly. On AVF-enabled Snapdragon devices, Gunyah is accessed indirectly through AVF (subject to AVF permissions above).

## 3. MediaTek GenieZone

- **Source**: [crosvm GenieZone hypervisor backend](https://android.googlesource.com/platform/external/crosvm/+/refs/heads/android15-qpr2-s4-release/hypervisor/src/geniezone/), LWN GenieZone driver patchset (2023).
- **Kernel Interface**: `/dev/gzvm`.
- **Properties**: `ro.boot.hypervisor.version`, `ro.boot.hypervisor.vm.supported`.
- **APK Access Barrier**: Same SELinux and UID restriction as `/dev/kvm` and `/dev/gunyah`; inaccessible directly to `untrusted_app` APKs without root/SELinux modification (explicitly prohibited by WinDroid ARM security rules).

## 4. Direct KVM (`/dev/kvm`)

- Available on certain unlocked/rooted/custom-kernel ARM64 Linux or Android setups, or desktop/server Linux ARM64 hosts.
- On stock non-rooted retail Android devices, `/dev/kvm` is either absent (replaced by pKVM/Gunyah/GenieZone) or blocked by SELinux for `untrusted_app`.
- WinDroid ARM probes `access("/dev/kvm", R_OK | W_OK)` honestly and records exact `errno` (`ENOENT`, `EACCES`, `EPERM`) without attempting escalation.

## 5. Guest Graphics: Virtio-GPU, `viogpudo`, `viogpu3d`, Mesa Venus, Neptune

> Verified status as of December 2026:

| Component | Purpose | License | Windows ARM64 Status | Blocker for Secure Production Use |
|---|---|---|---|---|
| UEFI GOP / `ramfb` | 2D linear framebuffer | Open (EDK2 BSD-2-Clause-Patent) | Bootloader & basic installer display | No 3D; first-priority safe 2D display path |
| `viogpudo` (`virtio-win`) | 2D display-only WDDM driver | BSD-3-Clause (`kvm-guest-drivers-windows`) | ARM64 builds exist in `virtio-win` pre-WHQL / community pipelines | Requires signed driver distribution (WHQL/attestation) for Secure Boot |
| `max8rr8/kvm-guest-drivers-windows` (`viogpu3d`) | 3D WDDM KMD + Mesa d3d10umd -> virgl | BSD-3-Clause | Experimental (PR #943 open; preemption disabled in initial design) | Not WHQL-signed; requires test-signing / Secure Boot off |
| `utmapp/viogpu-wddm` + `utmapp/mesa` | Neptune API serialization + Mesa UMD | BSD-2-Clause (driver), Apache-2.0 (`neptune-protocol`) | Active (`v0.6`, D3D11/Vulkan), test-signed | Test-signed; requires Secure Boot off |
| `arehnman/yttrium-virtio-gpu` | Mesa d3d10umd -> Gallium -> Venus | BSD-3 + MPL-2.0 | Alpha | Test-signed; not WHQL-signed |
| `anonymix007/virtio-drivers-windows-rs` | Rust WDDM KMD + DXVK -> Venus | AGPL-3.0 | Active development | Test-signed; AGPL-3.0 licensing constraints |
| SPICE / shared-memory 2D | Transport/display | LGPL-2.1+ | Useful only as IPC/transport, not a Windows WDDM driver | Needs guest driver + host encoder/decoder |
| Android `AHardwareBuffer` | Zero-copy host texture import | Android NDK public API (API 26+) | Host-side presentation optimization | Does not provide guest D3D/WDDM acceleration |

**Conclusion**:
- WinDroid ARM **never** disables Windows Secure Boot or enables `testsigning` automatically.
- Host Vulkan rendering (M0) uses Android's stock GPU driver solely for presenting the host viewport and diagnostic/2D scanout buffer.
- Guest 3D acceleration stays gated as `UNKNOWN` until a signed, legally distributable WDDM ARM64 virtual GPU stack and compatible host VMM (`crosvm`/Venus/virglrenderer) are genuinely verified on target hardware.

## 6. Supported User-Space Virtualization Backends

- Software emulation (e.g., QEMU TCG) is slow for Windows 11 ARM64 and must **never** bundle untrusted or unlicensed binaries. WinDroid ARM does not embed QEMU or prebuilt firmware blobs; its `UserspaceArm64Backend` reports `NOT_IMPLEMENTED` / `NOT_AVAILABLE` until a clean, audited, compatible open-source VMM payload with legitimate UEFI/vTPM integration is supplied and verified.
