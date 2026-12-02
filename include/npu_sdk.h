#ifndef NPU_SDK_H
#define NPU_SDK_H

#include <stdbool.h>
#include <stdint.h>

#include "ethosu_driver.h"

#ifdef __cplusplus
extern "C" {
#endif

struct npu_sdk_config {
    uintptr_t register_basic;
    bool secure;
    bool privileged;
};

enum npu_sdk_status {
    NPU_SDK_OK = 0,
    NPU_SDK_INVALID_ARGUMENT = -1,
    NPU_SDK_DRIVER_INIT_FAILED = -2,
    NPU_SDK_MAC_MISMATCH = -3,
};

/* The caller owns the driver handle and prepares the hardware before init. */
enum npu_sdk_status npu_sdk_init(struct ethosu_driver *driver,
                                 const struct npu_sdk_config *config);

#ifdef __cplusplus
}
#endif

#endif
