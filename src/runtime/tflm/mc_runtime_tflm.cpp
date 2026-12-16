#include "mc_runtime.h"

#include <optional>

#include "flatbuffers/verifier.h"
#include "tensorflow/lite/micro/micro_allocator.h"
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"
#include "tensorflow/lite/schema/schema_generated.h"

struct mc_rt_context {
    tflite::MicroMutableOpResolver<1> resolver;
    std::optional<tflite::MicroInterpreter> interpreter;
};

static mc_rt_context ctx;

extern "C" mc_rt_status mc_rt_init(
    const mc_rt_config* cfg,
    mc_rt_context** out)
{
    // Validate arguments.
    if (!cfg || !out || *out || !cfg->model || !cfg->arena) {
        return MC_RT_INVALID_ARGUMENT;
    }

    if (ctx.interpreter.has_value()) {
        return MC_RT_BUSY;
    }

    // Validate memory alignment and ranges.
    const auto m = reinterpret_cast<uintptr_t>(cfg->model);
    const auto a = reinterpret_cast<uintptr_t>(cfg->arena);

    if ((m & 15U) || (a & 31U) ||
        (cfg->arena_bytes & 31U) ||
        cfg->model_bytes > UINTPTR_MAX - m ||
        cfg->arena_bytes > UINTPTR_MAX - a ||
        (m < a + cfg->arena_bytes &&
         a < m + cfg->model_bytes)) {
        return MC_RT_INVALID_ARGUMENT;
    }

    // Verify the FlatBuffer before accessing its tables.
    if (cfg->model_bytes < 8 ||
        cfg->model_bytes >= FLATBUFFERS_MAX_BUFFER_SIZE) {
        return MC_RT_INVALID_MODEL;
    }

    const auto* bytes =
        static_cast<const uint8_t*>(cfg->model);

    flatbuffers::Verifier verifier(bytes, cfg->model_bytes);

    if (!tflite::VerifyModelBuffer(verifier)) {
        return MC_RT_INVALID_MODEL;
    }

    // Load the model.
    const auto* model = tflite::GetModel(bytes);

    if (model->version() != TFLITE_SCHEMA_VERSION ||
        !model->subgraphs() ||
        model->subgraphs()->size() != 1) {
        return MC_RT_INVALID_MODEL;
    }

    // Register the Ethos-U kernel once.
    auto& resolver = ctx.resolver;

    if (!resolver.FindOp("ethos-u") &&
        resolver.AddEthosU() != kTfLiteOk) {
        return MC_RT_BACKEND_ERROR;
    }

    // Create the allocator in the application-owned arena.
    if (cfg->arena_bytes <
        tflite::MicroAllocator::GetDefaultTailUsage(false)) {
        return MC_RT_INSUFFICIENT_MEMORY;
    }

    auto* allocator = tflite::MicroAllocator::Create(
        static_cast<uint8_t*>(cfg->arena),
        cfg->arena_bytes);

    if (!allocator) {
        return MC_RT_INSUFFICIENT_MEMORY;
    }

    // Construct the interpreter in static storage.
    auto& interp = ctx.interpreter.emplace(
        model, resolver, allocator);

    if (interp.initialization_status() != kTfLiteOk ||
        interp.AllocateTensors() != kTfLiteOk) {
        ctx.interpreter.reset();
        return MC_RT_BACKEND_ERROR;
    }

    // Publish the handle only after successful initialization.
    *out = &ctx;

    return MC_RT_OK;
}
