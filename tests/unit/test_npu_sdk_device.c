#include "mock_ethosu_driver.h"
#include "npu_sdk.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition)                                                          \
    do {                                                                          \
        if (!(condition)) {                                                       \
            fprintf(stderr, "%s:%d: %s failed\n", __FILE__, __LINE__, #condition); \
            exit(EXIT_FAILURE);                                                   \
        }                                                                         \
    } while (0)

static uint32_t fake_register;

static struct npu_sdk_config valid_config(void)
{
    return (struct npu_sdk_config){ .register_base = (uintptr_t)&fake_register };
}

static void expect_call(size_t index,
                        enum mock_ethosu_operation operation,
                        const struct ethosu_driver *driver,
                        uint32_t counter_mask)
{
    CHECK(index < mock_ethosu.call_count);
    CHECK(mock_ethosu.calls[index].operation == operation);
    CHECK(mock_ethosu.calls[index].driver == driver);
    CHECK(mock_ethosu.calls[index].counter_mask == counter_mask);
}

static void test_init_invalid_arguments(void)
{
    struct ethosu_driver driver = {0};
    struct npu_sdk_config config = valid_config();
    _Alignas(32) unsigned char fast_memory[32];

    mock_ethosu_reset();
    CHECK(npu_sdk_init(NULL, &config) == NPU_SDK_INVALID_ARGUMENT);
    CHECK(npu_sdk_init(&driver, NULL) == NPU_SDK_INVALID_ARGUMENT);
    config.register_base = 0u;
    CHECK(npu_sdk_init(&driver, &config) == NPU_SDK_INVALID_ARGUMENT);

    config = valid_config();
    config.fast_memory = fast_memory;
    CHECK(npu_sdk_init(&driver, &config) == NPU_SDK_INVALID_ARGUMENT);
    config.fast_memory = NULL;
    config.fast_memory_size = sizeof(fast_memory);
    CHECK(npu_sdk_init(&driver, &config) == NPU_SDK_INVALID_ARGUMENT);
    CHECK(mock_ethosu.call_count == 0u);
}

static void test_init_unaligned_fast_memory(void)
{
    struct ethosu_driver driver = {0};
    struct npu_sdk_config config = valid_config();
    _Alignas(32) unsigned char fast_memory[64];

    mock_ethosu_reset();
    config.fast_memory = &fast_memory[16];
    config.fast_memory_size = 32u;
    CHECK(npu_sdk_init(&driver, &config) == NPU_SDK_ALIGNMENT_ERROR);
    CHECK(mock_ethosu.call_count == 0u);
}

static void test_init_driver_failure(void)
{
    struct ethosu_driver driver = {0};
    const struct npu_sdk_config config = valid_config();

    mock_ethosu_reset();
    mock_ethosu.init_result = -1;
    CHECK(npu_sdk_init(&driver, &config) == NPU_SDK_DRIVER_INIT_FAILED);
    CHECK(mock_ethosu.call_count == 1u);
    expect_call(0u, MOCK_INIT, &driver, 0u);
}

static void test_init_mac_mismatch(void)
{
    struct ethosu_driver driver = {0};
    const struct npu_sdk_config config = valid_config();

    mock_ethosu_reset();
    mock_ethosu.hw_info.cfg.macs_per_cc = 8u;
    CHECK(npu_sdk_init(&driver, &config) == NPU_SDK_MAC_MISMATCH);
    CHECK(mock_ethosu.call_count == 3u);
    expect_call(0u, MOCK_INIT, &driver, 0u);
    expect_call(1u, MOCK_GET_HW_INFO, &driver, 0u);
    expect_call(2u, MOCK_DEINIT, &driver, 0u);
}

static void test_init_without_fast_memory(void)
{
    struct ethosu_driver driver = {0};
    struct npu_sdk_config config = valid_config();
    config.privileged = true;

    mock_ethosu_reset();
    CHECK(npu_sdk_init(&driver, &config) == NPU_SDK_OK);
    CHECK(mock_ethosu.call_count == 2u);
    expect_call(0u, MOCK_INIT, &driver, 0u);
    expect_call(1u, MOCK_GET_HW_INFO, &driver, 0u);
    CHECK(mock_ethosu.register_base == &fake_register);
    CHECK(mock_ethosu.fast_memory == NULL);
    CHECK(mock_ethosu.fast_memory_size == 0u);
    CHECK(mock_ethosu.secure == 0u);
    CHECK(mock_ethosu.privileged == 1u);
}

static void test_init_with_fast_memory(void)
{
    struct ethosu_driver driver = {0};
    struct npu_sdk_config config = valid_config();
    _Alignas(32) unsigned char fast_memory[65];
    config.secure = true;
    config.fast_memory = &fast_memory[32];
    config.fast_memory_size = 33u;

    mock_ethosu_reset();
    CHECK(npu_sdk_init(&driver, &config) == NPU_SDK_OK);
    CHECK(mock_ethosu.call_count == 2u);
    expect_call(0u, MOCK_INIT, &driver, 0u);
    expect_call(1u, MOCK_GET_HW_INFO, &driver, 0u);
    CHECK(mock_ethosu.register_base == &fake_register);
    CHECK(mock_ethosu.fast_memory == &fast_memory[32]);
    CHECK(mock_ethosu.fast_memory_size == 33u);
    CHECK(mock_ethosu.secure == 1u);
    CHECK(mock_ethosu.privileged == 0u);
}

static void test_deinit(void)
{
    struct ethosu_driver driver = {0};

    mock_ethosu_reset();
    npu_sdk_deinit(NULL);
    CHECK(mock_ethosu.call_count == 0u);
    npu_sdk_deinit(&driver);
    CHECK(mock_ethosu.call_count == 1u);
    expect_call(0u, MOCK_DEINIT, &driver, 0u);
}

static void test_reset(void)
{
    struct ethosu_driver driver = {0};

    mock_ethosu_reset();
    CHECK(npu_sdk_reset(NULL) == NPU_SDK_INVALID_ARGUMENT);
    CHECK(mock_ethosu.call_count == 0u);
    CHECK(npu_sdk_reset(&driver) == NPU_SDK_OK);
    mock_ethosu.reset_result = -1;
    CHECK(npu_sdk_reset(&driver) == NPU_SDK_RESET_FAILED);
    CHECK(mock_ethosu.call_count == 2u);
    expect_call(0u, MOCK_RESET, &driver, 0u);
    expect_call(1u, MOCK_RESET, &driver, 0u);
}

static void test_get_info(void)
{
    struct ethosu_driver driver = {0};
    struct npu_sdk_hw_info info = {
        .hw.cfg.macs_per_cc = 8u,
        .driver_version.major = 1u,
        .macs_per_cycle = 1u,
    };

    mock_ethosu_reset();
    mock_ethosu.capture_info_inputs = true;
    CHECK(npu_sdk_get_info(NULL, &info) == NPU_SDK_INVALID_ARGUMENT);
    CHECK(npu_sdk_get_info(&driver, NULL) == NPU_SDK_INVALID_ARGUMENT);
    CHECK(info.macs_per_cycle == 1u);
    CHECK(mock_ethosu.call_count == 0u);

    CHECK(npu_sdk_get_info(&driver, &info) == NPU_SDK_OK);
    CHECK(mock_ethosu.call_count == 2u);
    expect_call(0u, MOCK_GET_HW_INFO, &driver, 0u);
    expect_call(1u, MOCK_GET_DRIVER_VERSION, NULL, 0u);
    CHECK(mock_ethosu.initial_macs_per_cc == 0u);
    CHECK(mock_ethosu.initial_driver_major == 0u);
    CHECK(info.hw.version.product_major == ETHOSU_PRODUCT_U85);
    CHECK(info.hw.version.arch_major_rev == 2u);
    CHECK(info.hw.cfg.macs_per_cc == 9u);
    CHECK(info.hw.cfg.cmd_stream_version == 1u);
    CHECK(info.hw.cfg.custom_dma == 1u);
    CHECK(info.driver_version.major == 2u);
    CHECK(info.driver_version.minor == 3u);
    CHECK(info.driver_version.patch == 4u);
    CHECK(info.macs_per_cycle == 512u);
}

static void test_get_info_shift_limit(void)
{
    struct ethosu_driver driver = {0};
    struct npu_sdk_hw_info info;

    mock_ethosu_reset();
    mock_ethosu.hw_info.cfg.macs_per_cc = 31u;
    CHECK(npu_sdk_get_info(&driver, &info) == NPU_SDK_OK);
    CHECK(info.macs_per_cycle == UINT32_C(0x80000000));
    mock_ethosu.hw_info.cfg.macs_per_cc = 32u;
    CHECK(npu_sdk_get_info(&driver, &info) == NPU_SDK_OK);
    CHECK(info.macs_per_cycle == 0u);
}

static void test_irq_handler(void)
{
    struct ethosu_driver driver = {0};

    mock_ethosu_reset();
    npu_sdk_irq_handler(NULL);
    CHECK(mock_ethosu.call_count == 0u);
    npu_sdk_irq_handler(&driver);
    CHECK(mock_ethosu.call_count == 1u);
    expect_call(0u, MOCK_IRQ, &driver, 0u);
}

static void test_status_strings(void)
{
    static const struct {
        enum npu_sdk_status status;
        const char *expected;
    } cases[] = {
        { NPU_SDK_OK, "OK" },
        { NPU_SDK_INVALID_ARGUMENT, "INVALID_ARGUMENT" },
        { NPU_SDK_DRIVER_INIT_FAILED, "DRIVER_INIT_FAILED" },
        { NPU_SDK_MAC_MISMATCH, "MAC_MISMATCH" },
        { NPU_SDK_MODEL_INVALID, "MODEL_INVALID" },
        { NPU_SDK_NO_MEMORY, "NO_MEMORY" },
        { NPU_SDK_FAST_MEM_REQUIRED, "FAST_MEM_REQUIRED" },
        { NPU_SDK_ALIGNMENT_ERROR, "ALIGNMENT_ERROR" },
        { NPU_SDK_BUSY, "BUSY" },
        { NPU_SDK_INVOKE_FAILED, "INVOKE_FAILED" },
        { NPU_SDK_RESET_FAILED, "RESET_FAILED" },
        { (enum npu_sdk_status)99, "UNKNOWN" },
    };

    for (size_t i = 0u; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        const char *actual = npu_sdk_status_to_str(cases[i].status);
        CHECK(actual != NULL);
        CHECK(strcmp(actual, cases[i].expected) == 0);
    }
}

static void test_pmu_invalid_arguments(void)
{
    struct ethosu_driver driver = {0};
    uint64_t cycles = 1u;

    mock_ethosu_reset();
    CHECK(npu_sdk_pmu_start(NULL) == NPU_SDK_INVALID_ARGUMENT);
    CHECK(npu_sdk_pmu_get_cycles(NULL, &cycles) == NPU_SDK_INVALID_ARGUMENT);
    CHECK(npu_sdk_pmu_get_cycles(&driver, NULL) == NPU_SDK_INVALID_ARGUMENT);
    CHECK(npu_sdk_pmu_stop(NULL, &cycles) == NPU_SDK_INVALID_ARGUMENT);
    CHECK(npu_sdk_pmu_stop(NULL, NULL) == NPU_SDK_INVALID_ARGUMENT);
    CHECK(cycles == 1u);
    CHECK(mock_ethosu.call_count == 0u);
}

static void test_pmu_read_and_stop(void)
{
    struct ethosu_driver driver = {0};
    uint64_t cycles = 0u;

    mock_ethosu_reset();
    CHECK(npu_sdk_pmu_start(&driver) == NPU_SDK_OK);
    CHECK(mock_ethosu.call_count == 3u);

    mock_ethosu.cycles = UINT64_C(0x123456789a);
    CHECK(npu_sdk_pmu_get_cycles(&driver, &cycles) == NPU_SDK_OK);
    CHECK(cycles == UINT64_C(0x123456789a));
    CHECK(mock_ethosu.call_count == 4u);

    mock_ethosu.cycles = UINT64_C(0x23456789ab);
    CHECK(npu_sdk_pmu_stop(&driver, &cycles) == NPU_SDK_OK);
    CHECK(cycles == UINT64_C(0x23456789ab));
    CHECK(mock_ethosu.call_count == 7u);
    expect_call(0u, MOCK_PMU_ENABLE, &driver, 0u);
    expect_call(1u, MOCK_PMU_RESET, &driver, 0u);
    expect_call(2u, MOCK_PMU_ENABLE_COUNTER, &driver, ETHOSU_PMU_CCNT_Msk);
    expect_call(3u, MOCK_PMU_GET_CYCLES, &driver, 0u);
    expect_call(4u, MOCK_PMU_DISABLE_COUNTER, &driver, ETHOSU_PMU_CCNT_Msk);
    expect_call(5u, MOCK_PMU_GET_CYCLES, &driver, 0u);
    expect_call(6u, MOCK_PMU_DISABLE, &driver, 0u);
}

static void test_pmu_stop_without_output(void)
{
    struct ethosu_driver driver = {0};

    mock_ethosu_reset();
    CHECK(npu_sdk_pmu_start(&driver) == NPU_SDK_OK);
    CHECK(mock_ethosu.call_count == 3u);
    CHECK(npu_sdk_pmu_stop(&driver, NULL) == NPU_SDK_OK);
    CHECK(mock_ethosu.call_count == 5u);
    expect_call(3u, MOCK_PMU_DISABLE_COUNTER, &driver, ETHOSU_PMU_CCNT_Msk);
    expect_call(4u, MOCK_PMU_DISABLE, &driver, 0u);
}

int main(void)
{
    test_init_invalid_arguments();
    test_init_unaligned_fast_memory();
    test_init_driver_failure();
    test_init_mac_mismatch();
    test_init_without_fast_memory();
    test_init_with_fast_memory();
    test_deinit();
    test_reset();
    test_get_info();
    test_get_info_shift_limit();
    test_irq_handler();
    test_status_strings();
    test_pmu_invalid_arguments();
    test_pmu_read_and_stop();
    test_pmu_stop_without_output();
    return EXIT_SUCCESS;
}
