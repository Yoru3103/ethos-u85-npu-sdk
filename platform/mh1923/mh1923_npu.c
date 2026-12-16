/* Reference port for MH1923-dev / NPU_TFLMTest. Compile in the Keil application. */
#include "mh1923_npu.h"
#include "mh1923.h"
#include "npu_hw.h"

static struct ethosu_driver driver;
static bool initialized;

enum npu_sdk_status mh1923_npu_init(void *fast_memory, size_t fast_bytes)
{
    if (initialized) {
        return NPU_SDK_BUSY;
    }
    const struct npu_sdk_config config = {
        .register_base = TEST_NPU_BASE,
        .secure = false,
        .privileged = false,
        .fast_memory = fast_memory,
        .fast_memory_size = fast_bytes,
    };

    NVIC_DisableIRQ(NPU_IRQn);
    NpuHw_Reset();
    enum npu_sdk_status status = npu_sdk_init(&driver, &config);
    if (status != NPU_SDK_OK) {
        return status;
    }

    /* The TFLM kernel reserves/releases the registered driver around each job. */
    initialized = true;
    NVIC_ClearPendingIRQ(NPU_IRQn);
    __DSB();
    NVIC_EnableIRQ(NPU_IRQn);
    return NPU_SDK_OK;
}

void NPU_IRQHandler(void)
{
    /* A stale NVIC request must not signal completion of a new job. */
    if (B42_NPU->STATUS.irq_raised) {
        npu_sdk_irq_handler(&driver);
    }
    __DSB();
}

void mh1923_npu_deinit(void)
{
    if (initialized) {
        NVIC_DisableIRQ(NPU_IRQn);
        npu_sdk_deinit(&driver);
        initialized = false;
    }
}
