#ifndef SENSOR_COEFFS_H
#define SENSOR_COEFFS_H

#include <stdint.h>

/* Ported from KWS_Deploy (STM32H7) — WISDM aktivite tanıma için sabit
   normalize + quant parametreleri. wisdm_cnn1d_int8.tflite +
   wisdm_mlp_int8.tflite aynı pre-process pipeline'ı kullanır (input shape
   farklı: CNN1D [1,200,3], MLP [1,600] flat).

   Quant değerleri H7 reference notebook'tan + tflite Interpreter ile
   2026-05-29 N6 oturumunda doğrulandı:
     IN_SCALE = 0.093723163, IN_ZP = 29
     OUT_SCALE = 0.003906250, OUT_ZP = -128 */

#define WISDM_WINDOW_SIZE   200
#define WISDM_NUM_AXES      3
#define WISDM_NUM_SAMPLES   (WISDM_WINDOW_SIZE * WISDM_NUM_AXES)  /* 600 */
#define WISDM_NUM_CLASSES   6
#define WISDM_SAMPLE_RATE_HZ 20
#define WISDM_SAMPLE_PERIOD_MS 50

/* StandardScaler (KWS_Deploy/Core/Src/main.c DATASET_WISDM bloğu) */
#define W_ACCEL_MEAN_X       2.8381285571374915f
#define W_ACCEL_MEAN_Y      -4.17239877147916f
#define W_ACCEL_MEAN_Z       2.060123448457464f
#define W_ACCEL_STD_X        7.138537934229058f
#define W_ACCEL_STD_Y        5.919504880408157f
#define W_ACCEL_STD_Z        5.471002000751718f

/* tflite Interpreter (2026-05-29 doğrulandı) */
#define W_INPUT_SCALE        0.093723163f
#define W_INPUT_ZP           29
#define W_OUTPUT_SCALE       0.003906250f    /* = 1/256 */
#define W_OUTPUT_ZP         (-128)

/* WISDM 6 aktivite (training label order, KWS_Deploy ile birebir) */
static const char * const WISDM_LABELS[WISDM_NUM_CLASSES] = {
  "Yurume  ",  /* 0 = A */
  "Kosma   ",  /* 1 = B */
  "Merdiven",  /* 2 = C */
  "Oturma  ",  /* 3 = D */
  "Ayakta  ",  /* 4 = E */
  "Yazma   "   /* 5 = F */
};

#define CLAMP_INT8(x) ((int8_t)(((x) > 127) ? 127 : (((x) < -128) ? -128 : (x))))

/* StandardScaler + quant, axis 0/1/2 → mean/std lookup */
static inline int8_t wisdm_quant_axis(float v_ms2, int axis)
{
  float mean, std;
  switch (axis) {
    case 0: mean = W_ACCEL_MEAN_X; std = W_ACCEL_STD_X; break;
    case 1: mean = W_ACCEL_MEAN_Y; std = W_ACCEL_STD_Y; break;
    default: mean = W_ACCEL_MEAN_Z; std = W_ACCEL_STD_Z; break;
  }
  float norm = (v_ms2 - mean) / std;
  float q = norm / W_INPUT_SCALE + (float)W_INPUT_ZP;
  int qi = (int)(q >= 0.0f ? q + 0.5f : q - 0.5f);
  return CLAMP_INT8(qi);
}

static inline uint32_t int8_to_pct(int8_t val)
{
  return (uint32_t)(((int32_t)val + 128) * 100 / 256);
}

#endif /* SENSOR_COEFFS_H */
