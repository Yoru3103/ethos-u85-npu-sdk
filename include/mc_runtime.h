#ifndef MC_RUNTIME_H
#define MC_RUNTIME_H

/* C API design for the first INT8 backend. No backend is shipped yet.
 * A firmware links one implementation. Calls are synchronous and serialized
 * in the foreground. Initialize the board and device before loading a model. */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct mc_rt_context mc_rt_context;
typedef int32_t mc_rt_status;
enum {
    MC_RT_OK = 0,
    MC_RT_INVALID_ARGUMENT = -1,
    MC_RT_INVALID_MODEL = -2,
    MC_RT_INSUFFICIENT_MEMORY = -3,
    MC_RT_BUSY = -4,
    MC_RT_BACKEND_ERROR = -5
};

typedef struct {
    const void *model;
    size_t model_bytes;
    void *arena;
    size_t arena_bytes;
} mc_rt_config;

enum { MC_RT_INT8 = 1 };
typedef struct {
    void *data;
    size_t bytes;
    uint32_t dtype;
    uint32_t rank;
    uint32_t dims[4];
    float scale;
    int32_t zero_point;
} mc_rt_tensor;

/* Caller owns the model and arena until deinit. The device owns the separate
 * fast-memory registration. Initialize *out to NULL. */
mc_rt_status mc_rt_init(const mc_rt_config *config, mc_rt_context **out);
/* Borrowed views. Write input before run, read output only after a successful
 * run. Do not free a view or retain it across another run or deinit. */
mc_rt_status mc_rt_get_input(mc_rt_context *ctx, uint32_t index, mc_rt_tensor *input);
mc_rt_status mc_rt_run(mc_rt_context *ctx);
mc_rt_status mc_rt_get_output(mc_rt_context *ctx, uint32_t index, mc_rt_tensor *output);
mc_rt_status mc_rt_deinit(mc_rt_context **ctx);

#ifdef __cplusplus
}
#endif
#endif
