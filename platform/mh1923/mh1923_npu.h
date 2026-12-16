#ifndef MH1923_NPU_PORT_H
#define MH1923_NPU_PORT_H

#include "npu_sdk.h"

#ifdef __cplusplus
extern "C" {
#endif

/* NPU_TFLMTest only. One foreground caller. Keep fast memory valid until deinit.
 * Call after BSP startup, with no other device owner or active job. */
enum npu_sdk_status mh1923_npu_init(void *fast_memory, size_t fast_bytes);
void mh1923_npu_deinit(void);

#ifdef __cplusplus
}
#endif
#endif
