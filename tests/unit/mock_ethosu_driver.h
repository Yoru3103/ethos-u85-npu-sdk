#ifndef MOCK_ETHOSU_DRIVER_H
#define MOCK_ETHOSU_DRIVER_H

#include "ethosu_driver.h"
#include "pmu_ethosu.h"

enum mock_ethosu_operation {
    MOCK_INIT,
    MOCK_DEINIT,
    MOCK_RESET,
    MOCK_GET_HW_INFO,
    MOCK_GET_DRIVER_VERSION,
    MOCK_IRQ,
    MOCK_PMU_ENABLE,
    MOCK_PMU_DISABLE,
    MOCK_PMU_RESET,
    MOCK_PMU_ENABLE_COUNTER,
    MOCK_PMU_DISABLE_COUNTER,
    MOCK_PMU_GET_CYCLES,
};

struct mock_ethosu_call {
    enum mock_ethosu_operation operation;
    struct ethosu_driver *driver;
    uint32_t counter_mask;
};

struct mock_ethosu_state {
    int init_result;
    int reset_result;
    struct ethosu_hw_info hw_info;
    struct ethosu_driver_version driver_version;
    uint64_t cycles;
    bool capture_info_inputs;
    uint32_t initial_macs_per_cc;
    uint8_t initial_driver_major;

    const void *register_base;
    const void *fast_memory;
    size_t fast_memory_size;
    uint32_t secure;
    uint32_t privileged;
    struct mock_ethosu_call calls[16];
    size_t call_count;
};

extern struct mock_ethosu_state mock_ethosu;

void mock_ethosu_reset(void);

#endif
