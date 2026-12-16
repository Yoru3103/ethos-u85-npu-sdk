#include "ethosu_driver.h"

#if defined(__ARM_ARCH_8_1M_MAIN__) || defined(__ARM_ARCH_8M_MAIN__) || defined(__ARM_ARCH_7EM__)

/* Private CMSIS device definitions for the SCB cache helpers. */
typedef int32_t IRQn_Type;
#define __CM85_REV 0x0000U
#define __FPU_PRESENT 1U
#define __FPU_DP 0U
#define __MPU_PRESENT 0U
#define __ICACHE_PRESENT 1U
#define __DCACHE_PRESENT 1U
#define __VTOR_PRESENT 1U
#define __PMU_PRESENT 0U
#define __SAUREGION_PRESENT 0U
#define __DSP_PRESENT 1U
#define __NVIC_PRIO_BITS 3U
#define __Vendor_SysTickConfig 1U

#include <core_cm85.h>

static void maintain_dcache(const uint64_t *base_addr,
                            const size_t *base_addr_size,
                            int num_base_addr,
                            bool invalidate)
{
    if (base_addr == NULL || base_addr_size == NULL || num_base_addr <= 0 ||
        (SCB->CCR & SCB_CCR_DC_Msk) == 0U) {
        return;
    }

    /* Leave room for the cache-line offset CMSIS adds to the signed size. */
    const size_t max_chunk = 0x40000000U;
    for (int i = 0; i < num_base_addr; ++i) {
        uint64_t address = base_addr[i];
        size_t remaining = base_addr_size[i];
        if (address == 0U || remaining == 0U) {
            continue;
        }

        while (remaining > 0U) {
            size_t chunk = remaining > max_chunk ? max_chunk : remaining;
            if (invalidate) {
                SCB_InvalidateDCache_by_Addr((void *)(uintptr_t)address, (int32_t)chunk);
            } else {
                SCB_CleanDCache_by_Addr((void *)(uintptr_t)address, (int32_t)chunk);
            }
            address += chunk;
            remaining -= chunk;
        }
    }
}

void ethosu_flush_dcache(const uint64_t *base_addr, const size_t *base_addr_size, int num_base_addr)
{
    maintain_dcache(base_addr, base_addr_size, num_base_addr, false);
}

void ethosu_invalidate_dcache(const uint64_t *base_addr, const size_t *base_addr_size, int num_base_addr)
{
    maintain_dcache(base_addr, base_addr_size, num_base_addr, true);
}

#endif
