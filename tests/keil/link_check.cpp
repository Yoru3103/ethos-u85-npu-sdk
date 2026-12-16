// Link-only references. This function is retained by armlink, never called.
#include "mc_runtime.h"
#include "mh1923_npu.h"
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"

extern "C" int sdk_link_check(tflite::MicroInterpreter *interpreter)
{
    tflite::MicroMutableOpResolver<1> resolver;
    return mh1923_npu_init(nullptr, 0) == NPU_SDK_OK &&
           resolver.AddEthosU() == kTfLiteOk &&
           interpreter->AllocateTensors() == kTfLiteOk &&
           interpreter->Invoke() == kTfLiteOk;
}
