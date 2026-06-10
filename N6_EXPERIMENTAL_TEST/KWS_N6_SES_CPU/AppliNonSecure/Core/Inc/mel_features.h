#pragma once
#include <stdint.h>

#define MEL_N_FRAMES  101
#define MEL_N_MELS    40

typedef enum {
    MEL_MODEL_DSCNN    = 0,
    MEL_MODEL_DNN      = 1,
    MEL_MODEL_TCRESNET = 2,
} MelModel;

/* Call once at startup before starting DMA. model selects INT8 quant params. */
void mel_features_init(MelModel model);

/*
 * Feed one DMA half-buffer (PCM_HALF_INT32 = 3200 int32 values, L+R interleaved
 * at 32 kHz).  DCache must be invalidated by the caller before this is called
 * (process_half() in main.c already does this).
 *
 * Returns 1 when a full 1-second window has been processed and the INT8
 * feature tensor is ready; returns 0 otherwise.
 */
int  mel_features_push(const int32_t *dma_half, uint32_t n_int32);

/* Copy the last computed feature tensor.  Valid only after push() == 1. */
void mel_features_get(int8_t out[MEL_N_FRAMES][MEL_N_MELS]);

/* DWT cycle count of the last compute_mel() call.  Valid after push() == 1. */
uint32_t mel_features_last_preproc_cycles(void);
