# WinDroid ARM

WinDroid ARM is an Android `arm64-v8a` native virtualization host and diagnostic application built around a C++20 Native Driver Core, M0 Vulkan host rendering pipeline, multi-device compatibility database, modular virtualization backend probes, and official Microsoft Windows 11 ARM64 ISO manager.

> **Important honesty notice**: This application is **not** a Windows launcher, theme, remote desktop client, Wine wrapper, or simulated Windows UI. Windows 11 ARM64 VM execution is enabled **only** when a legitimate, runtime-accessible ARM64 hypervisor backend providing UEFI Secure Boot and TPM 2.0 is available. On stock non-rooted Android devices without privileged AVF permissions and a UEFI/vTPM Windows guest stack, WinDroid ARM honestly reports `HARDWARE_ONLY_NO_PERMISSION` / `NOT_AVAILABLE` / `NOT_IMPLEMENTED`.

## Project Status

See:
- [`PROGRESS.md`](PROGRESS.md)
- [`BUILD_STATUS.md`](BUILD_STATUS.md)
- [`TEST_RESULTS.md`](TEST_RESULTS.md)
- [`DEVICE_COMPATIBILITY.md`](DEVICE_COMPATIBILITY.md)
- [`KNOWN_LIMITATIONS.md`](KNOWN_LIMITATIONS.md)
- [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md)
- [`docs/VIRTUALIZATION_RESEARCH.md`](docs/VIRTUALIZATION_RESEARCH.md)
- [`docs/GRAPHICS_PIPELINE.md`](docs/GRAPHICS_PIPELINE.md)
- [`docs/BUILD_INSTRUCTIONS.md`](docs/BUILD_INSTRUCTIONS.md)

## Security & Legal Guarantees

- No root, bootloader unlock, system partition modification, or SELinux bypass
- No Secure Boot, TPM 2.0, or Windows activation bypass
- Official Microsoft Windows 11 ARM64 ISO source only (`https://www.microsoft.com/software-download/windows11arm64`)
- Explicit user confirmation required before multi-GB downloads; no fabricated SHA-256 values
- No bundled untrusted binaries, proprietary firmware, or pirated drivers
