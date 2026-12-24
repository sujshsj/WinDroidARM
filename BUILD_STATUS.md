# WinDroid ARM — Build Status

- **Build Environment**: Linux `x86_64` (Ubuntu 24.04), OpenJDK 21.0.13, Gradle 8.8, Android SDK (`compileSdk 35`, `build-tools 35.0.0`), Android NDK r27c (`27.2.12479018`), CMake 3.28.3, Ninja 1.11.1, `glslang-tools` 15.1.0, `libvulkan-dev` 1.3.275.0, `cppcheck`.
- **Host Native Build (`native/build-host`)**: **PASS** (`-Wall -Wextra -Wpedantic -Wshadow -Wconversion -O2`, 0 errors, 0 warnings).
- **Standalone NDK `arm64-v8a` Build (`native/build-arm64`)**: **PASS** (`libwindroid_jni.so` ELF64 AArch64, `0x4000` 16 KB `LOAD` alignment).
- **Gradle Build (`testDebugUnitTest assembleDebug assembleRelease`)**: **PASS** (98/98 actionable tasks, `lintVitalRelease` passed, 6m 52s).
- **Minor Non-Blocking Warnings Noted**:
  - `Icons.Filled.FactCheck` deprecation warning in `DashboardScreen.kt` (cosmetic; consider `Icons.AutoMirrored.Filled.FactCheck` in next cleanup).
  - `android.defaults.buildfeatures.buildconfig=true` deprecation notice in `gradle.properties` (already explicitly set in `app/build.gradle.kts`).

## Artifacts Generated

| Artifact | Path | Size | SHA-256 |
|---|---|---|---|
| Release APK (R8, stripped, v2-signed w/ debug keystore for QA) | `app/build/outputs/apk/release/app-release.apk` | 3.6 MB | `65f127ac8c5fbf18e8bf3ad0eb3d8530b3bd9d3477c2d8318f341a23d8e7ff32` |
| Debug APK | `app/build/outputs/apk/debug/app-debug.apk` | 54 MB | `e96ea603c216189289697c8f61a19cefc5803b01d41e1e3e9209beb0349e2daf` |

## APK Verification Checks

- `apksigner verify --verbose`: **Verifies** (APK Signature Scheme v2: `true`, 1 signer).
- `zipalign -c -P 16 -v 4`: **Verification succesful** (16 KB page alignment verified).
- `aapt2 dump badging`: `package='org.windroid.arm'`, `versionName='0.1.0-m0'`, `minSdkVersion='29'`, `targetSdkVersion='35'`.
- `llvm-nm -D --defined-only`: All 18 `Java_org_windroid_arm_nativecore_NativeBridge_*` JNI entrypoints verified exported inside the release APK.
- Packaged native libs (`lib/arm64-v8a/`): `libwindroid_jni.so` (301 KB), `libc++_shared.so` (1.29 MB), `libandroidx.graphics.path.so` (10 KB).
