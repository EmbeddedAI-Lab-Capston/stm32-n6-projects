#ifndef NPU_WEIGHTS_BLOB_AXISRAM6_H
#define NPU_WEIGHTS_BLOB_AXISRAM6_H
#include <stdint.h>
#define NPU_WEIGHTS_AXISRAM6_BASE   0x34350000UL
#define NPU_WEIGHTS_AXISRAM6_SIZE   35744U
extern const uint8_t npu_weights_axisram6[NPU_WEIGHTS_AXISRAM6_SIZE];
void npu_weights_axisram6_load(void);
#endif
