cmake_minimum_required(VERSION 3.21)
project(EthosU85NpuSdk LANGUAGES C)

set(ETHOSU_MULTI_VARIANT OFF CACHE BOOL "Lock Ethos-U driver to single variant" FORCE)
set(ETHOSU_TARGET_NPU_CONFIG "ethos-u85-512" CACHE STRING "Target Ethos-U NPU configuration" FORCE)

# Prefer externally supplied CMSIS_PATH (e.g. from the Cortex-M85 CPU SDK);
# fall back to the bundled cmsis-6 submodule for standalone builds.
if(NOT DEFINED CMSIS_PATH OR "${CMSIS_PATH}" STREQUAL "")
    set(CMSIS_PATH "${CMAKE_CURRENT_LIST_DIR}/dependencies/cmsis-6"
        CACHE PATH "Path to CMSIS headers (override with CPU SDK CMSIS path when integrating)")
endif()

if(NOT EXISTS "${CMSIS_PATH}/CMSIS/Core/Include/cmsis_compiler.h")
    message(FATAL_ERROR
        "CMSIS Core headers not found at '${CMSIS_PATH}/CMSIS/Core/Include'. "
        "Pass -DCMSIS_PATH=<cpu-sdk-cmsis-path> or run: git submodule update --init dependencies/cmsis-6")
endif()

add_subdirectory(dependencies/core-driver)

add_library(NpuSdk::Driver ALIAS ethosu_core_driver)

add_library(npu_sdk STATIC src/npu_sdk.c)
target_compile_features(npu_sdk PRIVATE c_std_11)
target_include_directories(npu_sdk PUBLIC "${CMAKE_CURRENT_LIST_DIR}/include")
target_link_libraries(npu_sdk PUBLIC NpuSdk::Driver)

add_library(NpuSdk::Device ALIAS npu_sdk)