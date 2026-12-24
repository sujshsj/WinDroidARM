# WinDroid ARM — Device Compatibility Matrix

Capability statuses used strictly throughout code and docs:
`UNKNOWN` | `DETECTED` | `HARDWARE_CAPABLE` | `BACKEND_ACCESSIBLE` | `VM_BOOT_TESTED` | `WINDOWS_BOOT_TESTED` | `GPU_ACCELERATION_TESTED`

> No device is marked compatible merely because its chipset theoretically supports virtualization. One physical ARM64 device (**Xiaomi `25057RN09I` / `SM6375`**) has been verified for **Level 2 (M0 Vulkan rendering)**; zero physical devices have been Windows 11 boot-tested.

| Profile ID | Family | GPU Family | Expected Hypervisor | Host Hardware | Virtualization APK Access | Windows 11 Boot | Guest 3D Accel | Evidence / Notes |
|---|---|---|---|---|---|---|---|---|
| `qualcomm-snapdragon-8gen-avf` | Qualcomm Snapdragon (`SM8650`) | Adreno 750 | Gunyah / AVF | `DETECTED` | Restricted (SELinux / `@SystemApi`) | `UNKNOWN` | `UNKNOWN` | Gunyah hypervisor documented (2024); direct `/dev/gunyah` blocked for `untrusted_app`. |
| `qualcomm-snapdragon-elite-sm8750` | Qualcomm Snapdragon (`SM8750`) | Adreno 830 | Gunyah / AVF | `DETECTED` | OEM firmware dependent | `UNKNOWN` | `UNKNOWN` | Requires runtime probe; no retail Windows boot test performed. |
| `qualcomm-snapdragon-695-sm6375` | Qualcomm Snapdragon 695 / 6s Gen 3 (`SM6375`, Xiaomi `25057RN09I`) | Adreno (TM) 619 (Vulkan `1.3.128`, `HostGraphics=BACKEND_ACCESSIBLE`) | AVF / pKVM (`HARDWARE_CAPABLE` APEX only) | `HARDWARE_CAPABLE` (**real device!**) | **Blocked** (`AVF APEX=true`, `managePerm=false`, `customPerm=false`, `/dev/{kvm,gunyah,gzvm}` `errno=2`) | `UNKNOWN` | `UNKNOWN` | **Verified export (`2026-12-24T06:55:59Z`, `v0.2.0-m1`):** Android 16 (API 36), kernel `6.1.157-android14-11-g78a0a76cd7b7-ab15497637`, 8 cores, `7.3 GiB usable` RAM (`7,812,030,464` B), `50 GiB free` storage. **Level 2 M0 PASSED:** 47 frames, 0 dropped, 32.32 ms avg, 30.94 FPS. **ISO auto-download PASSED:** `8,528,523,264` B (`CCCOMA_A64FRE_EN-US_DV9`). |
| `qualcomm-snapdragon-generic` | Qualcomm Snapdragon | Adreno | Gunyah / AVF | `DETECTED` | Unknown until runtime scan | `UNKNOWN` | `UNKNOWN` | Evaluated dynamically on-device. |
| `mediatek-dimensity-9300-9400` | MediaTek Dimensity (`MT6989`) | Immortalis-G720 | GenieZone / AVF | `DETECTED` | Restricted (`/dev/gzvm` SELinux) | `UNKNOWN` | `UNKNOWN` | AOSP `crosvm` includes GenieZone backend; direct access blocked for normal APKs. |
| `mediatek-dimensity-generic` | MediaTek Dimensity | Mali / Immortalis | GenieZone / AVF | `DETECTED` | Unknown until runtime scan | `UNKNOWN` | `UNKNOWN` | Evaluated dynamically on-device. |
| `google-tensor-g3-g4-pkvm` | Google Tensor | Mali / Immortalis | pKVM / AVF | `DETECTED` | Requires `MANAGE_VIRTUAL_MACHINE` + `USE_CUSTOM_VIRTUAL_MACHINE` | `UNKNOWN` | `UNKNOWN` | AVF present per Android 13–16 CDD §9.17; lacks stock Windows Secure Boot UEFI + TPM 2.0 profile. |
| `samsung-exynos-xclipse` | Samsung Exynos | Xclipse | AVF / pKVM (OEM dependent) | `DETECTED` | OEM dependent | `UNKNOWN` | `UNKNOWN` | Evaluated dynamically on-device. |
| `dynamic-generic-arm64` | Any other ARM64 SoC | Dynamic Vulkan probe | Runtime probe | Dynamic | Dynamic | `UNKNOWN` | `UNKNOWN` | Evaluated without requiring hardcoded model list. |
