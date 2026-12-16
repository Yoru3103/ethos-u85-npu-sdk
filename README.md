# MC Runtime SDK · MH1923 / Ethos-U85-512

本仓库负责构建 Cortex-M85 上的推理库。Keil 应用负责采集、前后处理和最终固件链接，MH1923 BSP 负责板级资源。首个目标是在 `NPU_TFLMTest` 上运行 Tiny CNN，再验证 QRCode 的三种 Vela 内存模式。

![MC Runtime SDK 架构](docs/architecture.svg)

## 1. 接口与交付边界

| 层 | 职责 | 当前状态 |
|---|---|---|
| Keil Application | Camera、Resize、Quantize、Decode、NMS、测试向量及业务流程 | 保留在 MH1923-dev |
| [mc_runtime.h](include/mc_runtime.h) | 面向应用的 C 接口，隐藏框架类型 | 已安装，当前仅实现 `mc_rt_init()` |
| TFLM | Interpreter、Allocator、Ethos-U Kernel | `mc_tflm.lib` 提供框架，`mc_runtime_tflm.lib` 封装模型初始化 |
| ExecuTorch | PTE、Method、Arena | 规划 |
| Vela RAW | COP、BASEP、输入输出描述 | 规划，已有驱动 COP 解析能力 |
| [设备管理](include/npu_sdk.h) | 注册驱动、检查 512 MAC、Reset、IRQ 转发、PMU | `npu_sdk.lib` |
| Arm Ethos-U Core Driver | 命令解析、提交、等待、设备访问 | `ethosu_core_driver.lib` |
| [MH1923 Port](platform/mh1923/mh1923_npu.c) | 复用 ModuleTest 的 RCC、IRQ0、Cache、信号量和启动环境 | 参考源码由 Keil 编译，尚待上板 |

每份固件选择一个推理后端，共用一个 Core Driver 实例。先支持单模型、前台同步调用。模型与 Arena 由应用持有，整个会话期间保持地址有效。BSP 负责注册独立 Fast Memory，不能在 Runtime 中重复初始化硬件。

计划调用顺序为 `mh1923_npu_init → mc_rt_init → mc_rt_get_input → 前处理 → mc_rt_run → mc_rt_get_output → 后处理 → mc_rt_deinit → mh1923_npu_deinit`。推理循环每帧重新获取 Tensor 视图，按索引读取所有输出。推理失败时不要消费上一次的输出。TFLM 的 `kernels/ethos_u/ethosu.cc` 自行 reserve / invoke / release，应用不得预先独占驱动。

## 2. 准备依赖

在 Ubuntu WSL 中进入本仓库。Git 子模块固定依赖版本，使用仓库中记录的提交，避免直接跟踪上游最新分支。

```bash
cd /home/xx/ethos-u85-npu-sdk
git submodule update --init
git submodule status
```

构建四个静态库只需本仓库、以下子模块和 Windows 编译工具，无需 MH1923-dev、设备头文件或应用启动代码。第 4 节的可选固件验证才需要本地 Keil 应用工程。参考端口随包交付源码，由应用编译。

| 依赖 | Git 提交 |
|---|---|
| Ethos-U Core Driver | `fe89c4a`，含 `ethosu_driver_cop.c` |
| tflite-micro | `90b983c2` |
| FlatBuffers | `18724097` |
| gemmlowp | `719139ce` |
| ruy | `d3712831` |

## 3. 使用 Keil 的 ArmClang 6.19 构建

在 Windows PowerShell 中使用 CMake 3.21 以上和 Ninja。以下路径对应本机，其他电脑请调整。源码放在 WSL，构建和安装目录位于 Windows 本地磁盘。工具链会拒绝非 6.19 的 ArmClang。变更编译器后请选用新的构建目录。

```powershell
$sdk = '\\wsl.localhost\Ubuntu-24.04\home\xx\ethos-u85-npu-sdk'
$bin = 'D:/Program Files/Keil_v5/ARM/ARMCLANG/bin'
$root = "$env:LOCALAPPDATA\ethos-u85-npu-sdk"
$b = "$root\build\keil-independent"
$pkg = "$root\install"
$env:Path = "$root\tools\bin;$bin;$env:Path"

# 仅在 ninja 不可用时安装到本地工具目录
if (-not (Get-Command ninja -ErrorAction SilentlyContinue)) {
    py -3 -m pip install --target "$root\tools" --no-deps ninja
}

armclang --version
ninja --version
cmake -S $sdk -B $b -G Ninja `
    --toolchain "$sdk/cmake/toolchains/keil-m85.cmake" `
    "-DKEIL_BIN=$bin" `
    "-DCMAKE_INSTALL_PREFIX=$pkg" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build $b --parallel 4
cmake --install $b
armar -t "$pkg/lib/mc_tflm.lib"
```

每步成功后再进行下一步。只构建设备和驱动时，可在另一个构建、安装目录配置 `-DNPU_SDK_BUILD_TFLM=OFF`。切换配置时避免沿用旧安装目录中的库。

[工具链](cmake/toolchains/keil-m85.cmake) 对齐 `NPU_TFLMTest` 的 Cortex-M85、Thumb、硬浮点、MVE FP、短枚举和 2 字节 wchar_t。TFLM 使用 C++17、关闭 RTTI 和异常。应用使用 Arm 标准运行库，关闭 MicroLIB。最终链接由 Keil 的 ArmLink 6.19 和应用 SCT 完成。

[构建配置](CMakeLists.txt) 固定 U85-512。[MH1923 目标参数](cmake/targets/mh1923-u85-512.cmake) 在 SDK 内设置 B42 片内 SRAM 路由、超时、日志和 Cache Hook 策略。QCONFIG 和 REGIONCFG 0–7 均为 0，SRAM 最大并发读写分别为 64 和 32。推理等待参数为 3000，当前 ModuleTest 信号量按毫秒解释。Keil 改宏不会改变已经编译的驱动，修改这些参数后要重建库。

[34 个 TFLM 源文件](cmake/tflm.cmake) 以 `NPU_TFLMTest` 的 8 个 TFLM Group 为基础，保留实际 Ethos-U Kernel，计时文件改为平台无关的 `tensorflow/lite/micro/micro_time.cc`。未启用 `TF_LITE_USE_CTIME`，TFLM 内部时间接口返回 0，库不初始化或清零 DWT。归档里有两个 `kernel_util.o`，分别来自 `lite/kernels` 与 `lite/micro/kernels`，不要解包到同一目录再打包。

```text
install/
├── include/       mc_runtime.h、npu_sdk.h、Core Driver 头文件及 ethosu_interface_u85.h
├── lib/           npu_sdk.lib、ethosu_core_driver.lib、mc_tflm.lib、mc_runtime_tflm.lib
├── port/mh1923/   mh1923_npu.c、mh1923_npu.h
└── licenses/      各第三方库许可
```

### 检查构建独立性

使用新的构建目录，检查编译命令和 Ninja 记录的实际头文件依赖。命令正常完成且没有命中板级路径时，构建不再引用 MH1923-dev。参考端口和链接测试保留在库编译范围之外。

```powershell
$board = 'MH1923[-_]dev|mh1923\.h|mhscpu_|system_mh1923\.h|CMSIS_DEVICE_ARM_CORTEX_M_XX_HEADER_FILE'
Select-String -Path "$b/compile_commands.json","$b/build.ninja","$b/CMakeCache.txt" -Pattern $board
ninja -C $b -t deps | Select-String -Pattern $board
```

## 4. 可选的 Keil 应用集成与验证

### 在临时目录验证

先按下方 µVision 配置构建一次 MH1923-dev 的 `NPU_TFLMTest`，保留 `Build/NPU_TFLMTest/Objects`。在第 3 节的 PowerShell 会话中执行以下命令。脚本复制到本地执行，避免把 WSL 网络路径作为脚本入口。

```powershell
$dev = 'D:/work/MH1923-dev'
Copy-Item -LiteralPath "$sdk/tests/keil/check-link.ps1" -Destination "$b/check-link.ps1"
& "$b/check-link.ps1" -SdkRoot $sdk -DevRoot $dev -Package $pkg -KeilBin $bin
```

[检查脚本](tests/keil/check-link.ps1) 复用 Keil 的应用入口、Tiny CNN 模型、启动文件和 BSP 对象。它重新编译参考端口和 [链接检查入口](tests/keil/link_check.cpp)，使用四个安装库和原始 `Config/tflm.sct` 生成临时 AXF 及 Map。检查以下项目。

- 向量表位于 `0x24080000`，Tiny CNN Arena 从 `0x240C0000` 开始，容量 32 KiB。
- `NPU_IRQHandler` 来自参考端口，SysTick 和等待函数来自 `npu_semaphore.o`，Cache 函数来自 `npu_cache.o`。
- 实际链接了 `mc_rt_init`、`Register_ETHOSU`、`AllocateTensors`、`Invoke`、设备初始化与 `ethosu_invoke_v3`。

链接检查入口不会被调用。此 AXF 仅用于静态检查，不能据此判定硬件、模型初始化或推理成功。更换 main 或内存布局后按实际工程调整检查条件。

### 在 µVision 中构建

在 MH1923-dev 根目录运行 `.\Scripts\Build-NpuRuntime.ps1`，它会构建 SDK、额外导出 `install/obj/mc_runtime_tflm.o` 并将应用包部署到 `Libraries/MC_Runtime/`。也可以直接将预编译包放在该目录。打开 `NPU_ModuleTest.uvprojx`，选择 `NPU_TFLMTest`，核对以下配置。

1. 保留 `tflm_main.cpp`、启动文件、UART 重定向、`Config/tflm.sct`、`Port/npu_hw.c`、`Port/npu_semaphore.c` 和 `Port/npu_cache.c`。SysTick 必须能由裸机信号量独占。
2. 当前 Target 关闭 `EthosU_Core`，移除 `TFLM_*` 第三方源码组，编译 `TestData/TinyCNN/tiny_model_data.cc`。不要同时编译 `npu_driver_backend.c` 或其他 NPU IRQ 实现。
3. 加入安装目录中四个 `.lib` 和 `port/mh1923/mh1923_npu.c`。将安装包的 `include`、`port/mh1923` 放在 Include Paths 前面，避免使用另一份驱动头。保留 `-include global-config.h`、`TEST_TFLM`、`ETHOSU85` 及原工程的架构宏。
4. 应用入口使用 C++17，通过 `mc_runtime.h` 加载模型，无需 TFLM 的头文件目录和编译宏。`mc_runtime_tflm.lib` 已包含 `mc_runtime_tflm.o`，无需再次加入该对象。
5. Rebuild All，检查 Map 中的中断、信号量及 Cache 符号。首次上板前复核当前 BIT、寄存器地址和 SRAM 布局。不要同时链接两套 startup 或 Core Driver。

参考端口读取 ModuleTest 的 `TEST_NPU_BASE`（当前 B42 工程为 `0x59000000`）和设备头的 `NPU_IRQn`（IRQ0，异常号 16）。`platform/fpga/npu_platform.h` 属于早期其他平台原型，MH1923 不使用其中的地址和 IRQ。板级初始化完成后调用 `mh1923_npu_init(NULL, 0)`，检查返回值。没有在途任务且模型释放后再调用 `mh1923_npu_deinit()`。

### 推理计时由应用负责

在 MH1923 BSP 中一次性启用 DWT 周期计数器，先验证计数器可访问且持续递增。避免与调试器或其他组件重复清零计数器。完成模型初始化和预热后，再包围一次同步推理调用。当前可用 `interpreter.Invoke()`，后续可替换成 `mc_rt_run(ctx)`。前处理、后处理、串口打印放在计时区间外。

```cpp
const uint32_t start = DWT->CYCCNT;
const TfLiteStatus status = interpreter.Invoke();
const uint32_t cycles = DWT->CYCCNT - start;
```

只统计推理成功的样本。32 位无符号差值要求区间短于 2^32 个计数。记录的是调用期间 DWT 累计的处理器周期，包含中断和等待期间仍在计数的部分。ModuleTest 使用 WFE 等待 NPU，休眠时计数是否连续需按 BIT 确认。测完整延迟时请交叉使用已验证在休眠中持续运行的独立定时器，测 NPU 周期时使用 U85 PMU。信号量已占用 SysTick。

## 5. 从 Tiny CNN 到 QRCode

| 编译模式 | 模型和命令流 | Tensor Arena | 独立 Fast Memory |
|---|---|---|---|
| Sram_Only | 片内 SRAM | 片内 SRAM | 无 |
| Shared_Sram | 可映射 Flash 或 PSRAM | 片内 SRAM | 无 |
| Dedicated_Sram | 可映射 Flash 或 PSRAM | 可写 PSRAM | 片内 SRAM |

每个模式使用对应 Vela 产物。外部模型同时要求 CPU 解析、NPU 取指和权重读取可达。BSP 负责 XEMC/XFMC、MPU 和物理地址，SDK 负责检查缓冲区并让框架规划 Arena。当前构建固定片内 SRAM 路由，外存部署还需验证总线属性及通路。

1. 在 SDK 内手写 TFLM 后端，先用完整 Tiny CNN Vela FlatBuffer 注册 `AddEthosU()` 并执行 `AllocateTensors()`。核对 INT8 输入 256 B、输出 1024 B 和实际 Arena 用量。验证完成前不要把接口草案当成可链接库。
2. 上板验证 IRQ0、Cache 交接及 A/B/A 输出。现有 ModuleTest Cache Hook 要求每个非空基址按 32 B 对齐。当前 Tiny 权重在模型内偏移 `0x370`，仅对齐模型首地址仍可能触发断言。先解决 Cache Line 所有权和非整行维护，保留断言和比较标准。
3. QRCode 先验收 Sram_Only，再验证 Shared_Sram 和 Dedicated_Sram 的实际物理布局。四路输出分别为 19680、4920、1230、630 B，共 26460 B。逐路比较固定参考数据，记录 BIT、内存区域、IRQ 和不匹配字节数。全片内验证不能代替外存验证。
4. 再按实际模型需求增加 ExecuTorch 或 Vela RAW 后端。当前没有这些后端的构建开关或交付库。

## 6. 主机回归

以下命令在 WSL 的仓库根目录运行。测试程序使用模拟驱动，覆盖设备生命周期、参数、MAC 校验、IRQ 转发和 PMU 等 15 个用例。

```bash
cmake -S . -B build/host -DNPU_SDK_BUILD_DRIVER=OFF -DNPU_SDK_BUILD_TESTS=ON
cmake --build build/host --parallel 4
ctest --test-dir build/host --output-on-failure
```

GNU 裸机交叉构建仅用于设备库回归，使用独立构建目录，Keil 应用使用第 3 节生成的库。

```bash
cmake -S . -B build/gcc-m85 -DCMAKE_SYSTEM_NAME=Generic \
  -DCMAKE_C_COMPILER=arm-none-eabi-gcc -DCMAKE_C_FLAGS="-mcpu=cortex-m85 -mthumb"
cmake --build build/gcc-m85 --parallel 4
```
