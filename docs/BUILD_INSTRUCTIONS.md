# WinDroid ARM — Build Instructions

## Prerequisites

- **JDK**: OpenJDK 17 or 21
- **Gradle**: 8.8+ (or Android Studio Koala/Ladybug+)
- **Android SDK**: `platforms;android-35`, `build-tools;35.0.0`, `platform-tools`
- **Android NDK**: `ndk;27.2.12479018` (r27c)
- **CMake**: 3.22+ (tested with 3.28.3) and Ninja
- **Optional (host Vulkan & shader regeneration)**: `libvulkan-dev`, `glslang-tools`, `cppcheck`

## 1. Host-Side C++20 Native Core Build & Tests

```bash
cmake -S native -B native/build-host -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build native/build-host -j$(nproc)
ctest --test-dir native/build-host --output-on-failure
```

Optional static analysis:
```bash
cppcheck --enable=warning,performance,portability --std=c++20 -I native/include --quiet native/src
```

## 2. Regenerating SPIR-V Shaders (if GLSL files change)

Pre-compiled SPIR-V bytecode is already committed in `native/include/windroid/shaders_spv.hpp`, so `glslangValidator` is only needed if editing `native/shaders/*.{vert,frag}`:
```bash
glslangValidator -V --target-env vulkan1.1 -S vert native/shaders/fullscreen_quad.vert -o vert.spv
glslangValidator -V --target-env vulkan1.1 -S frag native/shaders/framebuffer_blit.frag -o frag.spv
```

## 3. Standalone Android `arm64-v8a` Native Library Build

```bash
cmake -S native -B native/build-arm64 -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=$ANDROID_HOME/ndk/27.2.12479018/build/cmake/android.toolchain.cmake \
  -DANDROID_ABI=arm64-v8a \
  -DANDROID_PLATFORM=android-29 \
  -DCMAKE_BUILD_TYPE=Release
cmake --build native/build-arm64 -j$(nproc)
```

Verify 16 KB ELF page alignment (Android 15+):
```bash
llvm-readelf -l native/build-arm64/libwindroid_jni.so | grep -A1 LOAD
```

## 4. Android APK Build (Debug & Release)

Create `local.properties` at repo root (excluded from Git):
```properties
sdk.dir=/opt/android-sdk
cmake.dir=/usr
```

Then run:
```bash
gradle --no-daemon testDebugUnitTest assembleDebug assembleRelease
```

Outputs:
- `app/build/outputs/apk/debug/app-debug.apk`
- `app/build/outputs/apk/release/app-release.apk` (R8-minified, resource-shrunk, signed with local debug keystore for QA; configure your own release keystore for distribution)

## 5. Installing on a Physical ARM64 Android Device

```bash
adb install -r app/build/outputs/apk/release/app-release.apk
```
