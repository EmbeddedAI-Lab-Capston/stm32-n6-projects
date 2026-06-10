#ifndef NPU_WEIGHTS_BLOB_AXISRAM5_H
#define NPU_WEIGHTS_BLOB_AXISRAM5_H
#include <stdint.h>
#define NPU_WEIGHTS_AXISRAM5_BASE   0x342E0000UL
#define NPU_WEIGHTS_AXISRAM5_SIZE   261745U
extern const uint8_t npu_weights_axisram5[NPU_WEIGHTS_AXISRAM5_SIZE];
void npu_weights_axisram5_load(void);
#endif
