# Legitimate ARM64 UEFI Firmware & Software TPM 2.0 Research

> Status as of **`v0.4.0-m3`** (Dec 24, 2026). WinDroid ARM never bundles unlicensed firmware, extracts OEM blobs, bypasses Secure Boot, or bypasses Windows 11 TPM 2.0 requirements.

## 1. ARM64 UEFI Firmware Options & Verified Licensing

| Component | Upstream Source | Verified SPDX License | Secure Boot | Windows 11 ARM64 Suitability | Bundled in APK? |
|---|---|---|---|---|---|
| **TianoCore EDK2 `ArmVirtQemu` (`AAVMF_CODE.ms.fd`)** | https://github.com/tianocore/edk2 | `BSD-2-Clause-Patent` (verified from `/usr/share/doc/qemu-efi-aarch64/copyright`) | Yes | High (64 MiB FV; `_FVH` header at offset `0x1000`) | **No** (user imports legitimate `.fd` file) |
| **EDK2 Secure Boot NVRAM Template (`AAVMF_VARS.ms.fd`)** | https://github.com/microsoft/secureboot_objects | `BSD-2-Clause-Patent` + public Microsoft Secure Boot CA objects | Yes | High (incl. Microsoft UEFI CA 2023 transition; cloned per VM) | **No** (user imports legitimate template) |
| **TianoCore EDK2 `ArmVirtCloudHv`** | https://github.com/tianocore/edk2 | `BSD-2-Clause-Patent` | Yes | Research target for Rust VMMs (`crosvm` / Cloud Hypervisor); Windows 11 validation pending | **No** |
| **Android AVF `pvmfw`** | https://android.googlesource.com/platform/packages/modules/Virtualization | `Apache-2.0` | Android pVM only | **No** — Microdroid/Linux workloads only; no Windows UEFI Runtime Services | System-provided |

### Key Implementation Decision
- `UefiFirmwareManager` inspects `_FVH` signatures across 4 KiB-aligned offsets (`0x0..0x10000`), verifies the UEFI PI 16-bit header checksum, optionally computes SHA-256, and clones read-only VARS templates to per-VM writable NVRAM copies (`PrepareNvramVarsCopy`).
- No 64 MiB firmware binary is embedded in the APK; users import legitimate images from official distribution packages.

## 2. Software TPM 2.0 Options & Verified Licensing

| Component | Upstream Source | Verified SPDX License | TPM 2.0 Spec | Persistent State | Usable on Stock Android APK? | Current App Status |
|---|---|---|---|---|---|---|
| **`libtpms`** | https://github.com/stefanberger/libtpms | `BSD-3-Clause` | Yes (1.2 + 2.0) | Yes | **No** (needs VMM exposing ACPI TPM2 CRB/TIS) | `NOT_IMPLEMENTED` |
| **`swtpm`** | https://github.com/stefanberger/swtpm | `BSD-3-Clause` | Yes (via `libtpms`) | Yes | **No** (daemon/socket needs host VMM integration) | `NOT_IMPLEMENTED` |
| **`ms-tpm-20-ref`** | https://github.com/microsoft/ms-tpm-20-ref (AOSP `platform/external/ms-tpm-20-ref`) | `BSD-3-Clause` | Yes | Yes | **No** (simulator only; upstream OpenSSL 3 caveats) | `NOT_IMPLEMENTED` |
| **Android KeyMint / StrongBox** | https://source.android.com/docs/security/features/keystore | `Apache-2.0` | No (Android keystore API, not TCG TPM 2.0 ACPI) | Yes | **No** (cannot satisfy Windows 11 guest TPM 2.0 without OEM/AVF vTPM bridge) | `NOT_AVAILABLE` |

### Key Implementation Decision
- WinDroid ARM defines a modular **`ITpmBackend`** contract (`native/include/windroid/tpm_interface.hpp`) plus a strict TCG **TPM 2.0 command header validator** (`ParseAndValidateCommandHeader`: validates `0x8001`/`0x8002` tag, `10..4096` byte bounds, exact size match).
- `UnavailableSwtpmBackend` honestly returns `ErrorCode::NOT_IMPLEMENTED` and **never** fakes TPM responses or bypasses Windows 11 checks.
