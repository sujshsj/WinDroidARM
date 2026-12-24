# WinDroid ARM — Build Status

- **Build Environment**: Linux `x86_64` (Ubuntu 24.04), OpenJDK 21.0.13, Gradle 8.8, Android SDK (`compileSdk 35`, `build-tools 35.0.0`), Android NDK r27c (`27.2.12479018`), CMake 3.28.3, Ninja 1.11.1, `glslang-tools` 15.1.0, `libvulkan-dev` 1.3.275.0, `cppcheck`.
- **Host Native Build (`native/build-host`)**: **PASS** (`-Wall -Wextra -Wpedantic -Wshadow -Wconversion -O2`, 0 errors, 0 warnings).
- **Standalone NDK `arm64-v8a` Build (`native/build-arm64`)**: **PASS** (`libwindroid_jni.so` ELF64 AArch64, `0x4000` 16 KB `LOAD` alignment).
- **Gradle Build (`testDebugUnitTest assembleDebug assembleRelease`)**: **PASS** (`98 actionable tasks: 47 executed, 51 up-to-date`, `lintVitalRelease` passed, 3m 29s, **0 compiler warnings**).
- Earlier deprecation warnings remain resolved; Android 16 `OnBackInvokedCallback` warning resolved via `android:enableOnBackInvokedCallback="true"`.

## Artifacts Generated

| Artifact | Path | Size | SHA-256 |
|---|---|---|---|
| Release APK `v0.4.0-m3` (R8, stripped, v2-signed w/ debug keystore for QA) | `app/build/outputs/apk/release/app-release.apk` | 3.8 MB | `80d3c9d243c87d8b904b7d6ec4b2c61cd550a52617b214198c8552b95b72744e` |
| Debug APK `v0.4.0-m3` | `app/build/outputs/apk/debug/app-debug.apk` | 54 MB | (local build output) |

## APK Verification Checks

- `apksigner verify`: **APKSIGNER_OK** (APK Signature Scheme v2).
- `zipalign -c -P 16 4`: **ZIPALIGN_16KB_OK** (16 KB page alignment verified).
- `aapt2 dump badging`: `package='org.windroid.arm'`, `versionCode='5'`, `versionName='0.4.0-m3'`, `minSdkVersion='29'`, `targetSdkVersion='35'`.
- `llvm-nm -D --defined-only`: **29/29** `Java_org_windroid_arm_*` JNI entrypoints exported inside `libwindroid_jni.so` (including `nativeValidateVirtualDisk`, `nativeGetUefiFirmwareCatalogJson`, `nativeGetSoftwareTpmCatalogJson`, `nativeGetVmmCapabilitiesJson`).
- Packaged native libs (`lib/arm64-v8a/`): `libwindroid_jni.so`, `libc++_shared.so`, `libandroidx.graphics.path.so`.
