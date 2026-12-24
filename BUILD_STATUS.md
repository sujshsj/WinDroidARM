# WinDroid ARM — Build Status

- **Build Environment**: Linux `x86_64` (Ubuntu 24.04), OpenJDK 21.0.13, Gradle 8.8, Android SDK (`compileSdk 35`, `build-tools 35.0.0`), Android NDK r27c (`27.2.12479018`), CMake 3.28.3, Ninja 1.11.1, `glslang-tools` 15.1.0, `libvulkan-dev` 1.3.275.0, `cppcheck`.
- **Host Native Build (`native/build-host`)**: **PASS** (`-Wall -Wextra -Wpedantic -Wshadow -Wconversion -O2`, 0 errors, 0 warnings).
- **Standalone NDK `arm64-v8a` Build (`native/build-arm64`)**: **PASS** (`libwindroid_jni.so` ELF64 AArch64, `0x4000` 16 KB `LOAD` alignment).
- **Gradle Build (`testDebugUnitTest assembleDebug assembleRelease`)**: **PASS** (98/98 actionable tasks, `lintVitalRelease` passed, 2m 42s, **0 compiler warnings**).
- Both earlier deprecation warnings (`Icons.Filled.FactCheck` and `android.defaults.buildfeatures.buildconfig=true`) have been resolved.

## Artifacts Generated

| Artifact | Path | Size | SHA-256 |
|---|---|---|---|
| Release APK (R8, stripped, v2-signed w/ debug keystore for QA) | `app/build/outputs/apk/release/app-release.apk` | 3.6 MB | `f410a928b2448fd1c06a3242cdae5922148071222080de571e5d6dc15c0f438f` |
| Debug APK | `app/build/outputs/apk/debug/app-debug.apk` | 54 MB | `c2095159e8582bfa04b245e6a952eed5978b77a71921f0a58645ce0e1b54af5d` |

## APK Verification Checks

- `apksigner verify --verbose`: **Verifies** (APK Signature Scheme v2: `true`, 1 signer).
- `zipalign -c -P 16 4`: **ZIPALIGN_16KB_OK** (16 KB page alignment verified).
- `aapt2 dump badging` / `xmltree`: `package='org.windroid.arm'`, `versionName='0.1.0-m0'`, `minSdkVersion='29'`, `targetSdkVersion='35'`, `FOREGROUND_SERVICE_DATA_SYNC` declared, `IsoDownloadService` (`exported=false`, `foregroundServiceType=dataSync`).
- `llvm-nm -D --defined-only`: All 18 `Java_org_windroid_arm_nativecore_NativeBridge_*` JNI entrypoints verified exported inside the release APK.
- Packaged native libs (`lib/arm64-v8a/`): `libwindroid_jni.so` (301 KB), `libc++_shared.so` (1.29 MB), `libandroidx.graphics.path.so` (10 KB).
