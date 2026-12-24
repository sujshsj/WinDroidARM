# WinDroid ARM — Build Status

- **Build Environment**: Linux `x86_64` (Ubuntu 24.04), OpenJDK 21.0.13, Gradle 8.8, Android SDK (`compileSdk 35`, `build-tools 35.0.0`), Android NDK r27c (`27.2.12479018`), CMake 3.28.3, Ninja 1.11.1, `glslang-tools` 15.1.0, `libvulkan-dev` 1.3.275.0, `cppcheck`.
- **Host Native Build (`native/build-host`)**: **PASS** (`-Wall -Wextra -Wpedantic -Wshadow -Wconversion -O2`, 0 errors, 0 warnings).
- **Standalone NDK `arm64-v8a` Build (`native/build-arm64`)**: **PASS** (`libwindroid_jni.so` ELF64 AArch64, `0x4000` 16 KB `LOAD` alignment).
- **Gradle Build (`testDebugUnitTest assembleDebug assembleRelease`)**: **PASS** (98/98 actionable tasks, `lintVitalRelease` passed, 3m 28s, **0 compiler warnings**).
- Both earlier deprecation warnings (`Icons.Filled.FactCheck` and `android.defaults.buildfeatures.buildconfig=true`) remain resolved.

## Artifacts Generated

| Artifact | Path | Size | SHA-256 |
|---|---|---|---|
| Release APK `v0.1.1-m0` (R8, stripped, v2-signed w/ debug keystore for QA) | `app/build/outputs/apk/release/app-release.apk` | 3.7 MB | `9ac9e51e3e32bc403d81fdebdd1dddcde9f125e42752c3944d00fcf0783c2140` |
| Debug APK `v0.1.1-m0` | `app/build/outputs/apk/debug/app-debug.apk` | 54 MB | (local build output) |

## APK Verification Checks

- `apksigner verify`: **APKSIGNER_OK** (APK Signature Scheme v2).
- `zipalign -c -P 16 4`: **ZIPALIGN_16KB_OK** (16 KB page alignment verified).
- `aapt2 dump badging` / `xmltree`: `package='org.windroid.arm'`, `versionCode='2'`, `versionName='0.1.1-m0'`, `minSdkVersion='29'`, `targetSdkVersion='35'`, `FOREGROUND_SERVICE_DATA_SYNC` declared, `IsoDownloadService` (`exported=false`, `dataSync`), `FileProvider` (`org.windroid.arm.fileprovider`, `exported=false`, `grantUriPermissions=true`).
- Packaged native libs (`lib/arm64-v8a/`): `libwindroid_jni.so`, `libc++_shared.so`, `libandroidx.graphics.path.so`.
