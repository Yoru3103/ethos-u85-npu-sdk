#include "mock_ethosu_driver.h"

struct mock_ethosu_state mock_ethosu;

void mock_ethosu_reset(void)
{
    mock_ethosu = (struct mock_ethosu_state){
        .hw_info = {
            .version = { .product_major = ETHOSU_PRODUCT_U85, .arch_major_rev = 2u },
            .cfg = { .macs_per_cc = ETHOSU_MACS_512, .cmd_stream_version = 1u, .custom_dma = 1u },
        },
        .driver_version = { .major = 2u, .minor = 3u, .patch = 4u },
    };
}

static void record_call(enum mock_ethosu_operation operation, struct ethosu_driver *driver, uint32_t counter_mask)
{
    size_t index = mock_ethosu.call_count++;
    if (index < sizeof(mock_ethosu.calls) / sizeof(mock_ethosu.calls[0])) {
        mock_ethosu.calls[index] = (struct mock_ethosu_call){ operation, driver, counter_mask };
    }
}

int ethosu_init(struct ethosu_driver *driver,
                void *register_base,
                const void *fast_memory,
                size_t fast_memory_size,
                uint32_t secure,
                uint32_t privileged)
{
    record_call(MOCK_INIT, driver, 0u);
    mock_ethosu.register_base = register_base;
    mock_ethosu.fast_memory = fast_memory;
    mock_ethosu.fast_memory_size = fast_memory_size;
    mock_ethosu.secure = secure;
    mock_ethosu.privileged = privileged;
    return mock_ethosu.init_result;
}

void ethosu_deinit(struct ethosu_driver *driver)
{
    record_call(MOCK_DEINIT, driver, 0u);
}

int ethosu_soft_reset(struct ethosu_driver *driver)
{
    record_call(MOCK_RESET, driver, 0u);
    return mock_ethosu.reset_result;
}

void ethosu_get_hw_info(struct ethosu_driver *driver, struct ethosu_hw_info *info)
{
    record_call(MOCK_GET_HW_INFO, driver, 0u);
    if (mock_ethosu.capture_info_inputs) {
        mock_ethosu.initial_macs_per_cc = info->cfg.macs_per_cc;
    }
    *info = mock_ethosu.hw_info;
}

void ethosu_get_driver_version(struct ethosu_driver_version *version)
{
    record_call(MOCK_GET_DRIVER_VERSION, NULL, 0u);
    if (mock_ethosu.capture_info_inputs) {
        mock_ethosu.initial_driver_major = version->major;
    }
    *version = mock_ethosu.driver_version;
}

void ethosu_irq_handler(struct ethosu_driver *driver)
{
    record_call(MOCK_IRQ, driver, 0u);
}

void ETHOSU_PMU_Enable(struct ethosu_driver *driver)
{
    record_call(MOCK_PMU_ENABLE, driver, 0u);
}

void ETHOSU_PMU_Disable(struct ethosu_driver *driver)
{
    record_call(MOCK_PMU_DISABLE, driver, 0u);
}

void ETHOSU_PMU_CYCCNT_Reset(struct ethosu_driver *driver)
{
    record_call(MOCK_PMU_RESET, driver, 0u);
}

void ETHOSU_PMU_CNTR_Enable(struct ethosu_driver *driver, uint32_t mask)
{
    record_call(MOCK_PMU_ENABLE_COUNTER, driver, mask);
}

void ETHOSU_PMU_CNTR_Disable(struct ethosu_driver *driver, uint32_t mask)
{
    record_call(MOCK_PMU_DISABLE_COUNTER, driver, mask);
}

uint64_t ETHOSU_PMU_Get_CCNTR(struct ethosu_driver *driver)
{
    record_call(MOCK_PMU_GET_CYCLES, driver, 0u);
    return mock_ethosu.cycles;
}
