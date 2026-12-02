cmake_minimum_required(VERSION 3.21)
project(EthosU85NpuSdk LANGUAGES C)

set(ETHOSU_MULTI_VARIANT OFF)
set(ETHOSU_TARGET_NPU_CONFIG "ethos-u85-512")
set(CMSIS_PATH "${CMAKE_CURRENT_LIST_DIR}/dependencies/cmsis-6")

add_subdirectory(dependencies/core-driver)

add_library(NpuSdk::Driver ALIAS ethosu_core_driver)

add_library(npu_sdk STATIC src/npu_sdk.c)
target_compile_features(npu_sdk PRIVATE c_std_11)
target_include_directories(npu_sdk PUBLIC "${CMAKE_CURRENT_LIST_DIR}/include")
target_link_libraries(npu_sdk PUBLIC NpuSdk::Driver)

add_library(NpuSdk::Device ALIAS npu_sdk)