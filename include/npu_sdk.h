#ifndef NPU_SDK_H
#define NPU_SDK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "ethosu_driver.h"

#ifdef __cplusplus
extern "C" {
#endif

// SDK 统一要求的内存基址对齐字节数（满足 Ethos-U85 16B 与 Cortex-M85 D-Cache 32B 对齐）。
#define NPU_SDK_ALIGNMENT_BYTES 32u

// 本 SDK 锁定的目标 NPU 每周期 MAC 数量（Ethos-U85-512）。
#define NPU_SDK_EXPECTED_MACS 512u

/**
 * @brief NPU SDK 统一状态与错误码。
 */
enum npu_sdk_status {
    NPU_SDK_OK = 0,                    /**< 执行成功 */
    NPU_SDK_INVALID_ARGUMENT = -1,     /**< 空指针、非法长度或配置参数无效 */
    NPU_SDK_DRIVER_INIT_FAILED = -2,   /**< 底层 ethosu_init 初始化失败 */
    NPU_SDK_MAC_MISMATCH = -3,         /**< 目标硬件实际 MAC 数不等于 512 (log2 != 9) */
    NPU_SDK_MODEL_INVALID = -4,        /**< 模型元数据非法或与 U85-512 不匹配 */
    NPU_SDK_NO_MEMORY = -5,            /**< 外部提供的 arena 或 fast_arena 容量不足 */
    NPU_SDK_FAST_MEM_REQUIRED = -6,    /**< 模型为 Dedicated SRAM 模式但未提供高速 SRAM */
    NPU_SDK_ALIGNMENT_ERROR = -7,      /**< 内存基址未满足 NPU_SDK_ALIGNMENT_BYTES 对齐要求 */
    NPU_SDK_BUSY = -8,                 /**< NPU 正在执行任务，无法重入 */
    NPU_SDK_INVOKE_FAILED = -9,        /**< NPU 推理执行报错或超时 */
    NPU_SDK_RESET_FAILED = -10,        /**< 底层 ethosu_soft_reset 软复位失败 */
};

/**
 * @brief 模型运行所需的内存模式。
 */
enum npu_memory_mode {
    NPU_MEM_MODE_SINGLE_ARENA = 0,     /**< 单工作区模式（Sram_Only / Shared_Sram） */
    NPU_MEM_MODE_DEDICATED_SRAM = 1,   /**< 双级高速缓存模式（Dedicated_Sram / Spilling） */
};

/**
 * @brief NPU 设备初始化配置参数。
 */
struct npu_sdk_config {
    uintptr_t register_base;           /**< 必填：NPU APB 寄存器物理基地址（不可为 0） */
    bool secure;                       /**< true 启用 Secure 访问模式，false 使用 Non-Secure 模式 */
    bool privileged;                   /**< true 启用 Privileged 访问模式，false 使用 Unprivileged 模式 */
    void *fast_memory;                 /**< 可选：板载 Dedicated SRAM 基址，非 NULL 时须按 32 字节对齐 */
    size_t fast_memory_size;           /**< 可选：Dedicated SRAM 字节大小；不使用时与 fast_memory 同时填 0/NULL */
};

/**
 * @brief NPU 硬件与驱动版本信息。
 */
struct npu_sdk_hw_info {
    struct ethosu_hw_info hw;                    /**< 底层读取的 NPU 硬件版本与配置寄存器信息 */
    struct ethosu_driver_version driver_version; /**< ethos-u-core-driver 驱动版本号 */
    uint32_t macs_per_cycle;                     /**< 解码后的每周期 MAC 数（U85-512 应为 512） */
};

/**
 * @brief 初始化并注册 Ethos-U85-512 NPU 驱动实例。
 *
 * 校验参数合法性与可选 fast_memory 的 32 字节对齐后调用 ethosu_init()，
 * 并读取硬件配置确认实际 MAC 数为 512；若 MAC 数不匹配，函数会自动调用
 * ethosu_deinit() 回滚。
 *
 * @param[in,out] driver 由调用方分配并持有的 ethosu_driver 句柄指针。
 * @param[in]     config NPU 初始化配置指针。
 *
 * @return NPU_SDK_OK                 初始化成功且硬件校验通过。
 * @return NPU_SDK_INVALID_ARGUMENT   driver/config 为 NULL、register_base 为 0，
 *                                    或 fast_memory 与 fast_memory_size 未成对指定。
 * @return NPU_SDK_ALIGNMENT_ERROR    fast_memory 非 NULL 但未按 32 字节对齐。
 * @return NPU_SDK_DRIVER_INIT_FAILED 底层 ethosu_init() 返回失败。
 * @return NPU_SDK_MAC_MISMATCH       硬件实际 MAC 数不是 512（已自动反初始化）。
 *
 * @note 调用前使能 NPU 时钟、解除复位并禁用对应 IRQ。成功后清除待处理中断，再使能 IRQ。
 */
enum npu_sdk_status npu_sdk_init(struct ethosu_driver *driver,
                                const struct npu_sdk_config *config);

/**
 * @brief 反初始化并注销 NPU 驱动实例。
 *
 * @param[in,out] driver 之前由 npu_sdk_init() 初始化的驱动句柄；传入 NULL 时安全忽略。
 *
 * @note 调用前需确保没有正在运行或等待完成的 NPU 推理任务。
 */
void npu_sdk_deinit(struct ethosu_driver *driver);

/**
 * @brief 对 NPU 执行软复位。
 *
 * 封装底层 ethosu_soft_reset()，常用于推理超时或硬件报错后的异常恢复。
 *
 * @param[in,out] driver 已初始化的驱动句柄指针。
 *
 * @return NPU_SDK_OK               软复位成功。
 * @return NPU_SDK_INVALID_ARGUMENT driver 为 NULL。
 * @return NPU_SDK_RESET_FAILED     底层软复位返回失败。
 */
enum npu_sdk_status npu_sdk_reset(struct ethosu_driver *driver);

/**
 * @brief 查询 NPU 硬件信息与底层驱动版本。
 *
 * @param[in]  driver 已初始化的驱动句柄指针。
 * @param[out] info   用于接收硬件版本、驱动版本与每周期 MAC 数的结构体指针。
 *
 * @return NPU_SDK_OK               查询成功。
 * @return NPU_SDK_INVALID_ARGUMENT driver 或 info 为 NULL。
 */
enum npu_sdk_status npu_sdk_get_info(struct ethosu_driver *driver, struct npu_sdk_hw_info *info);

/**
 * @brief NPU 中断处理转发入口。
 *
 * 须由板级 NPU 中断服务函数（ISR）调用，内部转发至 ethosu_irq_handler()
 * 以唤醒阻塞在 ethosu_wait() 上的推理调用（Raw / TFLM / ExecuTorch 共用）。
 *
 * @param[in,out] driver 触发中断的 NPU 驱动句柄；传入 NULL 时安全忽略。
 */
void npu_sdk_irq_handler(struct ethosu_driver *driver);

/**
 * @brief 将状态码转换为简短可读的常量字符串。
 *
 * @param[in] status SDK 状态码枚举值。
 *
 * @return 以 '\\0' 结尾的静态常量字符串（不会返回 NULL；未知值返回 "UNKNOWN"）。
 */
const char *npu_sdk_status_to_str(enum npu_sdk_status status);

/**
 * @brief 启动 NPU PMU 硬件周期计数。
 *
 * 依次使能 PMU（请求 NPU 保持供电）、清零周期计数器并开启周期计数。
 *
 * @param[in,out] driver 已初始化的驱动句柄指针。
 *
 * @return NPU_SDK_OK               启动成功。
 * @return NPU_SDK_INVALID_ARGUMENT driver 为 NULL。
 *
 * @note 每次成功调用后，必须配对调用一次 npu_sdk_pmu_stop() 以释放 PMU 供电请求。
 */
enum npu_sdk_status npu_sdk_pmu_start(struct ethosu_driver *driver);

/**
 * @brief 读取当前 NPU PMU 64 位周期计数值。
 *
 * 读取期间不停止计数器，也不释放供电请求，可在一次 start/stop 区间内多次读取。
 *
 * @param[in,out] driver 已初始化且已启动 PMU 的驱动句柄指针。
 * @param[out]    cycles 输出当前累计周期计数。
 *
 * @return NPU_SDK_OK               读取成功。
 * @return NPU_SDK_INVALID_ARGUMENT driver 或 cycles 为 NULL。
 */
enum npu_sdk_status npu_sdk_pmu_get_cycles(struct ethosu_driver *driver, uint64_t *cycles);

/**
 * @brief 停止 NPU PMU 硬件周期计数并释放供电请求。
 *
 * 先关闭周期计数器，按需读取最终计数值，再关闭 PMU 并释放对应的供电引用计数。
 *
 * @param[in,out] driver     已初始化且已启动 PMU 的驱动句柄指针。
 * @param[out]    cycles_out 可选：输出停止时刻的累计周期计数；传入 NULL 可跳过读数。
 *
 * @return NPU_SDK_OK               停止成功。
 * @return NPU_SDK_INVALID_ARGUMENT driver 为 NULL。
 */
enum npu_sdk_status npu_sdk_pmu_stop(struct ethosu_driver *driver, uint64_t *cycles_out);

#ifdef __cplusplus
}
#endif

#endif
