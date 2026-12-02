cmake_minimum_required(VERSION 3.21)
project(EthosU85NpuSdk LANGUAGES C)

set(ETHOSU_MULTI_VARIANT OFF)
set(ETHOSU_TARGET_NPU_CONFIG "ethos-u85-512")
set(CMSIS_PATH "${CMAKE_CURRENT_LIST_DIR}/dependencies/cmsis-6")

add_subdirectory(dependencies/core-driver)

add_library(NpuSdk::Driver ALIAS ethosu_core_driver)