# Ethos-U85-512 NPU SDK

面向 **Arm Ethos-U85-512 (512 MACs/cycle)** 的轻量化、开箱即用裸机（Bare-metal）NPU SDK，基于 Arm 官方 `ethos-u-core-driver` 与 `CMSIS_6` 构建，当前目标平台为 **Cortex-M85 + Ethos-U85-512 FPGA/SoC**。

SDK 采用 **“纯 C11 核心底座（必选） + 可选运行时适配层（Raw / TFLM / ExecuTorch）”** 的两层架构：既满足 FPGA Bring-up 与极致裁剪固件的最小化需求，又能够平滑承接基于 MLEK 生态的 `.tflite`（TFLM）与 `.pte`（ExecuTorch）模型资产。

---

## 1. 整体架构与设计理念

![Ethos-U85-512 NPU SDK 分层架构](docs/architecture.svg)

### 核心设计原则

- **固定单硬件目标（Ethos-U85-512）**：编译期锁定 `ethos-u85-512`（`ETHOSU_MULTI_VARIANT=OFF`），初始化阶段校验硬件 `macs_per_cc == 9`（$2^9 = 512$ MACs），消除多型号动态分发开销与误配风险。
- **底座共享，解耦板级依赖**：将原先在 MLEK 中与特定评估板耦合的 NPU 初始化、IRQ 转发、D-Cache 维护、PMU 统计收敛到纯 C11 的 `NpuSdk::Device` 底座；Raw / TFLM / ExecuTorch 三种运行时共用同一硬件底座（`ethosu_init` 注册的驱动实例可被 TFLM / ExecuTorch 直接通过 `ethosu_reserve_driver` 获取）。
- **外部分配内存，内部治理切片（零 `malloc` 依赖）**：SDK 内部不做任何动态内存分配；所有工作内存由外部按自身方式提供（静态数组、链接脚本指定段、RTOS 内存池、多模型复用缓冲或堆内存均可），通过 `(ptr, size)` 注入 SDK，由 SDK 内部统一完成 **32 字节对齐修正、容量边界校验、控制块与工作区切片**。
- **按需启用运行时，不污染最小化构建**：
  - **Raw Runtime（默认开启）**：纯 C11、零外部重型框架，直接执行 Vela `--output-format raw` 产出的 COP1 命令流，适合 FPGA Bring-up、硬件回归与极小固件。
  - **TFLM / ExecuTorch Runtime（默认关闭）**：通过 CMake 开关与外部依赖路径按需接入，不强行将重型第三方源码塞入主仓库，兼顾既有 `.tflite` / `.pte` 模型复用与 CPU 回退算子需求。

### 明确不做的事情（Non-Goals）

- 不绑定特定 RTOS 或特定芯片的时钟/复位/电源/引脚 BSP。
- 不把 TFLM 或 ExecuTorch 完整源码硬拷贝进核心仓库（仅提供轻薄适配层与 CMake 接入点）。
- Raw 模式下不在板端在线解析 `.tflite` / `.npz` 文件，也不实现 CPU 算子回退（需要 CPU 回退时直接开启 TFLM 或 ExecuTorch 运行时）。

---

## 2. 三种运行时路线对比与选型

| 维度 | Raw Runtime（默认 ON） | TFLM Runtime（可选） | ExecuTorch Runtime（可选） |
| --- | --- | --- | --- |
| **CMake 开关** | `NPU_SDK_ENABLE_RAW=ON` | `NPU_SDK_ENABLE_TFLM=ON` | `NPU_SDK_ENABLE_EXECUTORCH=ON` |
| **导出目标** | `NpuSdk::RuntimeRaw` | `NpuSdk::RuntimeTflm` | `NpuSdk::RuntimePte` |
| **实现语言** | 纯 C11 | C++17（对外可提供 C/C++ 入口） | C++17（对外可提供 C/C++ 入口） |
| **模型输入格式** | Vela Raw `.npz`（离线打包为 `npu_model_t`） | Vela 编译后的 `.tflite` | ExecuTorch + Vela 编译后的 `.pte` |
| **CPU 回退算子** | 不支持（100% NPU 执行） | 支持（TFLM / CMSIS-NN） | 支持（ExecuTorch / CMSIS-NN） |
| **底层驱动与中断** | 共用 Layer 1 `NpuSdk::Device`（均依赖 NPU IRQ 唤醒 `ethosu_wait`） | 共用 Layer 1 `NpuSdk::Device` | 共用 Layer 1 `NpuSdk::Device` |
| **典型场景** | FPGA Bring-up、算子回归、极致裁剪固件 | 复用现有 TFLite/MLEK 模型 | 复用现有 PyTorch/ExecuTorch 模型 |

---

## 3. 内存模型与模式说明（Single Arena vs Dedicated SRAM）

无论使用哪种运行时，Ethos-U85 底层执行均遵循以下内存区域（Region）约定。在 Raw 模式下，模型描述符 `struct npu_model` 自带内存模式与精确大小；在 TFLM / ExecuTorch 模式下，同样由外部注入主工作区 `(arena, arena_size)`，并复用板级或会话级高速 SRAM。

| 内存模式 | Vela 编译特征 | Region 分配约定 | 运行时内存注入方式 |
| --- | --- | --- | --- |
| **单工作区模式**<br>（`Sram_Only` / `Shared_Sram`） | `scratch_fast_size == 0` | `Region 0`：权重（RO/Flash）<br>`Region 1`：主工作区 `scratch`（SRAM） | 外部只需提供一块主工作区 `(arena, arena_size)` |
| **双级高速缓存模式**<br>（`Dedicated_Sram` / Spilling） | `scratch_fast_size > 0` | `Region 0`：权重（EXT/Flash）<br>`Region 1`：主工作区 `scratch`（DRAM/EXT）<br>`Region 2`：高速工作区 `scratch_fast`（Dedicated SRAM） | 外部提供主工作区 `(arena, arena_size)`；高速 SRAM 优先在 **Device 级初始化**统一注册（对应板载固定片上 SRAM，对 Raw / TFLM / PTE 全部生效），Raw 模式也支持在 **Session 级**单独覆盖 |

> **地址对齐与安全性原则**：
> - Ethos-U85 硬件要求命令流与非零 Region 基址 **16 字节对齐**；Cortex-M85 开启 D-Cache 时要求 **32 字节对齐**。SDK 统一按 **32 字节**对齐管理。
> - 调用方必须同时传入 `(ptr, size)`，而不是只传首地址——SDK 内部据此执行严格边界检查，防止更换大模型后发生静默内存越界。
> - 在 `Dedicated_Sram` 场景下，如果主工作区位于外部 DRAM（EXT AXI），需确认板级 `NPU_REGIONCFG_1` 或 `ethosu_config_select` 与物理 AXI 端口映射一致。

---

## 4. 仓库结构

```text
ethos-u85-npu-sdk/
├── CMakeLists.txt                  # CMake 构建入口，导出 NpuSdk::Driver / Device 及可选 Runtime 目标
├── docs/
│   └── architecture.svg            # SDK 两层架构图
├── include/
│   ├── npu_sdk.h                   # Layer 1 设备核心与公共类型头文件
│   ├── npu_runtime_raw.h           # （规划）Layer 2 Raw Runtime 头文件（纯 C11）
│   ├── npu_runtime_tflm.hpp        # （规划）Layer 2 可选 TFLM 适配头文件
│   └── npu_runtime_pte.hpp         # （规划）Layer 2 可选 ExecuTorch (.pte) 适配头文件
├── src/
│   ├── npu_sdk.c                   # Layer 1 设备生命周期、硬件校验、IRQ 与 PMU 实现
│   ├── npu_cache_m85.c             # （规划）默认 Cortex-M85 CMSIS D-Cache 维护实现
│   └── runtime/                    # （规划）Layer 2 各运行时实现
│       ├── raw/                    # Raw COP1 会话管理与执行（纯 C11）
│       ├── tflm/                   # 可选 TFLM 适配层（封装 Interpreter + ethos-u Custom Op）
│       └── pte/                    # 可选 ExecuTorch 适配层（封装 Method + EthosUBackend）
├── platform/
│   └── fpga/
│       └── npu_platform.h          # FPGA 平台寄存器基址、IRQ 号与 MAC 配置（暂定）
├── tools/
│   └── vela_npz_to_c.py            # （规划）将 Vela --output-format raw 的 .npz 打包为 npu_model_t
├── dependencies/
│   ├── core-driver/                # Arm Ethos-U Core Driver (submodule)
│   └── cmsis-6/                    # Arm CMSIS 6 (submodule)
└── tests/
    └── vectors/
        └── int8_add/               # 最小算子 Bring-up 测试向量（add.json / golden.json）
```

---

## 5. SDK 公共 API 入口总览

### 5.1 公共状态码与通用类型（Layer 1）

```c
enum npu_sdk_status {
    NPU_SDK_OK = 0,
    NPU_SDK_INVALID_ARGUMENT   = -1,  /* 空指针、非法索引或无效参数 */
    NPU_SDK_DRIVER_INIT_FAILED = -2,  /* 底层 ethosu_init 失败 */
    NPU_SDK_MAC_MISMATCH       = -3,  /* 硬件实际 MAC 数不是 512 (log2 != 9) */
    NPU_SDK_MODEL_INVALID      = -4,  /* 模型元数据非法或非 U85-512 目标（规划） */
    NPU_SDK_NO_MEMORY          = -5,  /* 外部传入的 arena 或 fast_arena 容量不足（规划） */
    NPU_SDK_FAST_MEM_REQUIRED  = -6,  /* 模型为 Dedicated 模式但未提供高速 SRAM（规划） */
    NPU_SDK_ALIGNMENT_ERROR    = -7,  /* 模型只读段未满足硬件对齐要求（规划） */
    NPU_SDK_BUSY               = -8,  /* NPU 正忙，无法重入（规划） */
    NPU_SDK_INVOKE_FAILED      = -9,  /* NPU 推理硬件报错或超时（规划） */
};

enum npu_memory_mode {
    NPU_MEM_MODE_SINGLE_ARENA   = 0,  /* Sram_Only / Shared_Sram (scratch_fast_size == 0) */
    NPU_MEM_MODE_DEDICATED_SRAM = 1,  /* Dedicated_Sram (scratch_fast_size > 0) */
};

struct npu_sdk_config {
    uintptr_t register_base;          /* NPU APB 寄存器基地址（当前代码暂名 register_basic） */
    bool      secure;                 /* Secure / Non-Secure 模式 */
    bool      privileged;             /* Privileged / Unprivileged 模式 */
    void     *fast_memory;            /* 可选：板载 Dedicated SRAM 基址（Raw/TFLM/PTE 共享） */
    size_t    fast_memory_size;       /* 可选：板载 Dedicated SRAM 大小（字节） */
};
```

### 5.2 Layer 1：设备底座 API（必选，纯 C11，所有运行时共用）

> 注：当前 [include/npu_sdk.h](include/npu_sdk.h) 已实现第一版 `npu_sdk_init(driver, config)`（字段 `register_basic`）；后续迭代将演进补齐以下完整设备层接口。

| API | 状态 | 说明 |
| --- | --- | --- |
| `enum npu_sdk_status npu_sdk_init(struct ethosu_driver *driver, const struct npu_sdk_config *config);` | **已实现**（基础版） | 初始化 `ethosu_driver`、注册到驱动表并校验硬件 `macs_per_cc == 9`（U85-512）；后续补齐 `fast_memory` 透传。 |
| `void npu_sdk_deinit(struct ethosu_driver *driver);` | 规划中 | 反初始化 NPU 驱动句柄并注销。 |
| `enum npu_sdk_status npu_sdk_reset(struct ethosu_driver *driver);` | 规划中 | 执行 NPU 软复位（`ethosu_soft_reset`），用于超时或硬件异常恢复。 |
| `enum npu_sdk_status npu_sdk_get_info(struct ethosu_driver *driver, struct npu_sdk_hw_info *info);` | 规划中 | 读取硬件版本、MAC 数、命令流版本及驱动版本，便于 Bring-up 自检。 |
| `void npu_sdk_irq_handler(struct ethosu_driver *driver);` | 规划中 | **必须由板级 NPU ISR 调用**，转发至 `ethosu_irq_handler`；Raw / TFLM / ExecuTorch 均依赖该中断完成 `ethosu_wait` 唤醒。 |
| `const char *npu_sdk_status_to_str(enum npu_sdk_status status);` | 规划中 | 返回错误码对应的简短可读字符串，便于串口日志定位。 |
| `enum npu_sdk_status npu_sdk_pmu_get_cycles(struct ethosu_driver *driver, uint64_t *cycles);` | 规划中（可选） | 读取最近一次 NPU 推理的硬件周期计数（基于 U85 PMU）。 |

### 5.3 Layer 2A：Raw Runtime API（默认开启，纯 C11）

面向 Vela `--output-format raw` 打包生成的只读 `struct npu_model`，通过外部注入 `(arena, arena_size)` 驱动 NPU 执行；不透明会话句柄 `struct npu_session` 直接从外部 `arena` 头部切分，保持零动态分配与 ABI 稳定。

```c
/* 模型所需内存查询结果（由 npu_model_get_mem_req 填充） */
struct npu_mem_requirements {
    enum npu_memory_mode memory_mode;
    size_t arena_size;                /* 建议外部分配的主工作区总字节数（含控制块与 32B 对齐余量） */
    size_t fast_arena_size;           /* Dedicated 模式下所需高速 SRAM 字节数，否则为 0 */
    size_t alignment;                 /* 推荐对齐字节数（默认 32） */
};

/* 高级模式（npu_session_create_ex）外部注入内存描述符，仅在按会话覆盖高速 SRAM 时使用 */
struct npu_session_memory {
    void  *arena;                     /* 必选：主工作区首地址 */
    size_t arena_size;                /* 必选：主工作区字节大小 */
    void  *fast_arena;                /* 可选：覆盖 Device 级 fast_memory 的高速 SRAM 首地址 */
    size_t fast_arena_size;           /* 可选：高速 SRAM 字节大小 */
};

/* 零拷贝张量视图 */
struct npu_tensor_view {
    void          *data;              /* 指向工作区内的张量数据首地址 */
    size_t         size;              /* 张量总字节数 */
    const int32_t *dims;              /* 维度数组 */
    uint32_t       num_dims;          /* 维数 */
    uint32_t       elem_size;         /* 单元素字节数 */
    float          scale;             /* 量化 scale（非量化时为 0） */
    int32_t        zero_point;        /* 量化 zero_point */
};
```

| API | 状态 | 说明 |
| --- | --- | --- |
| `enum npu_sdk_status npu_model_validate(const struct npu_model *model);` | 规划中 | 校验模型 COP1 头、目标架构（U85-512）与只读段对齐。 |
| `enum npu_sdk_status npu_model_get_mem_req(const struct npu_model *model, struct npu_mem_requirements *req);` | 规划中 | 从模型读取内存模式（单区 / Dedicated）及所需 `arena_size`、`fast_arena_size` 与对齐要求，供多级内存池决定从 SRAM 还是 DRAM 分配主 `arena`。 |
| `enum npu_sdk_status npu_session_create(struct ethosu_driver *driver, const struct npu_model *model, void *arena, size_t arena_size, struct npu_session **out_session);` | 规划中 | **默认极简会话创建入口**。无论单区还是 Dedicated 模式，统一只传一组主 `(arena, arena_size)`；内部自动 32B 对齐切片与容量校验，Dedicated 模式自动复用 `npu_sdk_init` 注册的板级 `fast_memory`。 |
| `enum npu_sdk_status npu_session_create_ex(struct ethosu_driver *driver, const struct npu_model *model, const struct npu_session_memory *mem, struct npu_session **out_session);` | 规划中 | 高级扩展入口，仅在需要按会话动态指定或覆盖 `fast_arena` 时使用。 |
| `void npu_session_destroy(struct npu_session *session);` | 规划中 | 结束会话（不释放外部内存，内存归还调用方复用）。 |
| `uint32_t npu_session_input_count(const struct npu_session *session);` | 规划中 | 获取模型输入张量个数。 |
| `uint32_t npu_session_output_count(const struct npu_session *session);` | 规划中 | 获取模型输出张量个数。 |
| `enum npu_sdk_status npu_session_get_input(struct npu_session *session, uint32_t index, struct npu_tensor_view *view);` | 规划中 | 获取第 `index` 个输入张量的零拷贝指针、大小及形状/量化信息。 |
| `enum npu_sdk_status npu_session_get_output(struct npu_session *session, uint32_t index, struct npu_tensor_view *view);` | 规划中 | 获取第 `index` 个输出张量的零拷贝指针、大小及形状/量化信息。 |
| `enum npu_sdk_status npu_session_set_input(struct npu_session *session, uint32_t index, const void *src, size_t size);` | 规划中 | 带长度校验的便捷输入拷贝接口。 |
| `enum npu_sdk_status npu_session_copy_output(struct npu_session *session, uint32_t index, void *dst, size_t size);` | 规划中 | 带长度校验的便捷输出拷贝接口。 |
| `enum npu_sdk_status npu_session_run(struct npu_session *session);` | 规划中 | **核心同步推理入口**：执行一次完整推理并阻塞等待完成。 |
| `enum npu_sdk_status npu_session_run_async(struct npu_session *session);` | 规划中（可选） | 非阻塞提交推理任务，配合 `npu_session_wait` 使用。 |
| `enum npu_sdk_status npu_session_wait(struct npu_session *session, bool block);` | 规划中（可选） | 阻塞等待或轮询异步推理结果。 |

### 5.4 Layer 2B：可选 TFLM Runtime 适配入口（`NPU_SDK_ENABLE_TFLM=ON`）

面向既有 MLEK / `.tflite` 工作流，去除 MLEK 板级耦合，保留一致的“外部 Arena 注入 + 极简执行”风格：

| API / 能力（规划） | 说明 |
| --- | --- |
| `npu_tflm_session_create(model_flatbuffer, model_size, arena, arena_size, op_resolver, &session)` | 用外部传入的 Tensor Arena 初始化 `MicroInterpreter`，自动注册 `ethos-u` Custom Op（复用 Layer 1 已初始化的 U85-512 驱动）并完成 `AllocateTensors()`。 |
| `npu_tflm_session_get_input` / `get_output` | 按索引获取输入/输出 `TfLiteTensor*` 或统一 `npu_tensor_view`。 |
| `npu_tflm_session_run(session)` | 执行 `Invoke()`，自动协调 CPU 回退算子与 NPU 卸载子图。 |
| `npu_tflm_session_destroy(session)` | 析构会话，归还外部 Arena。 |

### 5.5 Layer 2C：可选 ExecuTorch Runtime 适配入口（`NPU_SDK_ENABLE_EXECUTORCH=ON`）

面向 PyTorch / `.pte` 工作流，封装 ExecuTorch 在嵌入式端的内存规划器与 `EthosUBackend` 样板代码：

| API / 能力（规划） | 说明 |
| --- | --- |
| `npu_pte_session_create(pte_data, pte_size, method_name, &mem, &session)` | 从外部注入 `method_allocator` 缓冲与 `planned_buffer`（对应 ExecuTorch `MemoryManager`），加载 `.pte` Program 与 Method，自动对接 Layer 1 已初始化的 U85-512 驱动。 |
| `npu_pte_session_set_input` / `get_output` | 按索引设置输入 EValue/Tensor 与读取输出数据。 |
| `npu_pte_session_run(session)` | 调用 `method->execute()` 完成端到端推理（含 `EthosUBackend` Delegate 与 CPU 回退算子）。 |
| `npu_pte_session_destroy(session)` | 析构会话，归还外部内存。 |

### 5.6 平台适配与内置默认实现（Platform Hooks）

| 能力 | 默认行为 | 集成方定制方式 |
| --- | --- | --- |
| **Cortex-M85 D-Cache 维护** | （规划）Layer 1 内置基于 `CMSIS_6` `SCB_CleanDCache_by_Addr` / `SCB_InvalidateDCache_by_Addr` 的弱符号实现（CMake 开关 `NPU_SDK_DEFAULT_CACHE_OPS=ON`） | 若板级使用非缓存段或自定义 MPU，可关闭开关或自行定义 `ethosu_flush_dcache` / `ethosu_invalidate_dcache` 覆写 |
| **地址重映射与 AXI 配置** | 沿用 `ethos-u-core-driver` 弱符号默认配置 | 当 NPU 与 CPU 地址空间偏移不同，或 `Dedicated_Sram` 需调整 Region AXI 端口属性时，覆写 `ethosu_address_remap` / `ethosu_config_select` |
| **RTOS 同步原语** | 裸机使用 `core-driver` 默认 WFE 实现 | 接入 RTOS 时覆写 `ethosu_mutex_*` / `ethosu_semaphore_*` |

---

## 6. 开箱即用调用示例（Layer 1 + Raw Runtime）

```c
#include <string.h>
#include "npu_sdk.h"
#include "npu_runtime_raw.h"
#include "npu_platform.h"
#include "model_int8_add.h" /* 由 tools/vela_npz_to_c.py 从 Vela .npz 生成 */

static struct ethosu_driver g_npu_drv;

/* 外部自行决定内存来源：静态数组 / 指定链接段 / 内存池 / 动态分配均可 */
static uint8_t g_npu_arena[4096];

/* 绑定到平台中断向量表（NPU_FPGA_IRQN）—— Raw / TFLM / PTE 共用 */
void NPU_IRQHandler(void) {
    npu_sdk_irq_handler(&g_npu_drv);
}

int run_int8_add_demo(const int8_t a[4], const int8_t b[4], int8_t out[4]) {
    /* 1. 初始化 Layer 1 设备底座（校验 U85-512；若有板载 Dedicated SRAM 可在此传入） */
    struct npu_sdk_config dev_cfg = {
        .register_base    = NPU_FPGA_APB_BASE_S,
        .secure           = true,
        .privileged       = true,
        .fast_memory      = NULL,
        .fast_memory_size = 0,
    };
    if (npu_sdk_init(&g_npu_drv, &dev_cfg) != NPU_SDK_OK) {
        return -1;
    }

    /* 2. 查询模型自描述的内存模式与大小需求 */
    struct npu_mem_requirements req;
    if (npu_model_get_mem_req(&g_model_int8_add, &req) != NPU_SDK_OK) {
        return -1;
    }
    if (sizeof(g_npu_arena) < req.arena_size) {
        return -1;
    }

    /* 3. 将外部主内存块注入 SDK，内部自动对齐、校验、切片与绑定（Dedicated 自动复用板级 fast_memory） */
    struct npu_session *sess = NULL;
    if (npu_session_create(&g_npu_drv, &g_model_int8_add,
                           g_npu_arena, sizeof(g_npu_arena), &sess) != NPU_SDK_OK) {
        return -1;
    }

    /* 4. 填充输入并执行同步推理 */
    if (npu_session_set_input(sess, 0, a, 4) != NPU_SDK_OK ||
        npu_session_set_input(sess, 1, b, 4) != NPU_SDK_OK) {
        return -1;
    }
    if (npu_session_run(sess) != NPU_SDK_OK) {
        return -1;
    }

    /* 5. 读取输出并销毁会话 */
    if (npu_session_copy_output(sess, 0, out, 4) != NPU_SDK_OK) {
        return -1;
    }
    npu_session_destroy(sess);
    npu_sdk_deinit(&g_npu_drv);
    return 0;
}
```

> 若业务选择 TFLM 或 ExecuTorch 运行时，第 1 步（`npu_sdk_init`）与 `NPU_IRQHandler` **完全不变**，仅将第 2–5 步替换为 `npu_tflm_session_*` 或 `npu_pte_session_*`（或直接调用既有 MLEK/TFLM/ExecuTorch 应用代码）即可。

---

## 7. 构建与配置开关（CMake）

### 依赖说明与获取

- **`dependencies/core-driver`（必选）**：保留 Arm 官方 submodule，不手动裁剪 U55/U65 源码以便平滑同步上游修复；[CMakeLists.txt](CMakeLists.txt) 已强制锁定 `ETHOSU_MULTI_VARIANT=OFF` 与 `ETHOSU_TARGET_NPU_CONFIG=ethos-u85-512`，编译期仅参与编译 U85 相关文件，U55/U65 对最终固件零体积影响。
- **`dependencies/cmsis-6`（独立构建回退，集成可复用 CPU SDK）**：NPU SDK 不负责 Cortex-M85 CPU 初始化，`core-driver` 仅在编译期依赖 CMSIS Core 头文件（`cmsis_compiler.h` 中的 `__WFE()`/`__SEV()`，以及可选默认 D-Cache 维护接口）。集成进 Cortex-M85 CPU SDK 时，优先通过 `-DCMSIS_PATH=<CPU SDK 内 CMSIS 路径>` 复用外部 CMSIS，无需拉取 `dependencies/cmsis-6` 子模块，避免头文件版本冲突；独立编译本仓库时若未指定 `CMSIS_PATH`，则自动回退到 `dependencies/cmsis-6`。

```bash
# 独立构建（拉取全部子模块）
git submodule update --init --recursive

# 集成到已有 M85 CPU SDK（外部提供 CMSIS_PATH 时，只需拉取 core-driver）
git submodule update --init dependencies/core-driver
```

### CMake 选项总览

| 选项 | 默认值 | 状态 | 说明 |
| --- | --- | --- | --- |
| `ETHOSU_TARGET_NPU_CONFIG` | `ethos-u85-512`（锁定） | **已实现** | 强制锁定目标为 U85-512，不编入 U55/U65 |
| `CMSIS_PATH` | `dependencies/cmsis-6` | **已实现** | CMSIS 根目录；集成时可传入 CPU SDK 自带的 CMSIS 路径覆盖 |
| `NPU_SDK_DEFAULT_CACHE_OPS` | `ON` | 规划中 | 启用默认 Cortex-M85 CMSIS D-Cache 维护实现 |
| `NPU_SDK_ENABLE_RAW` | `ON` | 规划中 | 构建纯 C11 Raw Runtime（`NpuSdk::RuntimeRaw`） |
| `NPU_SDK_ENABLE_TFLM` | `OFF` | 规划中 | 构建可选 TFLM 适配层（需配合外部 TFLM 路径/库） |
| `NPU_SDK_ENABLE_EXECUTORCH` | `OFF` | 规划中 | 构建可选 ExecuTorch 适配层（需配合外部 ExecuTorch 路径/库） |

### 交叉编译最小核心库（Cortex-M85 / arm-none-eabi-gcc）

```bash
# 独立构建（默认使用 dependencies/cmsis-6）
cmake -B build/driver-m85 \
  -DCMAKE_SYSTEM_NAME=Generic \
  -DCMAKE_C_COMPILER=arm-none-eabi-gcc \
  -DCMAKE_C_FLAGS="-mcpu=cortex-m85 -mthumb"

cmake --build build/driver-m85
```

在业务固件工程（如 Cortex-M85 CPU SDK）中集成时，建议显式传入 CPU SDK 自身的 `CMSIS_PATH`：

```cmake
set(CMSIS_PATH "${CPU_SDK_CMSIS_DIR}" CACHE PATH "" FORCE)
add_subdirectory(ethos-u85-npu-sdk)

# 仅使用硬件底座（例如对接已有 MLEK/TFLM/ExecuTorch 工程）
target_link_libraries(your_firmware PRIVATE NpuSdk::Device)

# 或按需链接对应运行时
# target_link_libraries(your_firmware PRIVATE NpuSdk::RuntimeRaw)
# target_link_libraries(your_firmware PRIVATE NpuSdk::RuntimeTflm)
# target_link_libraries(your_firmware PRIVATE NpuSdk::RuntimePte)
```

---

## 8. 离线编译与分层测试验证

1. **Bring-up 最小通路验证（Raw）**：
   - 使用 Vela 指定 `--accelerator-config ethos-u85-512`、`--output-format raw` 编译 [tests/vectors/int8_add/add.json](tests/vectors/int8_add/add.json) 对应的 `.tflite`，生成 `*_vela.npz`。
   - 通过 `tools/vela_npz_to_c.py` 打包为 32 字节对齐的 `model_int8_add.h/.c`。
   - 在目标 FPGA 上运行 `npu_sdk_init` + `npu_session_run`，与 [tests/vectors/int8_add/golden.json](tests/vectors/int8_add/golden.json) 逐元素比对，排除框架干扰确认硬件与驱动通路正常。
2. **Host 侧单元测试（规划）**：
   - 通过 Mock `ethos-u-core-driver` 验证对齐切片、容量边界、Single Arena / Dedicated SRAM 模式检查与状态机防重入。
3. **框架集成回归（规划）**：
   - 在硬件通路验证通过后，按需启用 `NPU_SDK_ENABLE_TFLM` / `NPU_SDK_ENABLE_EXECUTORCH`，对既有 `.tflite` / `.pte` 模型进行端到端验收。

---

## 9. 当前进度与开发路线

- [x] 固定 `ethos-u-core-driver` 与 `CMSIS_6` 依赖子模块
- [x] 记录 FPGA 平台暂定配置（[platform/fpga/npu_platform.h](platform/fpga/npu_platform.h)）
- [x] 配置 CMake 构建 `ethos-u85-512` 静态库（`NpuSdk::Driver` / `NpuSdk::Device`）
- [x] 实现最小设备初始化与 512 MAC 硬件校验（`npu_sdk_init`）
- [x] 准备最小 INT8 `ADD` Bring-up 测试向量（[tests/vectors/int8_add/](tests/vectors/int8_add/)）
- [ ] **Phase 1（Layer 1 硬件底座完备）**：补齐 `deinit` / `reset` / `get_info` / `irq_handler` / `fast_memory` / `status_to_str`、默认 Cortex-M85 CMSIS D-Cache 维护及基础 PMU 周期统计
- [ ] **Phase 2（Raw Runtime + FPGA Bring-up）**：实现 `NpuSdk::RuntimeRaw`、`tools/vela_npz_to_c.py` 与 Host 单元测试，跑通 `int8_add` 端到端 FPGA 验证
- [ ] **Phase 3（可选框架适配层）**：按需补齐 `NPU_SDK_ENABLE_TFLM`（`.tflite`）与 `NPU_SDK_ENABLE_EXECUTORCH`（`.pte`）可选适配模块
