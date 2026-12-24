cmake_minimum_required(VERSION 3.22)
project(windroid_native LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(WINDROID_BUILD_TESTS "Build host-side unit tests" ON)

set(CORE_SOURCES
    src/types.cpp
    src/logger.cpp
    src/hardware_detector.cpp
    src/compatibility_db.cpp
    src/vulkan_detector.cpp
    src/vulkan_renderer.cpp
    src/resource_manager.cpp
    src/session_manager.cpp
    src/recovery_manager.cpp
    src/performance_engine.cpp
    src/vm_backends.cpp
    src/display_input.cpp
    src/iso_verifier.cpp
    src/iso_boot_analyzer.cpp
    src/virtual_disk.cpp
    src/uefi_manager.cpp
    src/tpm_interface.cpp
    src/boot_preflight.cpp
    src/jni_bridge.cpp
)

if(ANDROID)
    add_library(windroid_jni SHARED ${CORE_SOURCES})
    target_include_directories(windroid_jni PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
    target_compile_options(windroid_jni PRIVATE
        -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion
        -O2
    )
    target_link_libraries(windroid_jni PRIVATE log android dl)
    # Enforce 16KB ELF page alignment for Android 15+ compatibility.
    target_link_options(windroid_jni PRIVATE "-Wl,-z,max-page-size=16384")
else()
    add_library(windroid_core STATIC ${CORE_SOURCES})
    target_include_directories(windroid_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
    target_compile_options(windroid_core PRIVATE
        -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion
        -O2
    )
    target_link_libraries(windroid_core PUBLIC dl pthread)
endif()

if(WINDROID_BUILD_TESTS AND NOT ANDROID)
    enable_testing()
    foreach(TEST_NAME
        test_core
        test_scanner_compat
        test_vm_backends
        test_iso_verifier
        test_iso_boot_analyzer
        test_display_input
        test_vulkan_m0
        test_virtual_disk
        test_uefi_tpm_preflight
    )
        add_executable(${TEST_NAME} tests/${TEST_NAME}.cpp)
        target_link_libraries(${TEST_NAME} PRIVATE windroid_core)
        target_compile_options(${TEST_NAME} PRIVATE -Wall -Wextra -O2)
        add_test(NAME ${TEST_NAME} COMMAND ${TEST_NAME})
    endforeach()
endif()
