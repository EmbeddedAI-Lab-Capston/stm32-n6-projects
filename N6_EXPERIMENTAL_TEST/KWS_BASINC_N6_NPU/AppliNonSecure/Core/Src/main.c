/* KWS_BASINC_N6_NPU — BME280 sensör + 4 INT8 model NPU benchmark
 * Template: N6_EXPERIMENTAL_TEST/KWS_N6_TZ_TEST (TZ chain + STAI runtime)
 * H7 equivalent: KWS_Basinc_H7
 *
 * ACTIVE_MODEL build-time switch ile 4 model arasında geçiş.
 * APP_MODE_TEST: 6 sentetik test vector × inference, accuracy raporu
 * APP_MODE_BENCHMARK: BME280 oku + n=20 inference, cycle/std raporu + CSV satırı
 *
 * Sensor yoksa: BME280_Init fail → "no sensor" UART'a yaz,
 * sentetik vectors üzerinde inference + bench.
 */

#include "main.h"
#include "app_x-cube-ai.h"

/* USER CODE BEGIN Includes */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

#include "bme280.h"
#include "sensor_coeffs.h"
#include "stai.h"
#include "stai_network.h"
#include "npu_cache.h"
#include "mcu_cache.h"
#include "npu_weights_blob_axisram5.h"
#include "kws_basinc_test_vectors.h"  /* Python TFlite ref — Adım 5 üretti */
/* USER CODE END Includes */

/* === ACTIVE_MODEL / APP_MODE compile-time switches (build script swaps) === */
#define MODEL_ANOMALY_CNN  0
#define MODEL_ANOMALY_MLP  1
#define MODEL_WEATHER_CNN  2
#define MODEL_WEATHER_MLP  3

#ifndef ACTIVE_MODEL
#define ACTIVE_MODEL  MODEL_ANOMALY_CNN
#endif

#define APP_MODE_TEST       0
#define APP_MODE_BENCHMARK  1
#define APP_MODE_DEEP_TEST  2   /* anomaly_cnn için, 20 vector + Python ref byte-byte */
#define APP_MODE_IRL        3   /* BME280 sensör + 2-class clean/dirty inference loop */
#ifndef APP_MODE
#define APP_MODE  APP_MODE_IRL
#endif

#define BENCH_N  20U
#define BENCH_BOARD "STM32N657X0"

#if ACTIVE_MODEL == MODEL_ANOMALY_CNN
  #define BENCH_MODEL   "anomaly_cnn_int8"
  #define BENCH_ARCH    "CNN"
  #define BENCH_DATASET "IoTTelemetry"
  #define IS_ANOMALY    1
  #define NUM_CLASSES   2
#elif ACTIVE_MODEL == MODEL_ANOMALY_MLP
  #define BENCH_MODEL   "anomaly_mlp_int8"
  #define BENCH_ARCH    "MLP"
  #define BENCH_DATASET "IoTTelemetry"
  #define IS_ANOMALY    1
  #define NUM_CLASSES   2
#elif ACTIVE_MODEL == MODEL_WEATHER_CNN
  #define BENCH_MODEL   "weather_cnn_int8"
  #define BENCH_ARCH    "CNN"
  #define BENCH_DATASET "WeatherType"
  #define IS_ANOMALY    0
  #define NUM_CLASSES   4
#elif ACTIVE_MODEL == MODEL_WEATHER_MLP
  #define BENCH_MODEL   "weather_mlp_int8"
  #define BENCH_ARCH    "MLP"
  #define BENCH_DATASET "WeatherType"
  #define IS_ANOMALY    0
  #define NUM_CLASSES   4
#else
  #error "ACTIVE_MODEL invalid"
#endif

/* Deep test header — ACTIVE_MODEL artık tanımlı */
#if ACTIVE_MODEL == MODEL_ANOMALY_CNN
#include "kws_anomaly_deep_test.h"
#endif

/* HAL handles */
CACHEAXI_HandleTypeDef hcacheaxi;
UART_HandleTypeDef     hlpuart1;
I2C_HandleTypeDef      hi2c1;
I2C_HandleTypeDef      hi2c2;

/* STAI runtime context */
STAI_NETWORK_CONTEXT_DECLARE(stai_net_ctx, STAI_NETWORK_CONTEXT_SIZE)
static stai_network      *s_net = (stai_network *)stai_net_ctx;
static stai_ptr           s_inputs[STAI_NETWORK_IN_NUM];
static stai_ptr           s_outputs[STAI_NETWORK_OUT_NUM];
static stai_network_info  s_info;

/* === KENDİ INPUT BUFFER (aligned), NPU'nun internal pool ile çakışmayan === */
static uint8_t my_in_buf[64]  __attribute__((aligned(32)));  /* max anomaly:3, weather:3 — 64 cache-line aligned */
static uint8_t my_out_buf[64] __attribute__((aligned(32))); /* max output 4 byte; 64 alignment */
static uint8_t s_use_user_buffers = 0; /* set_inputs/outputs başarılı mı */

/* Test inputs + expected argmax — kws_basinc_test_vectors.h'den (Python TFlite ref) */
#if IS_ANOMALY
  #define test_inputs    kws_basinc_anomaly_inputs
  #if ACTIVE_MODEL == MODEL_ANOMALY_CNN
    #define test_expected  kws_basinc_anomaly_cnn_expected
  #else
    #define test_expected  kws_basinc_anomaly_mlp_expected
  #endif
#else
  #define test_inputs    kws_basinc_weather_inputs
  #if ACTIVE_MODEL == MODEL_WEATHER_CNN
    #define test_expected  kws_basinc_weather_cnn_expected
  #else
    #define test_expected  kws_basinc_weather_mlp_expected
  #endif
#endif
#define NUM_TEST_VECTORS  6U

/* === MODEL-SPESİFİK GERÇEK input/output adresleri ===
   stai_network_get_inputs() SCRATCH pool start adresini dönüyor (DEĞİL gerçek input).
   Network.c'den hardcoded gerçek adresler:
     anomaly_cnn/mlp:  input=0x34270210  output=0x34270200
     weather_cnn/mlp:  input=0x34270400  output=0x342703F0
   Bu fix ile NPU gerçek input okur ve doğru output verir. */
#if IS_ANOMALY
  #define NPU_REAL_IN_ADDR   0x34270210UL
  #define NPU_REAL_OUT_ADDR  0x34270200UL
#else
  #define NPU_REAL_IN_ADDR   0x34270400UL
  #define NPU_REAL_OUT_ADDR  0x342703F0UL
#endif

static uint32_t last_infer_cy = 0;

/* Forward decls */
void uart_print(const char *fmt, ...);
static int  fmt_float(char *out, int sz, float v, int decimals);
static void MX_GPIO_Init(void);
static void MX_LPUART1_UART_Init(void);
static void MX_I2C1_Init(void);
static void MX_I2C2_Init(void);
static void MX_CACHEAXI_Init(void);
static I2C_HandleTypeDef *g_bme_bus = NULL;  /* hangi bus üzerinde BME280 bulundu */
static void npu_runtime_init(void);
static void run_app_test(void);
static void run_app_benchmark(BME280_Data *bme_sample);
static void run_app_deep_test(void);
static void run_app_irl(void);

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

/* Preprocessing: float → int8 — H7 ile birebir aynı formül */
static void preprocess_input(float t, float h, float third, int8_t out[3])
{
#if IS_ANOMALY
  float nt = (t - A_TEMP_MEAN) / A_TEMP_STD;
  float nh = (h - A_HUM_MEAN)  / A_HUM_STD;
  (void)third;
  float nc = 0.0f;  /* CO yok, mean→0 */
  out[0] = quant_to_int8(nt, A_INPUT_SCALE, A_INPUT_ZP);
  out[1] = quant_to_int8(nh, A_INPUT_SCALE, A_INPUT_ZP);
  out[2] = quant_to_int8(nc, A_INPUT_SCALE, A_INPUT_ZP);
#else
  float nt = (t - W_TEMP_MEAN) / W_TEMP_STD;
  float nh = (h - W_HUM_MEAN)  / W_HUM_STD;
  float np = (third - W_PRES_MEAN) / W_PRES_STD;
  out[0] = quant_to_int8(nt, W_INPUT_SCALE, W_INPUT_ZP);
  out[1] = quant_to_int8(nh, W_INPUT_SCALE, W_INPUT_ZP);
  out[2] = quant_to_int8(np, W_INPUT_SCALE, W_INPUT_ZP);
#endif
}

static void npu_runtime_init(void)
{
  npu_cache_enable();
  /* AXISRAM5 weight blob app_x-cube-ai.c'de yüklendi (MX_X_CUBE_AI_Init).
     Burada sadece STAI runtime + network init. */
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
  /* QUANT info — raw float scale as u32 bits (newlib-nano %f yok) */
  if (s_info.inputs[0].scale.size > 0 && s_info.inputs[0].zeropoint.size > 0) {
    union { float f; uint32_t u; } in_s, out_s;
    in_s.f  = s_info.inputs[0].scale.data[0];
    out_s.f = (s_info.outputs[0].scale.size > 0) ? s_info.outputs[0].scale.data[0] : 0.0f;
    int in_zp  = (int)s_info.inputs[0].zeropoint.data[0];
    int out_zp = (s_info.outputs[0].zeropoint.size > 0)
                  ? (int)s_info.outputs[0].zeropoint.data[0] : 0;
    uart_print("[QUANT] IN  scale=0x%08lx zp=%d  fmt=%u shape_dims=%u\r\n",
               (unsigned long)in_s.u, in_zp,
               (unsigned)s_info.inputs[0].format,
               (unsigned)s_info.inputs[0].shape.size);
    uart_print("[QUANT] OUT scale=0x%08lx zp=%d  fmt=%u shape_dims=%u\r\n",
               (unsigned long)out_s.u, out_zp,
               (unsigned)s_info.outputs[0].format,
               (unsigned)s_info.outputs[0].shape.size);
    uart_print("[QUANT] IN  shape: ");
    for (uint32_t d = 0; d < s_info.inputs[0].shape.size && d < 8; d++) {
      uart_print("%d ", (int)s_info.inputs[0].shape.data[d]);
    }
    uart_print("\r\n[QUANT] OUT shape: ");
    for (uint32_t d = 0; d < s_info.outputs[0].shape.size && d < 8; d++) {
      uart_print("%d ", (int)s_info.outputs[0].shape.data[d]);
    }
    uart_print("\r\n");
  }
  stai_size dummy;
  stai_network_get_inputs(s_net, s_inputs, &dummy);
  stai_network_get_outputs(s_net, s_outputs, &dummy);
  uart_print("[STAI-default-in]  in_ptr=%p out_ptr=%p\r\n",
             (void*)s_inputs[0], (void*)s_outputs[0]);

  /* === USER BUFFER OVERRIDE TEST ===
     NPU internal pool input buffer'ı (0x34270000) compute sırasında overwrite
     ediliyor (PRE-T5 sonucu in_ptr=[0xff,...]). Kendi aligned buffer'ımızı
     stai_network_set_inputs ile pass edelim, NPU oradan okumaya zorlansın. */
  {
    stai_ptr my_in_arr[STAI_NETWORK_IN_NUM]  = { (stai_ptr)my_in_buf };
    stai_ptr my_out_arr[STAI_NETWORK_OUT_NUM] = { (stai_ptr)my_out_buf };
    stai_return_code si = stai_network_set_inputs(s_net, my_in_arr, STAI_NETWORK_IN_NUM);
    stai_return_code so = stai_network_set_outputs(s_net, my_out_arr, STAI_NETWORK_OUT_NUM);
    uart_print("[STAI] set_inputs rc=%d set_outputs rc=%d  user_in=%p user_out=%p\r\n",
               (int)si, (int)so, (void*)my_in_buf, (void*)my_out_buf);
    if (si == 0 && so == 0) {
      s_use_user_buffers = 1;
      /* Re-fetch — input/output pointer artık bizim buffer'ı göstermeli */
      stai_network_get_inputs(s_net, s_inputs, &dummy);
      stai_network_get_outputs(s_net, s_outputs, &dummy);
      uart_print("[STAI-user-in]    in_ptr=%p out_ptr=%p\r\n",
                 (void*)s_inputs[0], (void*)s_outputs[0]);
    } else {
      uart_print("[STAI] set_inputs/outputs FAIL — falling back to default pool\r\n");
    }
  }

  HAL_NVIC_SetPriority(NPU0_IRQn, 5, 0); HAL_NVIC_EnableIRQ(NPU0_IRQn);
  HAL_NVIC_SetPriority(NPU1_IRQn, 5, 0); HAL_NVIC_EnableIRQ(NPU1_IRQn);
  HAL_NVIC_SetPriority(NPU2_IRQn, 5, 0); HAL_NVIC_EnableIRQ(NPU2_IRQn);
  HAL_NVIC_SetPriority(NPU3_IRQn, 5, 0); HAL_NVIC_EnableIRQ(NPU3_IRQn);
}

static stai_return_code run_inference(const int8_t in3[3], int8_t out[8])
{
  /* FIX (2026-05-29): stai_network_get_inputs() scratch pool dönüyor, gerçek
     input adresi network.c'de hardcoded (NPU_REAL_IN_ADDR). Bu fix öncesi
     tüm input'lar için NPU aynı stale output veriyordu (DEEP_TEST kanıtladı). */
  volatile uint8_t *in_ptr  = (volatile uint8_t *)NPU_REAL_IN_ADDR;
  volatile uint8_t *out_ptr = (volatile uint8_t *)NPU_REAL_OUT_ADDR;
  uint32_t out_len = (uint32_t)s_info.outputs[0].size_bytes;
  uint32_t copy = (uint32_t)s_info.inputs[0].size_bytes;
  if (copy > 3U) copy = 3U;

  /* Direct volatile write — input adresine 3 byte */
  for (uint32_t i = 0; i < copy; i++) in_ptr[i] = (uint8_t)in3[i];

  /* Cache flush 32-byte aligned (input + output bölgesi) */
  {
    uint32_t addr_min = ((uint32_t)out_ptr < (uint32_t)in_ptr) ? (uint32_t)out_ptr : (uint32_t)in_ptr;
    uint32_t addr_max = ((uint32_t)in_ptr  + copy) > ((uint32_t)out_ptr + out_len)
                          ? ((uint32_t)in_ptr  + copy) : ((uint32_t)out_ptr + out_len);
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

  uint32_t n = (out_len < 8U) ? out_len : 8U;
  for (uint32_t i = 0; i < n; i++) out[i] = (int8_t)out_ptr[i];
  for (uint32_t i = n; i < 8U; i++) out[i] = 0;
  return rc;
}

static void run_app_test(void)
{
  uart_print("\r\n=== APP_MODE_TEST  model=%s ===\r\n", BENCH_MODEL);
  int pass = 0; int skip = 0;
  for (uint32_t k = 0; k < NUM_TEST_VECTORS; k++) {
    int8_t in3[3];
    preprocess_input(test_inputs[k][0], test_inputs[k][1], test_inputs[k][2], in3);
    int8_t out[8];
    stai_return_code rc = run_inference(in3, out);

    int8_t best_v = out[0]; int best_i = 0;
    for (int i = 1; i < NUM_CLASSES; i++) {
      if (out[i] > best_v) { best_v = out[i]; best_i = i; }
    }
    int exp = (int)test_expected[k];
    int ok  = (exp < 0) ? -1 : (best_i == exp ? 1 : 0);

    char st[12], sh[12], sp[12];
    fmt_float(st, sizeof(st), test_inputs[k][0], 2);
    fmt_float(sh, sizeof(sh), test_inputs[k][1], 2);
    fmt_float(sp, sizeof(sp), test_inputs[k][2], 3);
    uart_print("[T%lu] rc=%d in=[%s,%s,%s] q=[%d,%d,%d] out=[%d,%d,%d,%d] arg=%d exp=%d %s cy=%lu\r\n",
               (unsigned long)k, (int)rc, st, sh, sp,
               (int)in3[0], (int)in3[1], (int)in3[2],
               (int)out[0], (int)out[1], (int)out[2], (int)out[3],
               best_i, exp,
               (ok == 1) ? "PASS" : (ok == 0) ? "FAIL" : "SKIP",
               (unsigned long)last_infer_cy);
    if (ok == 1) pass++;
    if (ok < 0)  skip++;
  }
  uart_print("[ACC-SUMMARY] model=%s pass=%d/%u skipped=%d\r\n",
             BENCH_MODEL, pass, (unsigned)NUM_TEST_VECTORS, skip);
}

static void run_app_benchmark(BME280_Data *bme_sample)
{
  uart_print("\r\n=== APP_MODE_BENCHMARK  model=%s ===\r\n", BENCH_MODEL);
  uint32_t cpu_hz = HAL_RCC_GetCpuClockFreq();
  uint32_t npu_hz = HAL_RCC_GetNPUClockFreq();
  uart_print("[CLK] CPU=%lu NPU=%lu HCLK=%lu\r\n",
             (unsigned long)cpu_hz, (unsigned long)npu_hz,
             (unsigned long)HAL_RCC_GetHCLKFreq());

  float t, h, third;
  if (bme_sample != NULL) {
    t = bme_sample->temperature;
    h = bme_sample->humidity;
#if IS_ANOMALY
    third = A_CO_FIXED;
#else
    third = bme_sample->pressure;
#endif
    char st[12], sh[12], sp[12];
    fmt_float(st, sizeof(st), t, 2);
    fmt_float(sh, sizeof(sh), h, 2);
    fmt_float(sp, sizeof(sp), third, 3);
    uart_print("[BME280] T=%s H=%s third=%s\r\n", st, sh, sp);
  } else {
    t = test_inputs[0][0]; h = test_inputs[0][1]; third = test_inputs[0][2];
    uart_print("[BME280] NO_SENSOR — synthetic vec0\r\n");
  }

  uint32_t preproc_cy[BENCH_N];
  int8_t in3[3];
  for (uint32_t i = 0; i < BENCH_N; i++) {
    uint32_t t0 = DWT->CYCCNT;
    preprocess_input(t, h, third, in3);
    preproc_cy[i] = DWT->CYCCNT - t0;
  }

  int8_t out[8];
  (void)run_inference(in3, out);
  uart_print("[BENCH] warmup cy=%lu\r\n", (unsigned long)last_infer_cy);

  uint32_t infer_cy[BENCH_N];
  uint32_t ms0 = HAL_GetTick();
  for (uint32_t i = 0; i < BENCH_N; i++) {
    (void)run_inference(in3, out);
    infer_cy[i] = last_infer_cy;
    uart_print("[BENCH] i=%lu cy=%lu\r\n", (unsigned long)i, (unsigned long)infer_cy[i]);
  }
  uint32_t ms1 = HAL_GetTick();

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
  {
    uint64_t i_vs = i_var / (BENCH_N - 1U);
    uint64_t p_vs = p_var / (BENCH_N - 1U);
    while ((i_std + 1ULL) * (i_std + 1ULL) <= i_vs) i_std++;
    while ((p_std + 1ULL) * (p_std + 1ULL) <= p_vs) p_std++;
  }

  uint32_t mhz = (uint32_t)(cpu_hz / 1000000U);
  if (mhz == 0) mhz = 1;
  uint32_t i_mean_us = (uint32_t)(i_mean / mhz);
  uint32_t i_std_us  = (uint32_t)(i_std  / mhz);
  uint32_t i_min_us  = i_mn / mhz;
  uint32_t i_max_us  = i_mx / mhz;
  uint32_t p_mean_us = (uint32_t)(p_mean / mhz);
  uint32_t p_std_us  = (uint32_t)(p_std  / mhz);

  uart_print("[BENCH-SUMMARY] model=%s n=%u infer_mean_cy=%lu std_cy=%lu min_cy=%lu max_cy=%lu cpu_mhz=%u wall_ms=%lu\r\n",
             BENCH_MODEL, (unsigned)BENCH_N,
             (unsigned long)i_mean, (unsigned long)i_std,
             (unsigned long)i_mn, (unsigned long)i_mx,
             (unsigned)mhz, (unsigned long)(ms1 - ms0));

  /* CSV satırı (MASTER format):
     proje,sensor_tipi,model,dataset,arch,board,n,
     infer_mean_us,infer_std_us,infer_min_us,infer_max_us,
     preproc_mean_us,preproc_std_us,deployed,irl_test,notlar */
  uart_print("CSV: KWS_Basinc_N6,BME280,%s,%s,%s,%s,%u,%lu,%lu,%lu,%lu,%lu,%lu,YES,PENDING,NPU init overhead dominant for tiny model\r\n",
             BENCH_MODEL, BENCH_DATASET, BENCH_ARCH, BENCH_BOARD,
             (unsigned)BENCH_N,
             (unsigned long)i_mean_us, (unsigned long)i_std_us,
             (unsigned long)i_min_us,  (unsigned long)i_max_us,
             (unsigned long)p_mean_us, (unsigned long)p_std_us);

  int8_t best_v = out[0]; int best_i = 0;
  for (int i = 1; i < NUM_CLASSES; i++) {
    if (out[i] > best_v) { best_v = out[i]; best_i = i; }
  }
  uart_print("[PRED] argmax=%d pct=%u out=[%d,%d,%d,%d]\r\n",
             best_i, (unsigned)int8_to_pct(best_v),
             (int)out[0], (int)out[1], (int)out[2], (int)out[3]);
  uart_print("[BENCH-DONE]\r\n");
}

int main(void)
{
  /* === FPU enable (HardFault önler) === */
  SCB->CPACR |= ((3UL << 20U) | (3UL << 22U));
  __DSB(); __ISB();

  /* === IRQ storm prevention (boot mirası pending IRQ'ları söndür) === */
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

  /* === NS-side PLL fix (CPU 600 / NPU 800 MHz) — memory feedback === */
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

  uart_print("\r\n[KWS_BASINC_N6_NPU] %s | CPU=%luMHz NPU=%luMHz\r\n",
             BENCH_MODEL, SystemCoreClock / 1000000UL,
             HAL_RCC_GetNPUClockFreq() / 1000000UL);
  uart_print("[BUILD] %s %s | ACTIVE_MODEL=%d APP_MODE=%d\r\n",
             __DATE__, __TIME__, ACTIVE_MODEL, APP_MODE);

  npu_runtime_init();

  /* Dual-bus I2C scan — pin wiring belirsiz, hem I2C1 (PH9/PC1) hem I2C2 (PB10/PB11) tara */
  {
    I2C_HandleTypeDef *buses[2] = { &hi2c1, &hi2c2 };
    const char *names[2] = { "I2C1(PH9/PC1)", "I2C2(PB10/PB11)" };
    int bme_addr_on_bus[2] = { -1, -1 };
    for (int b = 0; b < 2; b++) {
      uart_print("[I2C-SCAN] %s scanning 0x08..0x77...\r\n", names[b]);
      int found = 0;
      for (uint8_t a = 0x08; a < 0x78; a++) {
        if (HAL_I2C_IsDeviceReady(buses[b], (uint16_t)(a << 1), 2, 50) == HAL_OK) {
          uart_print("[I2C-SCAN] %s FOUND 0x%02x\r\n", names[b], (int)a);
          found++;
          if (a == 0x76 || a == 0x77) bme_addr_on_bus[b] = a;
        }
      }
      uart_print("[I2C-SCAN] %s total=%d\r\n", names[b], found);
    }
    /* BME280 hangi bus'ta varsa onu seç (I2C1 önceliği) */
    if (bme_addr_on_bus[0] >= 0) { g_bme_bus = &hi2c1; uart_print("[I2C-SCAN] BME280 selected on I2C1 @ 0x%02x\r\n", bme_addr_on_bus[0]); }
    else if (bme_addr_on_bus[1] >= 0) { g_bme_bus = &hi2c2; uart_print("[I2C-SCAN] BME280 selected on I2C2 @ 0x%02x\r\n", bme_addr_on_bus[1]); }
    else { uart_print("[I2C-SCAN] BME280 not on either bus — synthetic vectors\r\n"); }
  }

  /* BME280 init (bulunduğu bus üzerinden) */
  BME280_Data bme_data;
  BME280_Data *bme_ptr = NULL;
  if (g_bme_bus != NULL) {
    HAL_StatusTypeDef bme_st = BME280_Init(g_bme_bus);
    if (bme_st == HAL_OK) {
      uart_print("[BME280] init OK (addr=0x76)\r\n");
      HAL_Delay(20);
      if (BME280_Read(g_bme_bus, &bme_data) == HAL_OK) {
        char st[12], sh[12], sp[12];
        fmt_float(st, sizeof(st), bme_data.temperature, 2);
        fmt_float(sh, sizeof(sh), bme_data.humidity, 2);
        fmt_float(sp, sizeof(sp), bme_data.pressure, 3);
        uart_print("[BME280] T=%sC H=%s%% P=%shPa\r\n", st, sh, sp);
        bme_ptr = &bme_data;
      } else {
        uart_print("[BME280] read FAIL after init\r\n");
      }
    } else {
      uart_print("[BME280] init FAIL on scanned bus — synthetic vectors\r\n");
    }
  } else {
    uart_print("[BME280] init SKIP (no bus) — synthetic vectors\r\n");
  }

#if APP_MODE == APP_MODE_TEST
  (void)bme_ptr;
  run_app_test();
#elif APP_MODE == APP_MODE_DEEP_TEST
  (void)bme_ptr;
  run_app_deep_test();
#elif APP_MODE == APP_MODE_IRL
  run_app_irl();
#else
  run_app_benchmark(bme_ptr);
#endif

  while (1) { __NOP(); }
}

/* === APP_MODE_DEEP_TEST: 20 vector × NPU inference + Python TFlite ref byte-byte
   Sadece anomaly_cnn için, output dim order / input feature order hipotezleri
   test eder. */
static void run_app_deep_test(void)
{
#if (ACTIVE_MODEL == MODEL_ANOMALY_CNN)
  uart_print("\r\n=== APP_MODE_DEEP_TEST  model=%s ===\r\n", BENCH_MODEL);

  /* === ÖNCE: input-invariant test. NPU input gerçekten görüyor mu? === */
  uart_print("\r\n=== PRECHECK: NPU input visibility (input-invariant test) ===\r\n");
  uart_print("[ADDR] in_ptr=%p in_len=%lu out_ptr=%p out_len=%lu\r\n",
             (void*)s_inputs[0], (unsigned long)s_info.inputs[0].size_bytes,
             (void*)s_outputs[0], (unsigned long)s_info.outputs[0].size_bytes);
  /* Test 1-5: dramatically farklı 5 input. NPU output aynı mı? */
  {
    int8_t out[8];
    int8_t zero[3] = {0, 0, 0};
    (void)run_inference(zero, out);
    uart_print("[PRE-T1] zero    in=[0,0,0]              NPU out=[%d,%d]  cy=%lu\r\n",
               (int)out[0], (int)out[1], (unsigned long)last_infer_cy);

    int8_t maxv[3] = {127, 127, 127};
    (void)run_inference(maxv, out);
    uart_print("[PRE-T2] max127  in=[127,127,127]        NPU out=[%d,%d]  cy=%lu\r\n",
               (int)out[0], (int)out[1], (unsigned long)last_infer_cy);

    int8_t minv[3] = {-128, -128, -128};
    (void)run_inference(minv, out);
    uart_print("[PRE-T3] min128  in=[-128,-128,-128]     NPU out=[%d,%d]  cy=%lu\r\n",
               (int)out[0], (int)out[1], (unsigned long)last_infer_cy);

    int8_t zp_in[3] = {45, 45, 45};
    (void)run_inference(zp_in, out);
    uart_print("[PRE-T4] zp=45   in=[45,45,45]           NPU out=[%d,%d]  cy=%lu\r\n",
               (int)out[0], (int)out[1], (unsigned long)last_infer_cy);

    /* PRE-T5: memcpy sonrası in_ptr ne içerir + dünya gerçek input adresi (0x34270210) ne içerir? */
    int8_t pattern[3] = {0x12, 0x34, 0x56};
    (void)run_inference(pattern, out);
    uint8_t *ip = (uint8_t*)s_inputs[0];
    /* network.c'de input gerçek adresi: 0x34270000 + 528 = 0x34270210 */
    volatile uint8_t *REAL_IN = (volatile uint8_t*)0x34270210UL;
    mcu_cache_invalidate_range(0x34270200UL, 0x34270240UL);
    uart_print("[PRE-T5] pat=[0x12,0x34,0x56]  in_ptr@0x%08lx after=[0x%02x,0x%02x,0x%02x]  REAL_IN@0x34270210=[0x%02x,0x%02x,0x%02x]  NPU out=[%d,%d]  cy=%lu\r\n",
               (unsigned long)ip, ip[0], ip[1], ip[2],
               REAL_IN[0], REAL_IN[1], REAL_IN[2],
               (int)out[0], (int)out[1], (unsigned long)last_infer_cy);

    /* === HARDCODED 0x34270210 WRITE TEST ===
       Hipotez: STAI get_inputs scratch adresi (0x34270000) dönüyor, gerçek input 0x34270210.
       Direct write 0x34270210, cache flush 32-byte aligned, NPU run, output oku. */
    uart_print("\r\n=== HARDCODED 0x34270210 WRITE TEST ===\r\n");
    volatile uint8_t *HW_IN  = (volatile uint8_t *)0x34270210UL;
    volatile uint8_t *HW_OUT = (volatile uint8_t *)0x34270200UL;
    /* Sırasıyla 3 farklı input dene */
    int8_t hw_tests[3][3] = {
      { 0,    0,   0 },           /* zero */
      { 127, 127, 127 },          /* max */
      { 79,   46,  34 },          /* T0 Python ref: should give [127,-128] */
    };
    const char *hw_labels[3] = { "zero", "max127", "T0py" };
    for (int k = 0; k < 3; k++) {
      /* 1) Output buffer sentinel (NPU yazdı mı kontrol) */
      HW_OUT[0] = 0xCC; HW_OUT[1] = 0xCC;
      mcu_cache_clean_range(0x34270200UL, 0x34270220UL);  /* aligned 32 byte */
      /* 2) Input write — direct (volatile, cache by-pass değil ama immediate visible) */
      HW_IN[0] = (uint8_t)hw_tests[k][0];
      HW_IN[1] = (uint8_t)hw_tests[k][1];
      HW_IN[2] = (uint8_t)hw_tests[k][2];
      /* 3) Cache flush aligned 32 byte for 0x34270200..0x34270220 (output+input area) */
      mcu_cache_clean_range(0x34270200UL, 0x34270240UL);
      npu_cache_clean_invalidate_range(0x34270200UL, 0x34270240UL);
      /* 4) NPU run */
      uint32_t t0 = DWT->CYCCNT;
      stai_return_code rc = stai_network_run(s_net, STAI_MODE_SYNC);
      last_infer_cy = DWT->CYCCNT - t0;
      /* 5) Output cache invalidate */
      npu_cache_invalidate();
      mcu_cache_invalidate_range(0x34270200UL, 0x34270240UL);
      uart_print("[HW-T%d] %s in_write=[%d,%d,%d] HW_IN_post=[0x%02x,0x%02x,0x%02x] HW_OUT=[%d,%d] rc=%d cy=%lu\r\n",
                 k, hw_labels[k],
                 (int)hw_tests[k][0], (int)hw_tests[k][1], (int)hw_tests[k][2],
                 HW_IN[0], HW_IN[1], HW_IN[2],
                 (int)(int8_t)HW_OUT[0], (int)(int8_t)HW_OUT[1],
                 (int)rc, (unsigned long)last_infer_cy);
    }
  }
  uart_print("[PRECHECK-DONE] Test'lerin output'u FARKLI ise NPU input goruyor, AYNI ise input ulasmıyor\r\n");

  uart_print("\r\nHypothesis A: NPU output dim order reversed (NPU out[0]=Anomaly Py out[0]=Normal)\r\n");
  uart_print("Hypothesis B: Input feature order swapped (T,H,CO vs CO,H,T)\r\n");
  uart_print("Each test row: NPU raw output [n0,n1], Py ref [pn,pa], match analysis.\r\n\r\n");

  int agree_direct = 0;       /* NPU[0],NPU[1] == Py[0],Py[1] */
  int agree_swap   = 0;       /* NPU[1],NPU[0] == Py[0],Py[1] */
  int agree_argmax_direct = 0;
  int agree_argmax_swap   = 0;
  int npu_arg_distribution[2] = {0, 0};

  for (uint32_t k = 0; k < ANOMALY_DEEP_NUM; k++) {
    /* Quant input — main.c'nin standart preprocess_input ile aynı */
    float t = anomaly_deep_inputs[k][0];
    float h = anomaly_deep_inputs[k][1];
    float c = anomaly_deep_inputs[k][2];
    /* Normal sıralama: T, H, CO (sensor_coeffs.h ile uyumlu) */
    int8_t in3[3];
    in3[0] = anomaly_deep_qinputs[k][0];   /* Python ile birebir quant kullan */
    in3[1] = anomaly_deep_qinputs[k][1];
    in3[2] = anomaly_deep_qinputs[k][2];
    int8_t out[8];
    (void)run_inference(in3, out);

    int8_t n0 = out[0], n1 = out[1];
    int p0 = anomaly_deep_ref_out[k][0], p1 = anomaly_deep_ref_out[k][1];
    int npu_arg = (n1 > n0) ? 1 : 0;
    int py_arg  = (int)anomaly_deep_ref_argmax[k];

    /* Match analysis */
    int direct = (n0 == (int8_t)p0 && n1 == (int8_t)p1) ? 1 : 0;
    int swap   = (n1 == (int8_t)p0 && n0 == (int8_t)p1) ? 1 : 0;
    if (direct) agree_direct++;
    if (swap)   agree_swap++;
    if (npu_arg == py_arg)        agree_argmax_direct++;
    if ((1 - npu_arg) == py_arg)  agree_argmax_swap++;
    npu_arg_distribution[npu_arg]++;

    char st[12], sh[12], sp[12];
    fmt_float(st, sizeof(st), t, 2);
    fmt_float(sh, sizeof(sh), h, 2);
    fmt_float(sp, sizeof(sp), c, 4);
    uart_print("[DT%lu] T=%s H=%s CO=%s  q=[%d,%d,%d]  NPU=[%d,%d] arg=%d  Py=[%d,%d] arg=%d  direct=%d swap=%d cy=%lu\r\n",
               (unsigned long)k, st, sh, sp,
               (int)in3[0], (int)in3[1], (int)in3[2],
               (int)n0, (int)n1, npu_arg,
               p0, p1, py_arg,
               direct, swap, (unsigned long)last_infer_cy);
  }
  uart_print("\r\n[DEEP-SUMMARY] n=%u direct_byte_match=%d/%u swap_byte_match=%d/%u\r\n",
             (unsigned)ANOMALY_DEEP_NUM, agree_direct, (unsigned)ANOMALY_DEEP_NUM,
             agree_swap, (unsigned)ANOMALY_DEEP_NUM);
  uart_print("[DEEP-SUMMARY] argmax_direct=%d/%u argmax_swap=%d/%u\r\n",
             agree_argmax_direct, (unsigned)ANOMALY_DEEP_NUM,
             agree_argmax_swap, (unsigned)ANOMALY_DEEP_NUM);
  uart_print("[DEEP-SUMMARY] NPU arg distribution: 0=%d 1=%d\r\n",
             npu_arg_distribution[0], npu_arg_distribution[1]);

  /* Hipotez B test: input feature order ters çevir, NPU output tekrar al, karşılaştır */
  uart_print("\r\n=== HIPOTEZ B: input order reverse (CO,H,T) ===\r\n");
  int rev_agree_direct = 0;
  int rev_agree_swap   = 0;
  for (uint32_t k = 0; k < ANOMALY_DEEP_NUM; k++) {
    int8_t in3[3];
    in3[0] = anomaly_deep_qinputs[k][2];   /* CO */
    in3[1] = anomaly_deep_qinputs[k][1];   /* H */
    in3[2] = anomaly_deep_qinputs[k][0];   /* T */
    int8_t out[8];
    (void)run_inference(in3, out);

    int8_t n0 = out[0], n1 = out[1];
    int p0 = anomaly_deep_ref_out[k][0], p1 = anomaly_deep_ref_out[k][1];
    int direct = (n0 == (int8_t)p0 && n1 == (int8_t)p1) ? 1 : 0;
    int swap   = (n1 == (int8_t)p0 && n0 == (int8_t)p1) ? 1 : 0;
    if (direct) rev_agree_direct++;
    if (swap)   rev_agree_swap++;
    uart_print("[RV%lu] q_rev=[%d,%d,%d]  NPU=[%d,%d]  Py=[%d,%d]  direct=%d swap=%d\r\n",
               (unsigned long)k, (int)in3[0], (int)in3[1], (int)in3[2],
               (int)n0, (int)n1, p0, p1, direct, swap);
  }
  uart_print("[DEEP-SUMMARY-REV] rev_direct=%d/%u rev_swap=%d/%u\r\n",
             rev_agree_direct, (unsigned)ANOMALY_DEEP_NUM,
             rev_agree_swap, (unsigned)ANOMALY_DEEP_NUM);

  uart_print("\r\n[DEEP-TEST-DONE]\r\n");
#else
  uart_print("[DEEP-TEST] sadece anomaly_cnn icin desteklenir, model=%s\r\n", BENCH_MODEL);
#endif
}

/* === APP_MODE_IRL: BME280 sensör + 2-dk live inference loop
   Clean (default): sensör okumalarını normal kullan
   Dirty (kullanıcı manuel ayarlar): T 35°C+, H 90%+, P 1030+ gibi anormal değer
   Her 5 saniyede bir read + inference + UART log */
static void run_app_irl(void)
{
  uart_print("\r\n=== APP_MODE_IRL  model=%s ===\r\n", BENCH_MODEL);
  uart_print("BME280 + 2 dakika live inference. Her 2 saniyede bir okur+inference.\r\n");
  uart_print("Clean: sensör normal. Dirty: kullanıcı manuel anormal koşul (sıcak hava/yüksek nem/...).\r\n\r\n");

  uint32_t start_ms = HAL_GetTick();
  uint32_t iter = 0;
  while ((HAL_GetTick() - start_ms) < 120000U) {  /* 2 dakika */
    iter++;
    BME280_Data bme;
    if (g_bme_bus == NULL || BME280_Read(g_bme_bus, &bme) != HAL_OK) {
      uart_print("[IRL%lu] BME280 read FAIL\r\n", (unsigned long)iter);
      HAL_Delay(2000);
      continue;
    }
    float third;
#if IS_ANOMALY
    third = A_CO_FIXED;
#else
    third = bme.pressure;
#endif
    int8_t in3[3];
    preprocess_input(bme.temperature, bme.humidity, third, in3);
    int8_t out[8];
    (void)run_inference(in3, out);
    int8_t best_v = out[0]; int best_i = 0;
    for (int i = 1; i < NUM_CLASSES; i++) {
      if (out[i] > best_v) { best_v = out[i]; best_i = i; }
    }
    char st[12], sh[12], sp[12];
    fmt_float(st, sizeof(st), bme.temperature, 2);
    fmt_float(sh, sizeof(sh), bme.humidity, 2);
    fmt_float(sp, sizeof(sp), bme.pressure, 2);
#if IS_ANOMALY
    const char *label = (best_i == 0) ? "Normal" : "Anomali";
#else
    const char *wlabels[4] = {"Sunny","Rainy","Cloudy","Snowy"};
    const char *label = wlabels[best_i % 4];
#endif
    uart_print("[IRL%lu] t=%lu T=%s H=%s P=%s  q=[%d,%d,%d]  out=[%d,%d,%d,%d] arg=%d pct=%u  %s  cy=%lu\r\n",
               (unsigned long)iter, (unsigned long)((HAL_GetTick()-start_ms)/1000U),
               st, sh, sp,
               (int)in3[0], (int)in3[1], (int)in3[2],
               (int)out[0], (int)out[1], (int)out[2], (int)out[3],
               best_i, (unsigned)int8_to_pct(best_v), label,
               (unsigned long)last_infer_cy);
    HAL_Delay(2000);
  }
  uart_print("[IRL-DONE] %lu iterations in %lu seconds\r\n",
             (unsigned long)iter, (unsigned long)((HAL_GetTick()-start_ms)/1000U));
}

static void MX_GPIO_Init(void)
{
  __HAL_RCC_GPIOA_CLK_ENABLE();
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

/* I2C1 — PH9 (SCL), PC1 (SDA), AF4. GPIO+clock HAL_I2C_MspInit (msp.c).
   Timing 0x10707DBC = STM32H7 PCLK=120MHz/100kHz değeri; STM32N6 PCLK1 varsayılan
   olarak ~200MHz cinsinden, bus daha hızlı (~167kHz) çıkar ama BME280 toleranslıdır. */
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

/* I2C2 — PB10 (SCL), PB11 (SDA), AF4. GPIO+clock HAL_I2C_MspInit (msp.c).
   Kullanıcı physical wiring belirsiz — her iki bus tara, BME280 hangisindeyse onu kullan. */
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
