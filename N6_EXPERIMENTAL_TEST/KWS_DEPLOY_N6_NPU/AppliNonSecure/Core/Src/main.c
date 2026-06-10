/* KWS_DEPLOY_N6_NPU — MPU6050 + 2 WISDM (CNN1D + MLP) INT8 NPU benchmark
 * Template: KWS_BASINC_N6_NPU (TZ chain + STAI runtime + dual-bus I2C + STAI scratch fix)
 * H7 equivalent: KWS_Deploy (DATASET_WISDM bloğu)
 *
 * Window: 200 sample × 3 eksen accel (X/Y/Z) × 20 Hz = 10 sn → 600 byte int8 input.
 * Output: 6 sınıf (Yurume/Kosma/Merdiven/Oturma/Ayakta/Yazma).
 *
 * ACTIVE_MODEL build-time switch: 0=wisdm_cnn1d (shape [1,200,3]), 1=wisdm_mlp ([1,600] flat).
 * Aynı 600 byte int8 buffer her ikisi için input — NPU runtime layout internal'da çözer.
 *
 * APP_MODE switch:
 *   TEST       : 6 sentetik test vector (wisdm_test_vectors.h, Python TFlite ref)
 *   DEEP_TEST  : input visibility precheck + 6 vector × 3 tekrar
 *   BENCHMARK  : n=20 inference, mean/std/min/max + CSV satırı
 *   IRL        : MPU6050 sürekli okuma, 50 ms periyod, sliding window full → inference
 *
 * Sensor yoksa: dual-bus scan log, IRL fallback olarak sentetik vec0 ile loop.
 */

#include "main.h"
#include "app_x-cube-ai.h"

/* USER CODE BEGIN Includes */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

#include "mpu6050.h"
#include "sensor_coeffs.h"
#include "stai.h"
#include "stai_network.h"
#include "npu_cache.h"
#include "mcu_cache.h"
#include "npu_weights_blob_axisram5.h"
#include "wisdm_test_vectors.h"   /* AUTO: verify_wisdm_vectors.py */
/* USER CODE END Includes */

/* === ACTIVE_MODEL / APP_MODE compile-time switches === */
#define MODEL_WISDM_CNN1D  0
#define MODEL_WISDM_MLP    1

#ifndef ACTIVE_MODEL
#define ACTIVE_MODEL  MODEL_WISDM_CNN1D
#endif

#define APP_MODE_TEST       0
#define APP_MODE_BENCHMARK  1
#define APP_MODE_DEEP_TEST  2
#define APP_MODE_IRL        3
#ifndef APP_MODE
#define APP_MODE  APP_MODE_BENCHMARK   /* BENCHMARK önce (warmup), sonra TEST (NORMAL+TRANSPOSED) */
#endif

#define BENCH_N  20U
#define BENCH_BOARD "STM32N657X0"

#if ACTIVE_MODEL == MODEL_WISDM_CNN1D
  #define BENCH_MODEL   "wisdm_cnn1d_int8"
  #define BENCH_ARCH    "CNN1D"
#elif ACTIVE_MODEL == MODEL_WISDM_MLP
  #define BENCH_MODEL   "wisdm_mlp_int8"
  #define BENCH_ARCH    "MLP"
#else
  #error "ACTIVE_MODEL invalid"
#endif
#define BENCH_DATASET "WISDM"

/* HAL handles */
CACHEAXI_HandleTypeDef hcacheaxi;
UART_HandleTypeDef     hlpuart1;
I2C_HandleTypeDef      hi2c1;
I2C_HandleTypeDef      hi2c2;

/* STAI runtime */
STAI_NETWORK_CONTEXT_DECLARE(stai_net_ctx, STAI_NETWORK_CONTEXT_SIZE)
static stai_network      *s_net = (stai_network *)stai_net_ctx;
static stai_ptr           s_inputs[STAI_NETWORK_IN_NUM];
static stai_ptr           s_outputs[STAI_NETWORK_OUT_NUM];
static stai_network_info  s_info;

/* === STAI scratch fix (KWS_BASINC anomaly_cnn ile aynı offset)
   network.c grep: input @ 0x34270000+528 = 0x34270210
                   output @ 0x34270000+512 = 0x34270200
   Her iki model (cnn1d + mlp) için identik (atonn output). */
#define NPU_REAL_IN_ADDR    0x34270210UL
#define NPU_REAL_OUT_ADDR   0x34270200UL

/* Sliding window (200 sample × 3 axes int8) */
static int8_t input_window[WISDM_NUM_SAMPLES] __attribute__((aligned(32)));
static uint16_t window_index = 0;

static uint32_t last_infer_cy = 0;
static I2C_HandleTypeDef *g_imu_bus = NULL;
static uint8_t            g_imu_addr = 0;

/* Forward decls */
void uart_print(const char *fmt, ...);
static int  fmt_float(char *out, int sz, float v, int decimals);
static void MX_GPIO_Init(void);
static void MX_LPUART1_UART_Init(void);
static void MX_I2C1_Init(void);
static void MX_I2C2_Init(void);
static void MX_CACHEAXI_Init(void);
static void npu_runtime_init(void);
static stai_return_code run_inference(const int8_t *in600, int8_t out_classes[WISDM_NUM_CLASSES]);
static void run_app_test(void);
static void run_app_deep_test(void);
static void run_app_benchmark(void);
static void run_app_irl(void);
static int argmax_int8(const int8_t *v, int n);

void uart_print(const char *fmt, ...)
{
  char buf[256];
  va_list ap; va_start(ap, fmt);
  int n = vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  if (n <= 0) return;
  if (n > (int)sizeof(buf)) n = sizeof(buf);
  HAL_UART_Transmit(&hlpuart1, (uint8_t *)buf, (uint16_t)n, 200);
}

static int fmt_float(char *out, int sz, float v, int decimals)
{
  if (sz < 2) return 0;
  int idx = 0;
  if (v < 0.0f) { out[idx++] = '-'; v = -v; }
  long long ip = (long long)v;
  float frac = v - (float)ip;
  char tmp[24]; int t = 0;
  if (ip == 0) { tmp[t++] = '0'; }
  else { while (ip > 0 && t < (int)sizeof(tmp)) { tmp[t++] = (char)('0' + ip % 10); ip /= 10; } }
  while (t > 0 && idx < sz - 1) out[idx++] = tmp[--t];
  if (decimals > 0 && idx < sz - 1) {
    out[idx++] = '.';
    for (int i = 0; i < decimals && idx < sz - 1; i++) {
      frac *= 10.0f;
      int d = (int)frac; if (d > 9) d = 9; if (d < 0) d = 0;
      out[idx++] = (char)('0' + d);
      frac -= d;
    }
  }
  out[idx] = '\0';
  return idx;
}

static int argmax_int8(const int8_t *v, int n)
{
  int8_t mx = v[0]; int mi = 0;
  for (int i = 1; i < n; i++) {
    if (v[i] > mx) { mx = v[i]; mi = i; }
  }
  return mi;
}

/* MPU6050 accel sample (m/s²) → 3 axes int8 quant */
static void quant_sample(const MPU6050_AccelSample *s, int8_t out[3])
{
  out[0] = wisdm_quant_axis(s->ax_ms2, 0);
  out[1] = wisdm_quant_axis(s->ay_ms2, 1);
  out[2] = wisdm_quant_axis(s->az_ms2, 2);
}

static void npu_runtime_init(void)
{
  npu_cache_enable();
  stai_return_code rc;
  rc = stai_runtime_init();
  uart_print("[STAI] runtime_init rc=%d\r\n", (int)rc);
  rc = stai_network_init(s_net);
  uart_print("[STAI] network_init rc=%d\r\n", (int)rc);
  stai_network_get_info(s_net, &s_info);
  uart_print("[STAI] n_in=%u n_out=%u in_bytes=%u out_bytes=%u\r\n",
             (unsigned)s_info.n_inputs, (unsigned)s_info.n_outputs,
             (unsigned)s_info.inputs[0].size_bytes,
             (unsigned)s_info.outputs[0].size_bytes);
  stai_size dummy;
  stai_network_get_inputs(s_net, s_inputs, &dummy);
  stai_network_get_outputs(s_net, s_outputs, &dummy);
  uart_print("[STAI-default-in]  in_ptr=%p out_ptr=%p (NOT USED — hardcoded NPU_REAL_IN=0x%08lx)\r\n",
             (void*)s_inputs[0], (void*)s_outputs[0], (unsigned long)NPU_REAL_IN_ADDR);

  HAL_NVIC_SetPriority(NPU0_IRQn, 5, 0); HAL_NVIC_EnableIRQ(NPU0_IRQn);
  HAL_NVIC_SetPriority(NPU1_IRQn, 5, 0); HAL_NVIC_EnableIRQ(NPU1_IRQn);
  HAL_NVIC_SetPriority(NPU2_IRQn, 5, 0); HAL_NVIC_EnableIRQ(NPU2_IRQn);
  HAL_NVIC_SetPriority(NPU3_IRQn, 5, 0); HAL_NVIC_EnableIRQ(NPU3_IRQn);
}

/* STAI scratch fix: hardcoded NPU_REAL_IN_ADDR + cache flush + run */
static stai_return_code run_inference(const int8_t *in600, int8_t out_classes[WISDM_NUM_CLASSES])
{
  volatile uint8_t *in_ptr  = (volatile uint8_t *)NPU_REAL_IN_ADDR;
  volatile uint8_t *out_ptr = (volatile uint8_t *)NPU_REAL_OUT_ADDR;
  uint32_t in_len  = (uint32_t)s_info.inputs[0].size_bytes;   /* expected 600 */
  uint32_t out_len = (uint32_t)s_info.outputs[0].size_bytes;  /* expected 6 */
  uint32_t copy    = (in_len < WISDM_NUM_SAMPLES) ? in_len : WISDM_NUM_SAMPLES;

  /* Direct volatile write — input adresine 600 byte */
  for (uint32_t i = 0; i < copy; i++) in_ptr[i] = (uint8_t)in600[i];

  /* Cache flush 32-byte aligned (output + input bölgesi tek range) */
  {
    uint32_t addr_min = ((uint32_t)out_ptr < (uint32_t)in_ptr) ? (uint32_t)out_ptr : (uint32_t)in_ptr;
    uint32_t addr_max = ((uint32_t)in_ptr + copy) > ((uint32_t)out_ptr + out_len)
                          ? ((uint32_t)in_ptr + copy) : ((uint32_t)out_ptr + out_len);
    uint32_t st = addr_min & ~31U;
    uint32_t en = (addr_max + 31U) & ~31U;
    mcu_cache_clean_range(st, en);
    npu_cache_clean_invalidate_range(st, en);
  }

  uint32_t t0 = DWT->CYCCNT;
  stai_return_code rc = stai_network_run(s_net, STAI_MODE_SYNC);
  last_infer_cy = DWT->CYCCNT - t0;

  npu_cache_invalidate();
  {
    uint32_t st = (uint32_t)out_ptr & ~31U;
    uint32_t en = ((uint32_t)out_ptr + out_len + 31U) & ~31U;
    mcu_cache_invalidate_range(st, en);
  }

  uint32_t n = (out_len < WISDM_NUM_CLASSES) ? out_len : WISDM_NUM_CLASSES;
  for (uint32_t i = 0; i < n; i++) out_classes[i] = (int8_t)out_ptr[i];
  for (uint32_t i = n; i < WISDM_NUM_CLASSES; i++) out_classes[i] = 0;
  return rc;
}

/* === Input layout transpose helper: REUSE input_window (already 600 byte global)
   Default (channels-last): bytes [s0_x, s0_y, s0_z, s1_x, s1_y, s1_z, ...]
   Transposed (channels-first): bytes [s0_x, s1_x, ..., s199_x, s0_y, ..., s199_y, s0_z, ..., s199_z] */
static void transpose_input_to_window(const int8_t in600[600])
{
  for (int s = 0; s < WISDM_WINDOW_SIZE; s++) {
    for (int a = 0; a < WISDM_NUM_AXES; a++) {
      input_window[a * WISDM_WINDOW_SIZE + s] = in600[s * WISDM_NUM_AXES + a];
    }
  }
}

/* === APP_MODE_TEST: 6 vec × NORMAL + TRANSPOSED input ile inference, compare === */
static void run_app_test(void)
{
  uart_print("\r\n=== APP_MODE_TEST  model=%s ===\r\n", BENCH_MODEL);
  uart_print("[DIAG] NPU_REAL_IN=0x%08lx NPU_REAL_OUT=0x%08lx\r\n",
             (unsigned long)NPU_REAL_IN_ADDR, (unsigned long)NPU_REAL_OUT_ADDR);
  uart_print("[DIAG] Python TFlite ref:\r\n");
  for (uint32_t k = 0; k < WISDM_NUM_TEST_VECTORS; k++) {
#if ACTIVE_MODEL == MODEL_WISDM_CNN1D
    const int8_t *py = wisdm_cnn1d_expected_out[k];
#else
    const int8_t *py = wisdm_mlp_expected_out[k];
#endif
    uart_print("[PY%lu] Py_out=[%4d,%4d,%4d,%4d,%4d,%4d] arg=%d\r\n",
               (unsigned long)k,
               (int)py[0], (int)py[1], (int)py[2], (int)py[3], (int)py[4], (int)py[5],
               (int)wisdm_test_expected_argmax[k]);
  }
  uart_print("---\r\n");

  /* === Test A: NORMAL input order (channels-last sample-first) === */
  uart_print("\r\n[TEST-A] NORMAL input order (channels-last):\r\n");
  int passA = 0;
  for (uint32_t k = 0; k < WISDM_NUM_TEST_VECTORS; k++) {
    int8_t out[WISDM_NUM_CLASSES];
    (void)run_inference(wisdm_test_inputs[k], out);
    int npu_arg = argmax_int8(out, WISDM_NUM_CLASSES);
    int py_arg  = (int)wisdm_test_expected_argmax[k];
    if (npu_arg == py_arg) passA++;
    uart_print("[A-T%lu] NPU=[%4d,%4d,%4d,%4d,%4d,%4d] arg=%d Py=%d %s\r\n",
               (unsigned long)k,
               (int)out[0], (int)out[1], (int)out[2], (int)out[3], (int)out[4], (int)out[5],
               npu_arg, py_arg, (npu_arg == py_arg) ? "PASS" : "FAIL");
  }
  uart_print("[TEST-A] pass=%d/6\r\n", passA);

  /* === Test B: TRANSPOSED input order (channels-first, reuses input_window global) === */
  uart_print("\r\n[TEST-B] TRANSPOSED input order (channels-first):\r\n");
  int passB = 0;
  for (uint32_t k = 0; k < WISDM_NUM_TEST_VECTORS; k++) {
    int8_t out[WISDM_NUM_CLASSES];
    transpose_input_to_window(wisdm_test_inputs[k]);
    (void)run_inference(input_window, out);
    int npu_arg = argmax_int8(out, WISDM_NUM_CLASSES);
    int py_arg  = (int)wisdm_test_expected_argmax[k];
    if (npu_arg == py_arg) passB++;
    uart_print("[B-T%lu] NPU=[%4d,%4d,%4d,%4d,%4d,%4d] arg=%d Py=%d %s\r\n",
               (unsigned long)k,
               (int)out[0], (int)out[1], (int)out[2], (int)out[3], (int)out[4], (int)out[5],
               npu_arg, py_arg, (npu_arg == py_arg) ? "PASS" : "FAIL");
  }
  uart_print("[TEST-B] pass=%d/6\r\n", passB);

  uart_print("\r\n[SUMMARY] TEST-A pass=%d/6  TEST-B pass=%d/6\r\n", passA, passB);
}

/* === APP_MODE_DEEP_TEST: input visibility precheck + 6 vector × 3 tekrar === */
static void run_app_deep_test(void)
{
  uart_print("\r\n=== APP_MODE_DEEP_TEST  model=%s ===\r\n", BENCH_MODEL);

  /* PRECHECK: input görünürlüğü — 3 dramatic farklı input ile output farklı mı? */
  uart_print("[PRECHECK] input visibility test (3 dramatic input)\r\n");
  int8_t test_buf[WISDM_NUM_SAMPLES];
  int8_t out[WISDM_NUM_CLASSES];

  memset(test_buf, 0, WISDM_NUM_SAMPLES);
  (void)run_inference(test_buf, out);
  uart_print("[PRE-T1] all-0    NPU=[%d,%d,%d,%d,%d,%d] arg=%d cy=%lu\r\n",
             (int)out[0], (int)out[1], (int)out[2], (int)out[3], (int)out[4], (int)out[5],
             argmax_int8(out, WISDM_NUM_CLASSES), (unsigned long)last_infer_cy);

  memset(test_buf, 127, WISDM_NUM_SAMPLES);
  (void)run_inference(test_buf, out);
  uart_print("[PRE-T2] all+127  NPU=[%d,%d,%d,%d,%d,%d] arg=%d cy=%lu\r\n",
             (int)out[0], (int)out[1], (int)out[2], (int)out[3], (int)out[4], (int)out[5],
             argmax_int8(out, WISDM_NUM_CLASSES), (unsigned long)last_infer_cy);

  memset(test_buf, 0x80, WISDM_NUM_SAMPLES);  /* -128 */
  (void)run_inference(test_buf, out);
  uart_print("[PRE-T3] all-128  NPU=[%d,%d,%d,%d,%d,%d] arg=%d cy=%lu\r\n",
             (int)out[0], (int)out[1], (int)out[2], (int)out[3], (int)out[4], (int)out[5],
             argmax_int8(out, WISDM_NUM_CLASSES), (unsigned long)last_infer_cy);
  uart_print("[PRECHECK] eğer 3 output AYNI ise STAI scratch fix uygulanmamış!\r\n");

  /* 6 vector × 3 tekrar — determinism test */
  uart_print("\r\n[DEEP] 6 vec × 3 tekrar inference (determinizm + cycle std)\r\n");
  for (uint32_t k = 0; k < WISDM_NUM_TEST_VECTORS; k++) {
    int py_arg = (int)wisdm_test_expected_argmax[k];
    int first_arg = -1; uint32_t first_cy = 0;
    int consistent = 1;
    for (int rep = 0; rep < 3; rep++) {
      (void)run_inference(wisdm_test_inputs[k], out);
      int arg = argmax_int8(out, WISDM_NUM_CLASSES);
      if (rep == 0) { first_arg = arg; first_cy = last_infer_cy; }
      else if (arg != first_arg) consistent = 0;
    }
    uart_print("[D%lu] arg=%d (Py=%d %s)  cy=%lu  consistent=%s\r\n",
               (unsigned long)k, first_arg, py_arg,
               (first_arg == py_arg) ? "MATCH" : "MISMATCH",
               (unsigned long)first_cy,
               consistent ? "YES" : "NO");
  }
  uart_print("[DEEP-TEST-DONE]\r\n");
}

/* === APP_MODE_BENCHMARK: n=20 inference loop + CSV satırı === */
static void run_app_benchmark(void)
{
  uart_print("\r\n=== APP_MODE_BENCHMARK  model=%s ===\r\n", BENCH_MODEL);
  uint32_t cpu_hz = HAL_RCC_GetCpuClockFreq();
  uint32_t npu_hz = HAL_RCC_GetNPUClockFreq();
  uart_print("[CLK] CPU=%lu NPU=%lu HCLK=%lu\r\n",
             (unsigned long)cpu_hz, (unsigned long)npu_hz,
             (unsigned long)HAL_RCC_GetHCLKFreq());

  /* Bench input — test vec0 (Python ref ile match olmalı) */
  const int8_t *bench_in = wisdm_test_inputs[0];
  int8_t out[WISDM_NUM_CLASSES];

  /* preprocess cycle ölç (per-sample quant) */
  uint32_t preproc_cy[BENCH_N];
  MPU6050_AccelSample fake_sample = { .ax_g=0.1f, .ay_g=-0.2f, .az_g=1.0f,
                                      .ax_ms2=0.1f*9.80665f, .ay_ms2=-0.2f*9.80665f, .az_ms2=1.0f*9.80665f };
  int8_t scratch_pre[3];
  for (uint32_t i = 0; i < BENCH_N; i++) {
    uint32_t t0 = DWT->CYCCNT;
    quant_sample(&fake_sample, scratch_pre);
    preproc_cy[i] = DWT->CYCCNT - t0;
  }

  /* Warm-up */
  (void)run_inference(bench_in, out);
  uart_print("[BENCH] warmup cy=%lu\r\n", (unsigned long)last_infer_cy);

  uint32_t infer_cy[BENCH_N];
  uint32_t ms0 = HAL_GetTick();
  for (uint32_t i = 0; i < BENCH_N; i++) {
    (void)run_inference(bench_in, out);
    infer_cy[i] = last_infer_cy;
    uart_print("[BENCH] i=%lu cy=%lu\r\n", (unsigned long)i, (unsigned long)infer_cy[i]);
  }
  uint32_t ms1 = HAL_GetTick();

  /* İstatistik */
  uint32_t i_mn = infer_cy[0], i_mx = infer_cy[0];
  uint32_t p_mn = preproc_cy[0], p_mx = preproc_cy[0];
  uint64_t i_sum = 0, p_sum = 0;
  for (uint32_t i = 0; i < BENCH_N; i++) {
    if (infer_cy[i]   < i_mn) i_mn = infer_cy[i];
    if (infer_cy[i]   > i_mx) i_mx = infer_cy[i];
    if (preproc_cy[i] < p_mn) p_mn = preproc_cy[i];
    if (preproc_cy[i] > p_mx) p_mx = preproc_cy[i];
    i_sum += infer_cy[i]; p_sum += preproc_cy[i];
  }
  uint64_t i_mean = i_sum / BENCH_N;
  uint64_t p_mean = p_sum / BENCH_N;
  uint64_t i_var = 0, p_var = 0;
  for (uint32_t i = 0; i < BENCH_N; i++) {
    int64_t di = (int64_t)infer_cy[i]   - (int64_t)i_mean;
    int64_t dp = (int64_t)preproc_cy[i] - (int64_t)p_mean;
    i_var += (uint64_t)(di * di);
    p_var += (uint64_t)(dp * dp);
  }
  uint64_t i_std = 0, p_std = 0;
  uint64_t i_vs = i_var / (BENCH_N - 1U);
  uint64_t p_vs = p_var / (BENCH_N - 1U);
  while ((i_std + 1ULL) * (i_std + 1ULL) <= i_vs) i_std++;
  while ((p_std + 1ULL) * (p_std + 1ULL) <= p_vs) p_std++;

  uint32_t mhz = (uint32_t)(cpu_hz / 1000000U);
  if (mhz == 0) mhz = 1;
  uint32_t i_mean_us = (uint32_t)(i_mean / mhz);
  uint32_t i_std_us  = (uint32_t)(i_std  / mhz);
  uint32_t i_min_us  = i_mn / mhz;
  uint32_t i_max_us  = i_mx / mhz;
  uint32_t p_mean_us = (uint32_t)(p_mean / mhz);
  uint32_t p_std_us  = (uint32_t)(p_std  / mhz);

  uart_print("[BENCH-SUMMARY] model=%s n=%u infer_mean_cy=%lu std=%lu min=%lu max=%lu cpu_mhz=%u wall_ms=%lu\r\n",
             BENCH_MODEL, (unsigned)BENCH_N,
             (unsigned long)i_mean, (unsigned long)i_std,
             (unsigned long)i_mn, (unsigned long)i_mx,
             (unsigned)mhz, (unsigned long)(ms1 - ms0));
  uart_print("[BENCH-SUMMARY] preproc_per_sample_mean_cy=%lu std=%lu\r\n",
             (unsigned long)p_mean, (unsigned long)p_std);

  /* CSV satırı (MASTER format) */
  uart_print("CSV: KWS_Deploy_N6,Hareket/IMU,%s,WISDM,%s,%s,%u,%lu,%lu,%lu,%lu,%lu,%lu,YES,PENDING,NPU init+cache overhead dominant for tiny WISDM model; ATONN class permutation bug check rapor\r\n",
             BENCH_MODEL, BENCH_ARCH, BENCH_BOARD,
             (unsigned)BENCH_N,
             (unsigned long)i_mean_us, (unsigned long)i_std_us,
             (unsigned long)i_min_us,  (unsigned long)i_max_us,
             (unsigned long)p_mean_us, (unsigned long)p_std_us);

  int npu_arg = argmax_int8(out, WISDM_NUM_CLASSES);
  uart_print("[PRED] argmax=%d (%s) out=[%d,%d,%d,%d,%d,%d]\r\n",
             npu_arg, WISDM_LABELS[npu_arg],
             (int)out[0], (int)out[1], (int)out[2], (int)out[3], (int)out[4], (int)out[5]);
  uart_print("[BENCH-DONE]\r\n");
}

/* === APP_MODE_IRL: MPU6050 sürekli okur (50ms periyod), sliding window full → inference === */
static void run_app_irl(void)
{
  uart_print("\r\n=== APP_MODE_IRL  model=%s ===\r\n", BENCH_MODEL);
  if (g_imu_bus == NULL || g_imu_addr == 0) {
    uart_print("[IRL] MPU6050 not detected on any bus — sentetik vec0 ile sahte loop\r\n");
  } else {
    uart_print("[IRL] MPU6050 active @ bus=%s addr=0x%02X — 200 sample window @ 20 Hz\r\n",
               (g_imu_bus == &hi2c1) ? "I2C1" : "I2C2", g_imu_addr);
  }

  uint32_t start_ms = HAL_GetTick();
  uint32_t next_tick = HAL_GetTick();
  uint32_t infer_count = 0;
  window_index = 0;

  /* 2 dakika veya 30 inference (limit) */
  while ((HAL_GetTick() - start_ms) < 120000U && infer_count < 30U) {
    if (HAL_GetTick() < next_tick) { HAL_Delay(1); continue; }
    next_tick += WISDM_SAMPLE_PERIOD_MS;

    int8_t sample3[3];
    if (g_imu_bus != NULL && g_imu_addr != 0) {
      MPU6050_AccelSample s;
      if (MPU6050_ReadAccel(g_imu_bus, g_imu_addr, &s) != HAL_OK) {
        uart_print("[IRL] I2C read FAIL — skip\r\n");
        continue;
      }
      quant_sample(&s, sample3);
    } else {
      /* sahte: vec0 ilk sample tekrar */
      sample3[0] = wisdm_test_inputs[0][0];
      sample3[1] = wisdm_test_inputs[0][1];
      sample3[2] = wisdm_test_inputs[0][2];
    }
    int idx = window_index * WISDM_NUM_AXES;
    input_window[idx + 0] = sample3[0];
    input_window[idx + 1] = sample3[1];
    input_window[idx + 2] = sample3[2];
    window_index++;

    if (window_index >= WISDM_WINDOW_SIZE) {
      window_index = 0;
      int8_t out[WISDM_NUM_CLASSES];
      (void)run_inference(input_window, out);
      int arg = argmax_int8(out, WISDM_NUM_CLASSES);
      infer_count++;
      uart_print("[IRL%lu] t=%lus  arg=%d (%s)  out=[%d,%d,%d,%d,%d,%d]  cy=%lu\r\n",
                 (unsigned long)infer_count,
                 (unsigned long)((HAL_GetTick() - start_ms) / 1000U),
                 arg, WISDM_LABELS[arg],
                 (int)out[0], (int)out[1], (int)out[2], (int)out[3], (int)out[4], (int)out[5],
                 (unsigned long)last_infer_cy);
    }
  }
  uart_print("[IRL-DONE] infer_count=%lu  total_ms=%lu\r\n",
             (unsigned long)infer_count, (unsigned long)(HAL_GetTick() - start_ms));
}

int main(void)
{
  /* FPU enable */
  SCB->CPACR |= ((3UL << 20U) | (3UL << 22U));
  __DSB(); __ISB();

  /* IRQ storm prevention */
  CoreDebug->DEMCR = 0U;
  for (uint32_t i = 0; i < 8U; i++) {
    NVIC->ICER[i] = 0xFFFFFFFFU;
    NVIC->ICPR[i] = 0xFFFFFFFFU;
  }
  __DSB(); __ISB();
  __HAL_RCC_XSPI1_CLK_DISABLE();
  __HAL_RCC_XSPI2_CLK_DISABLE();
  __HAL_RCC_XSPI3_CLK_DISABLE();
  __DSB(); __ISB();

  __set_PRIMASK(0);
  __set_FAULTMASK(0);
  __set_BASEPRI(0);
  __enable_irq();

  /* NS-side PLL fix — CPU 600 / NPU 800 MHz */
  {
    RCC_OscInitTypeDef RCC_OscInitStruct = {0};
    RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};
    SystemCoreClockUpdate();
    if (HAL_RCC_GetCpuClockFreq() < 500000000U) {
      (void)HAL_PWREx_ConfigSupply(PWR_EXTERNAL_SOURCE_SUPPLY);
      RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
      RCC_OscInitStruct.HSIState = RCC_HSI_ON;
      RCC_OscInitStruct.HSIDiv   = RCC_HSI_DIV1;
      RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
      RCC_OscInitStruct.PLL1.PLLState = RCC_PLL_NONE;
      RCC_OscInitStruct.PLL2.PLLState = RCC_PLL_NONE;
      RCC_OscInitStruct.PLL3.PLLState = RCC_PLL_NONE;
      RCC_OscInitStruct.PLL4.PLLState = RCC_PLL_NONE;
      (void)HAL_RCC_OscConfig(&RCC_OscInitStruct);
      HAL_RCC_GetClockConfig(&RCC_ClkInitStruct);
      RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_CPUCLK|RCC_CLOCKTYPE_SYSCLK;
      RCC_ClkInitStruct.CPUCLKSource = RCC_CPUCLKSOURCE_HSI;
      RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_HSI;
      (void)HAL_RCC_ClockConfig(&RCC_ClkInitStruct);
      RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_NONE;
      RCC_OscInitStruct.PLL1.PLLState = RCC_PLL_ON;
      RCC_OscInitStruct.PLL1.PLLSource = RCC_PLLSOURCE_HSI;
      RCC_OscInitStruct.PLL1.PLLM = 2; RCC_OscInitStruct.PLL1.PLLN = 75;
      RCC_OscInitStruct.PLL1.PLLFractional = 0;
      RCC_OscInitStruct.PLL1.PLLP1 = 1; RCC_OscInitStruct.PLL1.PLLP2 = 1;
      RCC_OscInitStruct.PLL2.PLLState = RCC_PLL_ON;
      RCC_OscInitStruct.PLL2.PLLSource = RCC_PLLSOURCE_HSI;
      RCC_OscInitStruct.PLL2.PLLM = 4; RCC_OscInitStruct.PLL2.PLLN = 75;
      RCC_OscInitStruct.PLL2.PLLFractional = 0;
      RCC_OscInitStruct.PLL2.PLLP1 = 2; RCC_OscInitStruct.PLL2.PLLP2 = 1;
      (void)HAL_RCC_OscConfig(&RCC_OscInitStruct);
      RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_CPUCLK|RCC_CLOCKTYPE_HCLK
                                  |RCC_CLOCKTYPE_SYSCLK|RCC_CLOCKTYPE_PCLK1
                                  |RCC_CLOCKTYPE_PCLK2|RCC_CLOCKTYPE_PCLK5
                                  |RCC_CLOCKTYPE_PCLK4;
      RCC_ClkInitStruct.CPUCLKSource = RCC_CPUCLKSOURCE_IC1;
      RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_IC2_IC6_IC11;
      RCC_ClkInitStruct.AHBCLKDivider  = RCC_HCLK_DIV2;
      RCC_ClkInitStruct.APB1CLKDivider = RCC_APB1_DIV1;
      RCC_ClkInitStruct.APB2CLKDivider = RCC_APB2_DIV1;
      RCC_ClkInitStruct.APB4CLKDivider = RCC_APB4_DIV1;
      RCC_ClkInitStruct.APB5CLKDivider = RCC_APB5_DIV1;
      RCC_ClkInitStruct.IC1Selection.ClockSelection = RCC_ICCLKSOURCE_PLL2;
      RCC_ClkInitStruct.IC1Selection.ClockDivider = 1;
      RCC_ClkInitStruct.IC2Selection.ClockSelection = RCC_ICCLKSOURCE_PLL1;
      RCC_ClkInitStruct.IC2Selection.ClockDivider = 6;
      RCC_ClkInitStruct.IC6Selection.ClockSelection = RCC_ICCLKSOURCE_PLL1;
      RCC_ClkInitStruct.IC6Selection.ClockDivider = 3;
      RCC_ClkInitStruct.IC11Selection.ClockSelection = RCC_ICCLKSOURCE_PLL1;
      RCC_ClkInitStruct.IC11Selection.ClockDivider = 3;  /* NPU 800 MHz */
      (void)HAL_RCC_ClockConfig(&RCC_ClkInitStruct);
      SystemCoreClockUpdate();
    }
  }

  HAL_Init();

  MX_GPIO_Init();
  MX_LPUART1_UART_Init();
  MX_I2C1_Init();
  MX_I2C2_Init();
  MX_CACHEAXI_Init();
  MX_X_CUBE_AI_Init();   /* NPU power + AXISRAM clocks + weight blob load */

  /* DWT cycle counter */
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  __DSB(); __ISB();
  DWT->CYCCNT = 0;
  DWT->CTRL  |= DWT_CTRL_CYCCNTENA_Msk;

  uart_print("\r\n[KWS_DEPLOY_N6_NPU] %s | CPU=%luMHz NPU=%luMHz\r\n",
             BENCH_MODEL, SystemCoreClock / 1000000UL,
             HAL_RCC_GetNPUClockFreq() / 1000000UL);
  uart_print("[BUILD] %s %s | ACTIVE_MODEL=%d APP_MODE=%d\r\n",
             __DATE__, __TIME__, ACTIVE_MODEL, APP_MODE);

  npu_runtime_init();

  /* Dual-bus I2C scan — MPU6050 0x68/0x69 */
  {
    I2C_HandleTypeDef *buses[2] = { &hi2c1, &hi2c2 };
    const char *names[2] = { "I2C1(PH9/PC1)", "I2C2(PB10/PB11)" };
    int found_on_bus[2] = { 0, 0 };
    uint8_t imu_addr_per_bus[2] = { 0, 0 };
    for (int b = 0; b < 2; b++) {
      uart_print("[I2C-SCAN] %s scanning 0x08..0x77...\r\n", names[b]);
      int total = 0;
      for (uint8_t a = 0x08; a < 0x78; a++) {
        if (HAL_I2C_IsDeviceReady(buses[b], (uint16_t)(a << 1), 2, 50) == HAL_OK) {
          uart_print("[I2C-SCAN] %s FOUND 0x%02x\r\n", names[b], (int)a);
          total++;
          if (a == 0x68 || a == 0x69) imu_addr_per_bus[b] = a;
        }
      }
      uart_print("[I2C-SCAN] %s total=%d\r\n", names[b], total);
      found_on_bus[b] = (imu_addr_per_bus[b] != 0);
    }
    if (found_on_bus[0]) { g_imu_bus = &hi2c1; g_imu_addr = imu_addr_per_bus[0]; }
    else if (found_on_bus[1]) { g_imu_bus = &hi2c2; g_imu_addr = imu_addr_per_bus[1]; }

    if (g_imu_bus != NULL) {
      uart_print("[I2C-SCAN] MPU6050 selected on %s @ 0x%02X\r\n",
                 (g_imu_bus == &hi2c1) ? "I2C1" : "I2C2", g_imu_addr);
      if (MPU6050_Init(g_imu_bus, g_imu_addr) == HAL_OK) {
        uart_print("[MPU6050] init OK (±4g, 20 Hz, DLPF=10 Hz)\r\n");
      } else {
        uart_print("[MPU6050] init FAIL — IRL fallback'e geçilecek\r\n");
        g_imu_bus = NULL; g_imu_addr = 0;
      }
    } else {
      uart_print("[I2C-SCAN] MPU6050 not on either bus — IRL fallback aktif (sahte sample)\r\n");
    }
  }

#if APP_MODE == APP_MODE_TEST
  run_app_test();
#elif APP_MODE == APP_MODE_DEEP_TEST
  run_app_deep_test();
#elif APP_MODE == APP_MODE_IRL
  run_app_irl();
#else
  run_app_benchmark();
  /* Bench sonrası kısa TEST de yap — accuracy raporu */
  run_app_test();
#endif

  while (1) { __NOP(); }
}

static void MX_GPIO_Init(void)
{
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();   /* PB10/PB11 = I2C2 */
  __HAL_RCC_GPIOC_CLK_ENABLE();   /* PC1 = I2C1_SDA */
  __HAL_RCC_GPIOE_CLK_ENABLE();   /* PE5/PE6 = LPUART1 */
  __HAL_RCC_GPIOH_CLK_ENABLE();   /* PH9 = I2C1_SCL */
}

static void MX_LPUART1_UART_Init(void)
{
  hlpuart1.Instance = LPUART1;
  hlpuart1.Init.BaudRate = 209700;
  hlpuart1.Init.WordLength = UART_WORDLENGTH_8B;
  hlpuart1.Init.StopBits = UART_STOPBITS_1;
  hlpuart1.Init.Parity = UART_PARITY_NONE;
  hlpuart1.Init.Mode = UART_MODE_TX_RX;
  hlpuart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  hlpuart1.Init.OneBitSampling = UART_ONE_BIT_SAMPLE_DISABLE;
  hlpuart1.Init.ClockPrescaler = UART_PRESCALER_DIV1;
  hlpuart1.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;
  hlpuart1.FifoMode = UART_FIFOMODE_DISABLE;
  if (HAL_UART_Init(&hlpuart1) != HAL_OK) Error_Handler();
  HAL_UARTEx_SetTxFifoThreshold(&hlpuart1, UART_TXFIFO_THRESHOLD_1_8);
  HAL_UARTEx_SetRxFifoThreshold(&hlpuart1, UART_RXFIFO_THRESHOLD_1_8);
  HAL_UARTEx_DisableFifoMode(&hlpuart1);
}

static void MX_I2C1_Init(void)
{
  hi2c1.Instance              = I2C1;
  hi2c1.Init.Timing           = 0x10707DBC;
  hi2c1.Init.OwnAddress1      = 0;
  hi2c1.Init.AddressingMode   = I2C_ADDRESSINGMODE_7BIT;
  hi2c1.Init.DualAddressMode  = I2C_DUALADDRESS_DISABLED;
  hi2c1.Init.OwnAddress2      = 0;
  hi2c1.Init.OwnAddress2Masks = I2C_OAR2_OA2NOMASK;
  hi2c1.Init.GeneralCallMode  = I2C_GENERALCALL_DISABLED;
  hi2c1.Init.NoStretchMode    = I2C_NOSTRETCH_DISABLED;
  if (HAL_I2C_Init(&hi2c1) != HAL_OK) Error_Handler();
  HAL_I2CEx_ConfigAnalogFilter(&hi2c1, I2C_ANALOGFILTER_ENABLED);
  HAL_I2CEx_ConfigDigitalFilter(&hi2c1, 0);
}

static void MX_I2C2_Init(void)
{
  hi2c2.Instance              = I2C2;
  hi2c2.Init.Timing           = 0x10707DBC;
  hi2c2.Init.OwnAddress1      = 0;
  hi2c2.Init.AddressingMode   = I2C_ADDRESSINGMODE_7BIT;
  hi2c2.Init.DualAddressMode  = I2C_DUALADDRESS_DISABLED;
  hi2c2.Init.OwnAddress2      = 0;
  hi2c2.Init.OwnAddress2Masks = I2C_OAR2_OA2NOMASK;
  hi2c2.Init.GeneralCallMode  = I2C_GENERALCALL_DISABLED;
  hi2c2.Init.NoStretchMode    = I2C_NOSTRETCH_DISABLED;
  if (HAL_I2C_Init(&hi2c2) != HAL_OK) Error_Handler();
  HAL_I2CEx_ConfigAnalogFilter(&hi2c2, I2C_ANALOGFILTER_ENABLED);
  HAL_I2CEx_ConfigDigitalFilter(&hi2c2, 0);
}

static void MX_CACHEAXI_Init(void)
{
  hcacheaxi.Instance = CACHEAXI;
  if (HAL_CACHEAXI_Init(&hcacheaxi) != HAL_OK) Error_Handler();
}

void Error_Handler(void)
{
  __disable_irq();
  while (1) { __NOP(); }
}

#ifdef USE_FULL_ASSERT
void assert_failed(uint8_t *file, uint32_t line) { (void)file; (void)line; }
#endif
