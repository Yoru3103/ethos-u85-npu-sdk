#include "npu_sdk.h"

#include <stddef.h>

// MAC数512
enum { NPU_SDK_EXPECTED_LOG2_MACS = 9 };

enum npu_sdk_status npu_sdk_init(struct ethosu_driver *driver,
                                 const struct npu_sdk_config *config)
{
    if (driver == NULL || config == NULL || config->register_basic == 0u) {
        return NPU_SDK_INVALID_ARGUMENT;
    }

    if (ethosu_init(driver, (void*)config->register_basic, NULL, 0u, config->secure, config->privileged) != 0) {
        return NPU_SDK_DRIVER_INIT_FAILED;
    }

    struct ethosu_hw_info info;
    ethosu_get_hw_info(driver, &info);

    if (info.cfg.macs_per_cc != NPU_SDK_EXPECTED_LOG2_MACS) {
        ethosu_deinit(driver);
        return NPU_SDK_MAC_MISMATCH;
    }

    return NPU_SDK_OK;
}
