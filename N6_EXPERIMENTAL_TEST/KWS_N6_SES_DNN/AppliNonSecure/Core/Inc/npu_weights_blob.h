/* npu_weights_blob.h
 * NPU weight image for kws_tcresnet_direct_int8, generated from
 * network_atonbuf.AXISRAM5.raw (37776 bytes).
 *
 * ROOT-CAUSE FIX: the X-CUBE-AI Neural-ART build expects the NPU weights to
 * already be present in AXISRAM5 at 0x342E0000, but nothing in the standalone
 * firmware ever placed them there (the validation flow loaded them via the
 * debugger). Without this, the NPU computes on uninitialised RAM.
 *
 * Call npu_weights_load() ONCE at startup, AFTER the AXISRAM5 clock is enabled
 * and the bank is woken from shutdown, and BEFORE any NPU inference.
 */
#ifndef NPU_WEIGHTS_BLOB_H
#define NPU_WEIGHTS_BLOB_H

#include <stdint.h>

#define NPU_WEIGHTS_BLOB_ADDR  0x342E0000UL   /* AXISRAM5 / npuRAM5 base */
#define NPU_WEIGHTS_BLOB_SIZE  37776U

extern const uint8_t npu_weights_blob[NPU_WEIGHTS_BLOB_SIZE];

/* Copies the weight image into AXISRAM5 and issues a DSB. */
void npu_weights_load(void);

#endif /* NPU_WEIGHTS_BLOB_H */
