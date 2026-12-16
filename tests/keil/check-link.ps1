param(
    [Parameter(Mandatory)][string]$DevRoot,
    [Parameter(Mandatory)][string]$Package,
    [string]$SdkRoot = (Split-Path (Split-Path $PSScriptRoot)),
    [string]$KeilBin = "D:/Program Files/Keil_v5/ARM/ARMCLANG/bin"
)
$ErrorActionPreference = "Stop"
$sdk = $SdkRoot
$mod = "$DevRoot/ModuleTest/NPU/NPU_ModuleTest"
$obj = "$mod/Project/MDK5/Build/NPU_TFLMTest/Objects"
$out = Join-Path $env:TEMP ("u85-link-" + [guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $out | Out-Null
Write-Host "Link check output: $out"

$flags = @("--target=arm-arm-none-eabi", "-mcpu=cortex-m85", "-mthumb", "-mfloat-abi=hard",
    "-fshort-enums", "-fshort-wchar", "-ffunction-sections", "-O2", "-DTEST_TFLM",
    "-include", "global-config.h", "-I$mod/Config", "-I$mod/Port", "-I$Package/include",
    "-I$Package/port/mh1923", "-I$DevRoot/Libraries/Device/Megahunt/MH1923/Include",
    "-I$DevRoot/Libraries/CMSIS/Core/6.4.0/Include", "-I$DevRoot/Libraries/MHSCPU_Driver/inc")
& "$KeilBin/armclang.exe" @flags -std=c11 -c "$Package/port/mh1923/mh1923_npu.c" -o "$out/mh1923_npu.o"
if ($LASTEXITCODE) { throw "Port compile failed" }

$cpp = @("-std=c++17", "-fno-rtti", "-fno-exceptions", "-fno-threadsafe-statics",
    "-DTF_LITE_STATIC_MEMORY", "-DFLATBUFFERS_LOCALE_INDEPENDENT=0", "-I$sdk/include",
    "-I$sdk/dependencies/tflite-micro", "-I$sdk/dependencies/flatbuffers/include",
    "-I$sdk/dependencies/gemmlowp", "-I$sdk/dependencies/ruy")
& "$KeilBin/armclang.exe" @flags @cpp -c "$sdk/tests/keil/link_check.cpp" -o "$out/link_check.o"
if ($LASTEXITCODE) { throw "TFLM compile failed" }

# Only use the existing Keil application and BSP, excluding driver and TFLM objects.
$objects = @("tflm_main","tiny_model_data","npu_cache","npu_semaphore","npu_hw","retargetio","serialport",
    "startup_mh1923","system_mh1923","mhscpu_gpio","mhscpu_sysctrl","mhscpu_uart","peripheral") |
    ForEach-Object { "$obj/$_.o" }
& "$KeilBin/armlink.exe" --cpu=Cortex-M85 --fpu=FPv5_D16 --strict --scatter "$mod/Config/tflm.sct" `
    --map --symbols --list "$out/check.map" --keep="link_check.o(*)" -o "$out/check.axf" `
    @objects "$out/mh1923_npu.o" "$out/link_check.o" "$Package/lib/mc_runtime_tflm.lib" "$Package/lib/mc_tflm.lib" `
    "$Package/lib/npu_sdk.lib" "$Package/lib/ethosu_core_driver.lib"
if ($LASTEXITCODE) { throw "armlink failed" }
$map = Get-Content "$out/check.map" -Raw
$expected = @{
    "NPU_IRQHandler" = "mh1923_npu.o"
    "SysTick_Handler" = "npu_semaphore.o"
    "ethosu_semaphore_take" = "npu_semaphore.o"
    "ethosu_flush_dcache" = "npu_cache.o"
    "ethosu_invalidate_dcache" = "npu_cache.o"
    "ethosu_invoke_v3" = "ethosu_driver.o"
    "mc_rt_init" = "mc_runtime_tflm.o"
    "npu_sdk_init" = "npu_sdk.o"
    "tflite::Register_ETHOSU()" = "ethosu.o"
    "tflite::MicroInterpreter::AllocateTensors()" = "micro_interpreter.o"
    "tflite::MicroInterpreter::Invoke()" = "micro_interpreter.o"
}
foreach ($symbol in $expected.Keys) {
    $pattern = '(?m)^\s*' + [regex]::Escape($symbol) + '\s+0x\w+\s+Thumb Code\s+\d+\s+' +
               [regex]::Escape($expected[$symbol]) + '\('
    if ($map -notmatch $pattern) { throw "Missing or unexpected implementation of $symbol" }
}
if ($map -notmatch '(?m)^\s*__Vectors\s+0x24080000\s' -or
    $map -notmatch 'Execution Region TFLM_ARENA \(Base: 0x240c0000, Size: 0x00008000,') {
    throw "Unexpected vector or Tiny CNN arena placement"
}
Write-Host "PASS: Keil link, library symbols, IRQ, cache, semaphore and Tiny CNN layout."
