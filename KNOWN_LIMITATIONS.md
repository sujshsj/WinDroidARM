# WinDroid ARM — Known Limitations & Blockers

1. **Original commit `46633f9` unavailable in this environment**:
   The repository `/home/antigravity/WinDroidARM` was not present in the remote Linux VM, not uploaded to `/home/antigravity/upload`, and not visible in the connected GitHub account (`sujshsj`). This repository was rebuilt cleanly to match the exact requested architecture.

2. **No physical ARM64 Android device inside the build VM (partial external user testing)**:
   All automated tests and builds ran on an `x86_64` Ubuntu 24.04 VM. One physical device (**Xiaomi `25057RN09I` / `SM6375`, Android 16**) has verified **Level 2 (M0 Vulkan rendering)**, hardware scanning, hypervisor probing, and official ISO downloading via user-exported logs. Multi-device validation remains `NOT TESTED`.

3. **Normal APK hypervisor access restrictions on stock Android**:
   - AVF (`android.system.virtualmachine.VirtualMachineManager`) is `@SystemApi` and requires `MANAGE_VIRTUAL_MACHINE` and `USE_CUSTOM_VIRTUAL_MACHINE`, which ordinary non-rooted APKs do not receive automatically (confirmed on Xiaomi `25057RN09I`: `AVF APEX=true`, `managePerm=false`, `customPerm=false`).
   - `/dev/kvm`, `/dev/gunyah`, and `/dev/gzvm` are absent or blocked (`errno=2` on Xiaomi `25057RN09I`) by kernel config, Unix UID permissions, and SELinux policy for `untrusted_app` domains.
   - WinDroid ARM deliberately refuses to root, unlock bootloaders, disable SELinux, or bypass private API gates.

4. **Missing production Windows 11 ARM64 UEFI Secure Boot + TPM 2.0 stack**:
   - Stock AVF is designed around Linux/Microdroid workloads and does not ship a Microsoft-signed Secure Boot ARM64 UEFI firmware + TPM 2.0 device profile for third-party APKs.
   - All VM backends therefore honestly report `HARDWARE_ONLY_NO_PERMISSION`, `MISSING_PREREQUISITES`, `NOT_AVAILABLE`, or `NOT_IMPLEMENTED`, and never simulate a running Windows desktop.

5. **No QEMU & why ISO reverse-engineering cannot bypass hypervisor/boot requirements**:
   - Per user direction, **QEMU is not used in WinDroid ARM**; VM launch specs target native **AVF / `crosvm`** exclusively.
   - The genuine Windows 11 ARM64 kernel (`ntoskrnl.exe`) cannot run natively on top of Android's Linux kernel or without a hypervisor: it requires ARM64 EL1/EL2 exception levels, GICv3 interrupt virtualization, architectural timers, ACPI tables, UEFI Runtime Services, Secure Boot, and TPM 2.0.
   - Modifying, patching, or reverse-engineering a proprietary Microsoft Windows ISO to bypass licensing/Secure Boot/TPM checks is both legally prohibited and technically incapable of removing the hypervisor requirement.
   - WinDroid ARM provides **`IsoBootAnalyzer`**, a strictly **read-only** boot-structure inspector (El Torito UEFI `0xEF`, UDF AVDP, FAT12/16 `BOOTAA64.EFI`, PE32+ `0xAA64`, Authenticode signature presence) that always reports `canRunDirectlyWithoutHypervisor = false`.

6. **Guest Windows ARM64 3D acceleration blocker**:
   - Open-source Virtio-GPU WDDM 3D drivers (`max8rr8` `viogpu3d`, `utmapp/viogpu-wddm` + Neptune, `yttrium-virtio-gpu`, `virtio-drivers-windows-rs`) are not WHQL/Dev-Portal-signed and currently require Windows `testsigning` with Secure Boot disabled.
   - Because WinDroid ARM strictly prohibits Secure Boot bypasses, guest 3D acceleration remains disabled and reported as `UNKNOWN`. Prioritized future display path is 2D UEFI GOP / `virtio-gpu` (`viogpudo`).

7. **Windows 11 ARM64 ISO distribution**:
   - Microsoft issues time-limited interactive download links from `https://www.microsoft.com/software-download/windows11arm64`.
   - WinDroid ARM requires explicit user interaction/confirmation before starting the multi-GB download, locks downloads to official Microsoft HTTPS hosts, and never fabricates SHA-256 checksums.

8. **Release APK signing**:
   - For local QA reproducibility, `release` uses the local Android debug signing key (`signingConfigs.getByName("debug")`). Replace with a dedicated private release keystore before any public distribution.
