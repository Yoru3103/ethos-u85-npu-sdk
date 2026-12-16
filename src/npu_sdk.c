#include "npu_sdk.h"

#include "pmu_ethosu.h"

enum npu_sdk_status npu_sdk_init(struct ethosu_driver *driver,
                                const struct npu_sdk_config *config)
{
    if (driver == NULL || config == NULL || config->register_base == 0u) {
        return NPU_SDK_INVALID_ARGUMENT;
    }

    if ((config->fast_memory == NULL) != (config->fast_memory_size == 0u)) {
        return NPU_SDK_INVALID_ARGUMENT;
    }

    if (config->fast_memory != NULL &&
        ((uintptr_t)config->fast_memory & (NPU_SDK_ALIGNMENT_BYTES - 1u)) != 0u) {
        return NPU_SDK_ALIGNMENT_ERROR;
    }

    if (ethosu_init(driver,
                    (void *)config->register_base,
                    config->fast_memory,
                    config->fast_memory_size,
                    config->secure ? 1u : 0u,
                    config->privileged ? 1u : 0u) != 0) {
        return NPU_SDK_DRIVER_INIT_FAILED;
    }

    struct ethosu_hw_info hw_info;
    ethosu_get_hw_info(driver, &hw_info);

    if (hw_info.cfg.macs_per_cc != ETHOSU_MACS_512) {
        ethosu_deinit(driver);
        return NPU_SDK_MAC_MISMATCH;
    }

    return NPU_SDK_OK;
}

void npu_sdk_deinit(struct ethosu_driver *driver)
{
    if (driver != NULL) {
        ethosu_deinit(driver);
    }
}

enum npu_sdk_status npu_sdk_reset(struct ethosu_driver *driver)
{
    if (driver == NULL) {
        return NPU_SDK_INVALID_ARGUMENT;
    }

    return ethosu_soft_reset(driver) == 0 ? NPU_SDK_OK : NPU_SDK_RESET_FAILED;
}

enum npu_sdk_status npu_sdk_get_info(struct ethosu_driver *driver, struct npu_sdk_hw_info *info)
{
    if (driver == NULL || info == NULL) {
        return NPU_SDK_INVALID_ARGUMENT;
    }

    *info = (struct npu_sdk_hw_info){0};
    ethosu_get_hw_info(driver, &info->hw);
    ethosu_get_driver_version(&info->driver_version);
    uint32_t log2_macs = info->hw.cfg.macs_per_cc;
    info->macs_per_cycle = log2_macs < 32u ? (UINT32_C(1) << log2_macs) : 0u;
    return NPU_SDK_OK;
}

void npu_sdk_irq_handler(struct ethosu_driver *driver)
{
    if (driver != NULL) {
        ethosu_irq_handler(driver);
    }
}

const char *npu_sdk_status_to_str(enum npu_sdk_status status)
{
    switch (status) {
    case NPU_SDK_OK:
        return "OK";
    case NPU_SDK_INVALID_ARGUMENT:
        return "INVALID_ARGUMENT";
    case NPU_SDK_DRIVER_INIT_FAILED:
        return "DRIVER_INIT_FAILED";
    case NPU_SDK_MAC_MISMATCH:
        return "MAC_MISMATCH";
    case NPU_SDK_MODEL_INVALID:
        return "MODEL_INVALID";
    case NPU_SDK_NO_MEMORY:
        return "NO_MEMORY";
    case NPU_SDK_FAST_MEM_REQUIRED:
        return "FAST_MEM_REQUIRED";
    case NPU_SDK_ALIGNMENT_ERROR:
        return "ALIGNMENT_ERROR";
    case NPU_SDK_BUSY:
        return "BUSY";
    case NPU_SDK_INVOKE_FAILED:
        return "INVOKE_FAILED";
    case NPU_SDK_RESET_FAILED:
        return "RESET_FAILED";
    default:
        return "UNKNOWN";
    }
}

enum npu_sdk_status npu_sdk_pmu_start(struct ethosu_driver *driver)
{
    if (driver == NULL) {
        return NPU_SDK_INVALID_ARGUMENT;
    }

    ETHOSU_PMU_Enable(driver);
    ETHOSU_PMU_CYCCNT_Reset(driver);
    ETHOSU_PMU_CNTR_Enable(driver, ETHOSU_PMU_CCNT_Msk);
    return NPU_SDK_OK;
}

enum npu_sdk_status npu_sdk_pmu_get_cycles(struct ethosu_driver *driver, uint64_t *cycles)
{
    if (driver == NULL || cycles == NULL) {
        return NPU_SDK_INVALID_ARGUMENT;
    }

    *cycles = ETHOSU_PMU_Get_CCNTR(driver);
    return NPU_SDK_OK;
}

enum npu_sdk_status npu_sdk_pmu_stop(struct ethosu_driver *driver, uint64_t *cycles_out)
{
    if (driver == NULL) {
        return NPU_SDK_INVALID_ARGUMENT;
    }

    ETHOSU_PMU_CNTR_Disable(driver, ETHOSU_PMU_CCNT_Msk);
    if (cycles_out != NULL) {
        *cycles_out = ETHOSU_PMU_Get_CCNTR(driver);
    }
    ETHOSU_PMU_Disable(driver);
    return NPU_SDK_OK;
}
