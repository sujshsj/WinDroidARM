# WinDroid ARM — Device Compatibility Matrix

Capability statuses used strictly throughout code and docs:
`UNKNOWN` | `DETECTED` | `HARDWARE_CAPABLE` | `BACKEND_ACCESSIBLE` | `VM_BOOT_TESTED` | `WINDOWS_BOOT_TESTED` | `GPU_ACCELERATION_TESTED`

> No device is marked compatible merely because its chipset theoretically supports virtualization. One physical ARM64 device (**Xiaomi `25057RN09I` / `SM6375`**) has been verified for **Level 2 (M0 Vulkan rendering)**; zero physical devices have been Windows 11 boot-tested.

| Profile ID | Family | GPU Family | Expected Hypervisor | Host Hardware | Virtualization APK Access | Windows 11 Boot | Guest 3D Accel | Evidence / Notes |
|---|---|---|---|---|---|---|---|---|
| `qualcomm-snapdragon-elite-sm8750` | Qualcomm Snapdragon 8 Elite (`SM8750`) | Adreno 830 | Gunyah / AVF | `DETECTED` | OEM firmware dependent | `UNKNOWN` | `UNKNOWN` | Runtime probe required; no Windows boot test. |
| `qualcomm-snapdragon-8gen3-avf` | Qualcomm Snapdragon 8 Gen 3 (`SM8650`) | Adreno 750 | Gunyah / AVF | `DETECTED` | Restricted (SELinux / `@SystemApi`) | `UNKNOWN` | `UNKNOWN` | Gunyah documented (2024); direct `/dev/gunyah` blocked for `untrusted_app`. |
| `qualcomm-snapdragon-8gen2-sm8550` | Qualcomm Snapdragon 8 Gen 2 (`SM8550`) | Adreno 740 | Gunyah / AVF (OEM dep.) | `DETECTED` | Runtime probe required | `UNKNOWN` | `UNKNOWN` | Flagship family (S23, OnePlus 11, Xiaomi 13). |
| `qualcomm-snapdragon-8gen1-sm8450` | Qualcomm Snapdragon 8 Gen 1 (`SM8450`) | Adreno 730 | Gunyah (OEM dep.) | `DETECTED` | Typically restricted | `UNKNOWN` | `UNKNOWN` | Android 12-era ARM64 SoC. |
| `qualcomm-snapdragon-7pgen3-sm7675` | Qualcomm Snapdragon 7+ Gen 3 (`SM7675`) | Adreno 732 | Gunyah / AVF (OEM dep.) | `DETECTED` | Runtime probe required | `UNKNOWN` | `UNKNOWN` | Upper-midrange ARM64 SoC. |
| `qualcomm-snapdragon-7sgen2-sm7435` | Qualcomm Snapdragon 7s Gen 2 (`SM7435`) | Adreno 710 | AVF / Gunyah (unlikely) | `DETECTED` | Runtime probe required | `UNKNOWN` | `UNKNOWN` | Midrange ARM64 SoC. |
| `qualcomm-snapdragon-695-sm6375` | Qualcomm Snapdragon 695 / 6s Gen 3 (`SM6375`, Xiaomi `25057RN09I`) | Adreno (TM) 619 (Vulkan `1.3.128`, driver `0762.40`) | AVF unavailable (`feature=false`) | `HARDWARE_CAPABLE` (**real device!**) | **Blocked** (`feature=false`, `AVF APEX=true`, perms false, `/dev/{kvm,gunyah,gzvm}` `errno=2`) | `UNKNOWN` | `UNKNOWN` | **Verified (`v0.2.0-m1`–`v0.4.0-m3`):** `5/10 PASS` pre-flight; **Level 2 M0 PASSED** (47 frames, 0 dropped, 30.94 FPS, clean detach); **32 GiB sparse GPT PASSED** (`AllChecksPassed=true`, 3 parts, symmetric CRCs); **ISO & `IsoBootAnalyzer` PASSED** (`26300.9457`, Authenticode `9632 B`). VM boot halted on stock device. |
| `qualcomm-snapdragon-generic` | Qualcomm Snapdragon | Adreno | Gunyah / AVF | `DETECTED` | Unknown until scan | `UNKNOWN` | `UNKNOWN` | Generic fallback. |
| `mediatek-dimensity-9400-mt6991` | MediaTek Dimensity 9400 (`MT6991`) | Immortalis-G925 | GenieZone / AVF | `DETECTED` | Restricted (`/dev/gzvm`) | `UNKNOWN` | `UNKNOWN` | Flagship ARMv9.2 SoC. |
| `mediatek-dimensity-9300-mt6989` | MediaTek Dimensity 9300 (`MT6989`) | Immortalis-G720 | GenieZone / AVF | `DETECTED` | Restricted (`/dev/gzvm`) | `UNKNOWN` | `UNKNOWN` | AOSP `crosvm` includes GenieZone backend; blocked for normal APKs. |
| `mediatek-dimensity-9200-mt6985` | MediaTek Dimensity 9200 (`MT6985`) | Immortalis-G715 | GenieZone / AVF | `DETECTED` | Runtime probe required | `UNKNOWN` | `UNKNOWN` | Flagship Dimensity family. |
| `mediatek-dimensity-8300-mt6897` | MediaTek Dimensity 8300 (`MT6897`) | Mali-G615 | GenieZone (OEM dep.) | `DETECTED` | Runtime probe required | `UNKNOWN` | `UNKNOWN` | Upper-midrange MediaTek SoC. |
| `mediatek-dimensity-generic` | MediaTek Dimensity | Mali / Immortalis | GenieZone / AVF | `DETECTED` | Unknown until scan | `UNKNOWN` | `UNKNOWN` | Generic fallback. |
| `google-tensor-pixel-9-pkvm` | Google Pixel 9 (Tensor G4) | Mali-G715 | pKVM / AVF | `DETECTED` | Requires `@SystemApi` perms | `UNKNOWN` | `UNKNOWN` | Target for verifying AVF `feature=true`. |
| `google-tensor-g3-g4-pkvm` | Google Tensor | Mali / Immortalis | pKVM / AVF | `DETECTED` | Requires `@SystemApi` perms | `UNKNOWN` | `UNKNOWN` | Android 13–16 CDD §9.17; lacks Windows Secure Boot UEFI + TPM 2.0 profile. |
| `samsung-exynos-2500-s5e9955` | Samsung Exynos 2500 (`s5e9955`) | Xclipse 950 | AVF / pKVM (OEM dep.) | `DETECTED` | OEM dependent | `UNKNOWN` | `UNKNOWN` | One UI build dependent. |
| `samsung-exynos-2400-s5e9945` | Samsung Exynos 2400 (`s5e9945`) | Xclipse 940 | AVF / pKVM (OEM dep.) | `DETECTED` | OEM dependent | `UNKNOWN` | `UNKNOWN` | Galaxy S24 Exynos family. |
| `samsung-exynos-xclipse` | Samsung Exynos | Xclipse | AVF / pKVM (OEM dep.) | `DETECTED` | OEM dependent | `UNKNOWN` | `UNKNOWN` | Generic fallback. |
| `dynamic-generic-arm64` | Any other ARM64 SoC | Dynamic Vulkan probe | Runtime probe | Dynamic | Dynamic | `UNKNOWN` | `UNKNOWN` | Evaluated without hardcoded model list. |
