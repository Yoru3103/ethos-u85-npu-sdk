set(tflm_root "${CMAKE_CURRENT_SOURCE_DIR}/dependencies/tflite-micro")
set(tflm_sources
    tensorflow/lite/micro/micro_interpreter.cc
    tensorflow/lite/micro/micro_interpreter_graph.cc
    tensorflow/lite/micro/micro_interpreter_context.cc
    tensorflow/lite/micro/micro_context.cc
    tensorflow/lite/micro/micro_op_resolver.cc
    tensorflow/lite/micro/micro_allocator.cc
    tensorflow/lite/micro/micro_allocation_info.cc
    tensorflow/lite/micro/memory_helpers.cc
    tensorflow/lite/micro/flatbuffer_utils.cc
    tensorflow/lite/micro/micro_log.cc
    tensorflow/lite/micro/micro_resource_variable.cc
    tensorflow/lite/micro/micro_utils.cc
    tensorflow/lite/micro/arena_allocator/non_persistent_arena_buffer_allocator.cc
    tensorflow/lite/micro/arena_allocator/persistent_arena_buffer_allocator.cc
    tensorflow/lite/micro/arena_allocator/single_arena_buffer_allocator.cc
    tensorflow/lite/micro/memory_planner/greedy_memory_planner.cc
    tensorflow/lite/micro/memory_planner/linear_memory_planner.cc
    tensorflow/lite/micro/memory_planner/non_persistent_buffer_planner_shim.cc
    tensorflow/lite/micro/tflite_bridge/flatbuffer_conversions_bridge.cc
    tensorflow/lite/micro/tflite_bridge/micro_error_reporter.cc
    tensorflow/lite/core/c/common.cc
    tensorflow/lite/core/api/flatbuffer_conversions.cc
    tensorflow/lite/core/api/tensor_utils.cc
    tensorflow/compiler/mlir/lite/core/api/error_reporter.cc
    tensorflow/compiler/mlir/lite/schema/schema_utils.cc
    tensorflow/lite/kernels/internal/quantization_util.cc
    tensorflow/lite/kernels/internal/tensor_ctypes.cc
    tensorflow/lite/kernels/internal/runtime_shape.cc
    tensorflow/lite/kernels/kernel_util.cc
    tensorflow/lite/kernels/internal/portable_tensor_utils.cc
    tensorflow/lite/micro/kernels/kernel_util.cc
    tensorflow/lite/micro/kernels/ethos_u/ethosu.cc
    tensorflow/lite/micro/cortex_m_generic/debug_log.cc
    # Generic TFLM timing is disabled. The application owns the CPU cycle counter.
    tensorflow/lite/micro/micro_time.cc)
list(TRANSFORM tflm_sources PREPEND "${tflm_root}/")

add_library(mc_tflm STATIC ${tflm_sources})
add_library(NpuSdk::Tflm ALIAS mc_tflm)
set_target_properties(mc_tflm PROPERTIES PREFIX "" SUFFIX ".lib")
target_link_libraries(mc_tflm PUBLIC NpuSdk::Driver)
target_compile_definitions(mc_tflm PUBLIC TF_LITE_STATIC_MEMORY FLATBUFFERS_LOCALE_INDEPENDENT=0)
target_include_directories(mc_tflm PUBLIC
    "${tflm_root}"
    "${CMAKE_CURRENT_SOURCE_DIR}/dependencies/flatbuffers/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/dependencies/gemmlowp"
    "${CMAKE_CURRENT_SOURCE_DIR}/dependencies/ruy")
install(TARGETS mc_tflm ARCHIVE DESTINATION lib)
foreach(dep tflite-micro flatbuffers gemmlowp ruy)
    install(FILES "dependencies/${dep}/LICENSE" DESTINATION licenses RENAME "${dep}.txt")
endforeach()

# MC Runtime TFLM backend
add_library(mc_runtime_tflm STATIC
    src/runtime/tflm/mc_runtime_tflm.cpp
)
add_library(NpuSdk::RuntimeTflm ALIAS mc_runtime_tflm)

set_target_properties(mc_runtime_tflm PROPERTIES
    PREFIX ""
    SUFFIX ".lib"
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED YES
    CXX_EXTENSIONS NO
)

target_include_directories(mc_runtime_tflm
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(mc_runtime_tflm
    PRIVATE
        NpuSdk::Tflm
)

install(TARGETS mc_runtime_tflm
    ARCHIVE DESTINATION lib
)

install(FILES include/mc_runtime.h
    DESTINATION include
)
