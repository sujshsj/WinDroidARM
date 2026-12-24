# WinDroid ARM — Known Limitations & Blockers

1. **Original commit `46633f9` unavailable in this environment**:
   The repository `/home/antigravity/WinDroidARM` was not present in the remote Linux VM, not uploaded to `/home/antigravity/upload`, and not visible in the connected GitHub account (`sujshsj`). This repository was rebuilt cleanly to match the exact requested architecture.

2. **No physical ARM64 Android device in build environment**:
   All development and automated tests ran on an `x86_64` Ubuntu 24.04 VM. Real-device Vulkan rendering (Level 2) and runtime hypervisor/permission probing could not be executed here and are explicitly marked `NOT TESTED`.

3. **Normal APK hypervisor access restrictions on stock Android**:
   - AVF (`android.system.virtualmachine.VirtualMachineManager`) is `@SystemApi` and requires `MANAGE_VIRTUAL_MACHINE` and `USE_CUSTOM_VIRTUAL_MACHINE`, which ordinary non-rooted APKs do not receive automatically.
   - `/dev/kvm`, `/dev/gunyah`, and `/dev/gzvm` are blocked by Unix UID permissions and SELinux policy for `untrusted_app` domains.
   - WinDroid ARM deliberately refuses to root, unlock bootloaders, disable SELinux, or bypass private API gates.

4. **Missing production Windows 11 ARM64 UEFI Secure Boot + TPM 2.0 stack**:
   - Stock AVF is designed around Linux/Microdroid workloads and does not ship a Microsoft-signed Secure Boot ARM64 UEFI firmware + TPM 2.0 device profile for third-party APKs.
   - All VM backends therefore honestly report `HARDWARE_ONLY_NO_PERMISSION`, `MISSING_PREREQUISITES`, `NOT_AVAILABLE`, or `NOT_IMPLEMENTED`, and never simulate a running Windows desktop.

5. **Guest Windows ARM64 3D acceleration blocker**:
   - Open-source Virtio-GPU WDDM 3D drivers (`max8rr8` `viogpu3d`, `utmapp/viogpu-wddm` + Neptune, `yttrium-virtio-gpu`, `virtio-drivers-windows-rs`) are not WHQL/Dev-Portal-signed and currently require Windows `testsigning` with Secure Boot disabled.
   - Because WinDroid ARM strictly prohibits Secure Boot bypasses, guest 3D acceleration remains disabled and reported as `UNKNOWN`. Prioritized future display path is 2D UEFI GOP / `virtio-gpu` (`viogpudo`).

6. **Windows 11 ARM64 ISO distribution**:
   - Microsoft issues time-limited interactive download links from `https://www.microsoft.com/software-download/windows11arm64`.
   - WinDroid ARM never downloads the multi-GB ISO automatically, blocks non-Microsoft HTTPS hosts, and never fabricates SHA-256 checksums.

7. **Release APK signing**:
   - For local QA reproducibility, `release` uses the local Android debug signing key (`signingConfigs.getByName("debug")`). Replace with a dedicated private release keystore before any public distribution.
