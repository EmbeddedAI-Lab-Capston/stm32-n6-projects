/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "app_x-cube-ai.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "mel_features.h"
#include "ll_aton_runtime.h"
#include "ll_aton.h"
#include "network.h"
#include "npu_cache.h"
#include "mcu_cache.h"
/* CPU runtime — weights .rodata segment'inde (network_data.c), runtime memcpy yok */
#include "ATON.h"   /* NPU register makroları — dump_npu_state için */
#define KWS_CPU_BUILD 1
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
/* PCM ping-pong: 32 kHz stereo, 100 ms per buffer -> 3200 int32 per buffer */
#define PCM_HALF_INT32    3200U

#define KWS_MODE_TEST       0
#define KWS_MODE_BENCHMARK  1
#define KWS_MODE            KWS_MODE_TEST

#define MIC_DIAG            1

#define BENCH_N           20U
#define BENCH_MODEL       "kws_tcresnet_direct_int8"
#define BENCH_ARCH        "TC-ResNet-CPU"
#define BENCH_DATASET     "SpeechCommandsV2"
#define BENCH_BOARD       "STM32N657X0"
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
CACHEAXI_HandleTypeDef hcacheaxi;

UART_HandleTypeDef hlpuart1;

SAI_HandleTypeDef hsai_BlockB1;
DMA_HandleTypeDef handle_GPDMA1_Channel0;

/* USER CODE BEGIN PV */
/* === KWS NPU SELFTEST TOGGLE ===
   1: Self-test modu — boot sonrası 6 referans mel vektörünü doğrudan NPU'ya verir,
   sonuçları UART'ta basar ve while(1){} ile durur. Mikrofon hattı çalışmaz.
   0: Normal mod — proje birebir eski mikrofon→mel→NPU akışında çalışır.
   BENCH mode'a geçtiğimizde 0 yap, kws_npu_bench() çağrılır. */
#define KWS_NPU_SELFTEST 0

/* Tek vektör testi: -1 = tüm 6 vektör + cold restart döngüsü (normal mod)
   >= 0  = SADECE o indeksteki vektörü, cold restart OLMADAN (doğal I1 olarak) çalıştır.
   Kullanım: T0 için 0, T5 için 5 set et, ayrı ayrı flash'la, I1 çıktılarını karşılaştır.
   Amaç: soğuk ilk-run'ın input'a duyarlı olup olmadığını kesinleştirmek. */
#define KWS_SELFTEST_SINGLE_VECTOR -1

/* Polling pipeline — DMA silikon/board hatası nedeniyle iptal edildi
   (detay: STM32N6_DMA_DIAGNOSE_REPORT.md, PORT_REPORT.md §11).
   Tek buffer, HAL_SAI_Receive blocking ile 32 kHz × 2ch okuma. */
static int32_t pcm_chunk[PCM_HALF_INT32];

static int8_t mel_buf[MEL_N_FRAMES][MEL_N_MELS];

/* run_inference NPU output'unun 12 byte'ını buraya kopyalar (self-test için
   dışarı expose). Hesaplama mantığına dokunmaz, sadece kopya. */
static int8_t g_last_npu_output[12];

/* H1 input layout test: 0 = direct memcpy ((101,40)),  1 = transpose ((40,101)) */
uint8_t g_test_input_layout = 0;

static const char *const kws_labels[12] = {
    "yes","no","up","down","left","right","on","off","stop","go","_unknown_","_silence_"
};

LL_ATON_DECLARE_NAMED_NN_INSTANCE_AND_INTERFACE(Default)

static uint32_t last_infer_cycles = 0;

#if KWS_MODE == KWS_MODE_BENCHMARK
static uint32_t bench_preproc_cy[BENCH_N];
static uint32_t bench_infer_cy[BENCH_N];
static uint32_t bench_idx  = 0;
static uint8_t  bench_done = 0;
#endif

#if MIC_DIAG
static uint64_t diag_sumL2 = 0, diag_sumR2 = 0;
static int32_t  diag_pkL_p = 0, diag_pkL_n = 0;
static int32_t  diag_pkR_p = 0, diag_pkR_n = 0;
static uint32_t diag_n     = 0;
static uint32_t diag_push  = 0;
#endif

/* === LL_Streng_Wait genişletilmiş tanı (ll_aton.c'de tanımlı) === */
extern volatile uint32_t g_wait_diag_valid;
extern volatile uint32_t g_wait_diag_mask;
extern volatile uint32_t g_wait_diag_clkctrl;
extern volatile uint32_t g_wait_diag_agates0;
extern volatile uint32_t g_wait_diag_agates1;
extern volatile uint32_t g_wait_diag_bgates;
extern volatile uint32_t g_wait_diag_intctrl;
extern volatile uint32_t g_wait_diag_streng_ctrl[10];
extern volatile uint32_t g_wait_diag_convacc_ctrl[4];
extern volatile uint32_t g_wait_diag_arith_ctrl[4];
extern volatile uint32_t g_wait_last_mask;
extern volatile uint32_t g_wait_last_iters;
extern volatile uint32_t g_wait_last_exit_running;

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
static void MX_GPIO_Init(void);
static void MX_GPDMA1_Init(void);
static void MX_SAI1_Init(void);
static void MX_LPUART1_UART_Init(void);
static void MX_CACHEAXI_Init(void);
/* USER CODE BEGIN PFP */
void uart_print(const char *fmt, ...);  /* extern — ll_aton.c trace prints için */
static int  fmt_float(char *out, int out_sz, float v, int decimals);
static void npu_runtime_init(void);
static void run_inference(void);
#if MIC_DIAG
static void mic_diag_feed(const int32_t *p, uint32_t n_int32);
#endif
#if KWS_MODE == KWS_MODE_BENCHMARK
static void bench_collect(void);
static void bench_print(void);
#endif
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
static int fmt_float(char *out, int out_sz, float v, int decimals)
{
  if (out_sz < 2) return 0;
  int idx = 0;
  if (v < 0.0f) { out[idx++] = '-'; v = -v; }
  long long ip = (long long)v;
  float frac = v - (float)ip;
  char tmp[24]; int t = 0;
  if (ip == 0) {
    tmp[t++] = '0';
  } else {
    while (ip > 0 && t < (int)sizeof(tmp)) { tmp[t++] = (char)('0' + ip % 10); ip /= 10; }
  }
  while (t > 0 && idx < out_sz - 1) out[idx++] = tmp[--t];
  if (decimals > 0 && idx < out_sz - 1) {
    out[idx++] = '.';
    for (int i = 0; i < decimals && idx < out_sz - 1; i++) {
      frac *= 10.0f;
      int d = (int)frac;
      if (d > 9) d = 9;
      if (d < 0) d = 0;
      out[idx++] = (char)('0' + d);
      frac -= d;
    }
  }
  out[idx] = '\0';
  return idx;
}

/* CLEAN modunda boot/diagnostic UART trafiğini suppress için global flag.
   Boot başında 1 set edilir (KWS_CPU_IRL_CLEAN ise). kws_cpu_irl_loop entry
   doğrudan HAL_UART_Transmit ile bypass eder, sadece etiketler düşer. */
volatile uint8_t g_uart_silent = 0;

void uart_print(const char *fmt, ...)
{
  if (g_uart_silent) return;
  char buf[256];
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  if (n <= 0) return;
  if (n > (int)sizeof(buf)) n = sizeof(buf);
  HAL_UART_Transmit(&hlpuart1, (uint8_t *)buf, (uint16_t)n, 200);
}

/* === DIAGNOSTIC HELPERS ===
   Geniş kapsamlı debug için. State'e dokunmaz, sadece okur+yazdırır. */

/* NPU/cache global state snapshot.
   ATON_CLKCTRL/INTCTRL register'ları üzerinden NPU saatlerini ve interrupt
   controller durumunu raporlar. CACHEAXI register'larını (CR1, SR) raw oku.
   CPU D-cache enable bit ve RAMCFG_SRAM5 durumu da bu çıktıda var. */
static void dump_npu_state(const char *tag)
{
  uint32_t clkctrl = ATON_CLKCTRL_CTRL_GET(0);
  uint32_t agates0 = ATON_CLKCTRL_AGATES0_GET(0);
  uint32_t agates1 = 0;
#ifdef ATON_CLKCTRL_AGATES1_OFFSET
  agates1 = ATON_CLKCTRL_AGATES1_GET(0);
#endif
  uint32_t bgates  = ATON_CLKCTRL_BGATES_GET(0);
  uint32_t intctrl = ATON_INTCTRL_CTRL_GET(0);
  uint32_t cax_cr1 = CACHEAXI->CR1;
  uint32_t cax_sr  = CACHEAXI->SR;
  uint32_t scb_ccr = SCB->CCR;
  uint32_t sram5_cr = RAMCFG_SRAM5_AXI->CR;

  uart_print("[NPU %s] CLKCTRL=%08lx AGATES0=%08lx AGATES1=%08lx BGATES=%08lx INTCTRL=%08lx\r\n",
             tag, (unsigned long)clkctrl, (unsigned long)agates0,
             (unsigned long)agates1, (unsigned long)bgates, (unsigned long)intctrl);
  uart_print("[NPU %s] CACHEAXI.CR1=%08lx SR=%08lx | SCB.CCR=%08lx (DC=%lu IC=%lu) | RAMCFG5.CR=%08lx\r\n",
             tag, (unsigned long)cax_cr1, (unsigned long)cax_sr,
             (unsigned long)scb_ccr,
             (unsigned long)((scb_ccr >> SCB_CCR_DC_Pos) & 1U),
             (unsigned long)((scb_ccr >> SCB_CCR_IC_Pos) & 1U),
             (unsigned long)sram5_cr);
}

/* 16-byte hex dump. invalidate=1 ise yazdırmadan önce CPU D-cache invalidate
   yapar (NPU yazıp CPU okuduğu shared bölgeler için zorunlu).
   AXISRAM5 CPU-cacheable; bu invalidate olmadan cache'te kalmış eski değer okunur. */
static void dump_hex16(const char *label, uint32_t addr, int invalidate)
{
  if (invalidate) {
    const uint32_t end = (addr + 16U + 31U) & ~31U;
    const uint32_t st  = addr & ~31U;
    mcu_cache_invalidate_range(st, end);
  }
  const volatile uint8_t *p = (const volatile uint8_t *)addr;
  uart_print("[HEX] %s @%08lx = %02x %02x %02x %02x %02x %02x %02x %02x  %02x %02x %02x %02x %02x %02x %02x %02x\r\n",
             label, (unsigned long)addr,
             p[0],p[1],p[2],p[3],p[4],p[5],p[6],p[7],
             p[8],p[9],p[10],p[11],p[12],p[13],p[14],p[15]);
}

/* mel_buf 32-bit FNV-1a checksum — input determinism için */
static uint32_t mel_checksum(void)
{
  const uint8_t *p = (const uint8_t *)mel_buf;
  uint32_t h = 0x811c9dc5U;
  for (size_t i = 0; i < sizeof(mel_buf); i++) {
    h ^= p[i];
    h *= 0x01000193U;
  }
  return h;
}

/* WDIAG snapshot dump. mask!=0 ve immediate-exit gerçekleşmişse ll_aton.c bu
   bayrağı kaldırır; biz print + clear yaparız. */
static void wdiag_print_and_clear(uint32_t epoch_n)
{
  if (!g_wait_diag_valid) return;
  uart_print("[WDIAG EP%lu] mask=%08lx CLKCTRL=%08lx AGATES0=%08lx AGATES1=%08lx BGATES=%08lx INTCTRL=%08lx\r\n",
             (unsigned long)epoch_n,
             (unsigned long)g_wait_diag_mask,
             (unsigned long)g_wait_diag_clkctrl,
             (unsigned long)g_wait_diag_agates0,
             (unsigned long)g_wait_diag_agates1,
             (unsigned long)g_wait_diag_bgates,
             (unsigned long)g_wait_diag_intctrl);
  uart_print("  STRENG[0..9]:");
  for (int i = 0; i < 10; i++)
    uart_print(" %d=%08lx", i, (unsigned long)g_wait_diag_streng_ctrl[i]);
  uart_print("\r\n  CONVACC[0..3]: 0=%08lx 1=%08lx 2=%08lx 3=%08lx\r\n",
             (unsigned long)g_wait_diag_convacc_ctrl[0],
             (unsigned long)g_wait_diag_convacc_ctrl[1],
             (unsigned long)g_wait_diag_convacc_ctrl[2],
             (unsigned long)g_wait_diag_convacc_ctrl[3]);
  uart_print("  ARITH[0..3]: 0=%08lx 1=%08lx 2=%08lx 3=%08lx\r\n",
             (unsigned long)g_wait_diag_arith_ctrl[0],
             (unsigned long)g_wait_diag_arith_ctrl[1],
             (unsigned long)g_wait_diag_arith_ctrl[2],
             (unsigned long)g_wait_diag_arith_ctrl[3]);
  /* Bit decode rehberi: STRENG CTRL — bit0=EN, bit31=RUNNING.
                       CONVACC/ARITH CTRL — bit0=EN. */
  g_wait_diag_valid = 0;
}

/* ===== STAI runtime (atonn v1.1.3-262, STEdgeAI 4.0.0) ===== */
#include "stai.h"
#include "stai_network.h"

STAI_NETWORK_CONTEXT_DECLARE(stai_net_ctx, STAI_NETWORK_CONTEXT_SIZE)
static stai_network *s_net = (stai_network *)stai_net_ctx;
static stai_ptr s_inputs[STAI_NETWORK_IN_NUM];
static stai_ptr s_outputs[STAI_NETWORK_OUT_NUM];
static stai_network_info s_info;

static void npu_runtime_init(void)
{
  /* CPU runtime: no NPU peripheral, no weight blob load. Weights .rodata. */
  uart_print("[CPU_BUILD] STAI v1.1.3 CPU SW runtime (no NPU)\r\n");

  /* STAI runtime + network init (boot-once with new API) */
  stai_return_code rc;
#if !KWS_CPU_BUILD
  rc = stai_runtime_init();
  uart_print("[STAI] runtime_init rc=%d\r\n", (int)rc);
#endif
  rc = stai_network_init(s_net);
  uart_print("[STAI] network_init rc=%d\r\n", (int)rc);
#if KWS_CPU_BUILD
  /* CPU build:
     1) input/output buffer'ları kullanıcı allocate eder, stai_network_set_inputs/outputs
        ile bağlar. (network.c init sırasında _inputs/_outputs NULL bırakır.)
     2) stai_network_get_info HAVE_NETWORK_INFO undef ile dışarıda, sizes makrolardan. */
  static int8_t s_cpu_input [STAI_NETWORK_IN_SIZE_BYTES]   __attribute__((aligned(16)));
  static int8_t s_cpu_output[STAI_NETWORK_OUT_SIZE_BYTES]  __attribute__((aligned(16)));
  static int8_t s_cpu_acts  [STAI_NETWORK_ACTIVATIONS_SIZE_BYTES] __attribute__((aligned(16)));
  stai_ptr cpu_in_arr  [STAI_NETWORK_IN_NUM]          = { (stai_ptr)s_cpu_input  };
  stai_ptr cpu_out_arr [STAI_NETWORK_OUT_NUM]         = { (stai_ptr)s_cpu_output };
  stai_ptr cpu_acts_arr[STAI_NETWORK_ACTIVATIONS_NUM] = { (stai_ptr)s_cpu_acts   };
  rc = stai_network_set_inputs (s_net, cpu_in_arr,   STAI_NETWORK_IN_NUM);
  uart_print("[STAI] set_inputs      rc=%d in_ptr=%p\r\n",  (int)rc, (void*)s_cpu_input);
  rc = stai_network_set_outputs(s_net, cpu_out_arr,  STAI_NETWORK_OUT_NUM);
  uart_print("[STAI] set_outputs     rc=%d out_ptr=%p\r\n", (int)rc, (void*)s_cpu_output);
  rc = stai_network_set_activations(s_net, cpu_acts_arr, STAI_NETWORK_ACTIVATIONS_NUM);
  uart_print("[STAI] set_activations rc=%d act_ptr=%p (size=%u)\r\n",
             (int)rc, (void*)s_cpu_acts, (unsigned)STAI_NETWORK_ACTIVATIONS_SIZE_BYTES);

  static stai_tensor s_cpu_in_tensors[STAI_NETWORK_IN_NUM];
  static stai_tensor s_cpu_out_tensors[STAI_NETWORK_OUT_NUM];
  memset(&s_info, 0, sizeof(s_info));
  memset(s_cpu_in_tensors, 0, sizeof(s_cpu_in_tensors));
  memset(s_cpu_out_tensors, 0, sizeof(s_cpu_out_tensors));
  s_cpu_in_tensors[0].size_bytes  = STAI_NETWORK_IN_SIZE_BYTES;
  s_cpu_out_tensors[0].size_bytes = STAI_NETWORK_OUT_SIZE_BYTES;
  s_info.n_inputs  = STAI_NETWORK_IN_NUM;
  s_info.n_outputs = STAI_NETWORK_OUT_NUM;
  s_info.inputs  = s_cpu_in_tensors;
  s_info.outputs = s_cpu_out_tensors;
#else
  stai_network_get_info(s_net, &s_info);
#endif
  uart_print("[STAI] n_in=%u n_out=%u flags=0x%lx\r\n",
             (unsigned)s_info.n_inputs, (unsigned)s_info.n_outputs,
             (unsigned long)s_info.flags);
  stai_size dummy;
  stai_network_get_inputs(s_net, s_inputs, &dummy);
  stai_network_get_outputs(s_net, s_outputs, &dummy);
  uart_print("[STAI] in[0]=%p out[0]=%p\r\n",
             (void*)s_inputs[0], (void*)s_outputs[0]);

  /* === H2: quantization parameter diagnose === */
  if (s_info.inputs[0].scale.size > 0 && s_info.inputs[0].zeropoint.size > 0) {
    /* Format float scale as raw 32-bit integer to avoid newlib-nano %f issues */
    union { float f; uint32_t u; } in_s, out_s;
    in_s.f  = s_info.inputs[0].scale.data[0];
    out_s.f = (s_info.outputs[0].scale.size > 0) ? s_info.outputs[0].scale.data[0] : 0.0f;
    int in_zp  = (int)s_info.inputs[0].zeropoint.data[0];
    int out_zp = (s_info.outputs[0].zeropoint.size > 0)
                  ? (int)s_info.outputs[0].zeropoint.data[0] : 0;
    uart_print("[QUANT] IN  scale=0x%08lx (f32 bits) zp=%d  fmt=%u shape_dims=%u\r\n",
               (unsigned long)in_s.u, in_zp,
               (unsigned)s_info.inputs[0].format,
               (unsigned)s_info.inputs[0].shape.size);
    uart_print("[QUANT] OUT scale=0x%08lx (f32 bits) zp=%d  fmt=%u shape_dims=%u\r\n",
               (unsigned long)out_s.u, out_zp,
               (unsigned)s_info.outputs[0].format,
               (unsigned)s_info.outputs[0].shape.size);
    /* Reference (old runtime test vectors quantized with):
       input  scale=0.021429017 (0x3CAFA32D) zp=-44
       output scale=0.00390625  (0x3B800000) zp=-128 */
    uart_print("[QUANT] REF IN  scale=0x3CAFA32D zp=-44\r\n");
    uart_print("[QUANT] REF OUT scale=0x3B800000 zp=-128\r\n");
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

  /* NPU IRQs (STAI SYNC mode uses polling internally; IRQs harmless) */
  HAL_NVIC_SetPriority(NPU0_IRQn, 5, 0); HAL_NVIC_EnableIRQ(NPU0_IRQn);
  HAL_NVIC_SetPriority(NPU1_IRQn, 5, 0); HAL_NVIC_EnableIRQ(NPU1_IRQn);
  HAL_NVIC_SetPriority(NPU2_IRQn, 5, 0); HAL_NVIC_EnableIRQ(NPU2_IRQn);
  HAL_NVIC_SetPriority(NPU3_IRQn, 5, 0); HAL_NVIC_EnableIRQ(NPU3_IRQn);
}

static void run_inference(void)
{
  static uint32_t infer_call = 0;
  infer_call++;
  int v = 1;  /* TÜM inference verbose — kapsamlı diag turu */

  uart_print("\r\n---- [I%lu] ENTER run_inference ----\r\n", (unsigned long)infer_call);
  dump_npu_state("PRE-INIT");

  /* STAI: boot-time inited. Get buffer info from cached s_info / s_inputs / s_outputs */
  uint8_t *in_ptr  = (uint8_t *)s_inputs[0];
  uint8_t *out_ptr = (uint8_t *)s_outputs[0];
  uint32_t in_len  = (uint32_t)s_info.inputs[0].size_bytes;
  uint32_t out_len = (uint32_t)s_info.outputs[0].size_bytes;
  if (!in_ptr || !out_ptr) {
    uart_print("[I%lu] !!! STAI buf NULL\r\n", (unsigned long)infer_call);
    return;
  }
  dump_npu_state("POST-INIT");
  uart_print("[I%lu] BUF in_ptr=%p in_len=%lu  out_ptr=%p out_len=%lu  mel_buf=%p sizeof=%u\r\n",
             (unsigned long)infer_call, (void*)in_ptr, (unsigned long)in_len,
             (void*)out_ptr, (unsigned long)out_len,
             (void*)mel_buf, (unsigned)sizeof(mel_buf));

  uint32_t copy_len = (in_len < sizeof(mel_buf)) ? in_len : sizeof(mel_buf);

  /* === Pre-memcpy state of regions of interest === */
  uint32_t mel_sum = mel_checksum();
  uart_print("[I%lu] mel_checksum=%08lx (input deterministik mi)\r\n",
             (unsigned long)infer_call, (unsigned long)mel_sum);
  {
    const int8_t *mb = (const int8_t *)mel_buf;
    uart_print("[I%lu] mel first8=[%d,%d,%d,%d,%d,%d,%d,%d] last8=[%d,%d,%d,%d,%d,%d,%d,%d]\r\n",
               (unsigned long)infer_call,
               (int)mb[0],(int)mb[1],(int)mb[2],(int)mb[3],
               (int)mb[4],(int)mb[5],(int)mb[6],(int)mb[7],
               (int)mb[sizeof(mel_buf)-8],(int)mb[sizeof(mel_buf)-7],(int)mb[sizeof(mel_buf)-6],(int)mb[sizeof(mel_buf)-5],
               (int)mb[sizeof(mel_buf)-4],(int)mb[sizeof(mel_buf)-3],(int)mb[sizeof(mel_buf)-2],(int)mb[sizeof(mel_buf)-1]);
  }
  dump_hex16("IN  pre-memcpy ", (uint32_t)in_ptr,  1);
  dump_hex16("OUT pre-memset ", (uint32_t)out_ptr, 1);

  /* 3. mel → input buffer (H1 transpose test).
     g_test_input_layout: 0 = direct memcpy (assume [101][40] = (h,c) matches network)
                          1 = transpose (h,c)->(c,h): in_ptr[m*101 + t] = mel_buf[t*40 + m] */
  extern uint8_t g_test_input_layout;
  if (g_test_input_layout == 0) {
    memcpy(in_ptr, mel_buf, copy_len);
  } else {
    /* Transpose mel_buf[101][40] -> in_ptr[40][101] */
    const int8_t *src = (const int8_t *)mel_buf;
    int8_t *dst = (int8_t *)in_ptr;
    for (int t = 0; t < 101; t++) {
      for (int m = 0; m < 40; m++) {
        dst[m * 101 + t] = src[t * 40 + m];
      }
    }
    uart_print("[I%lu] LAYOUT=TRANSPOSE (40,101)\r\n", (unsigned long)infer_call);
  }

  /* 4. Output pre-paint test (NPU yazıyor mu kontrol için) */
  memset(out_ptr, 0xDE, out_len);

  /* 5. Cache coherency — CPU yazdı, NPU okuyacak.
        CPU D-cache CLEAN (mcu_*) → veriler RAM'e iner.
        NPU CACHEAXI INVALIDATE (npu_*) → NPU sonraki okumada RAM'den alır. */
  {
    const uint32_t in_end  = ((uint32_t)in_ptr  + copy_len + 31U) & ~31U;
    const uint32_t out_end = ((uint32_t)out_ptr + out_len  + 31U) & ~31U;
    mcu_cache_clean_range((uint32_t)in_ptr,  in_end);
    mcu_cache_clean_range((uint32_t)out_ptr, out_end);
  }
  npu_cache_clean_invalidate_range((uint32_t)in_ptr, (uint32_t)in_ptr + copy_len);
  npu_cache_clean_invalidate_range((uint32_t)out_ptr, (uint32_t)out_ptr + out_len);

  /* Doğrulama: in_ptr ve out_ptr cache flush sonrası RAM'de hangi içeriği taşıyor */
  dump_hex16("IN  post-clean ", (uint32_t)in_ptr,  1);
  dump_hex16("OUT post-paint ", (uint32_t)out_ptr, 1);

  dump_npu_state("PRE-RUN");

  /* STAI single-call sync run (replaces 19-epoch LL_ATON_RT_RunEpochBlock loop) */
  uint32_t t0 = DWT->CYCCNT;
  stai_return_code stai_rc = stai_network_run(s_net, STAI_MODE_SYNC);
  last_infer_cycles = DWT->CYCCNT - t0;
  uart_print("[STAI_RUN] rc=%d cy=%lu (single sync call, internal 14-epoch loop)\r\n",
             (int)stai_rc, (unsigned long)last_infer_cycles);
  (void)v;
  dump_npu_state("POST-RUN");

  /* 7. Cache coherency — NPU yazdı, CPU okuyacak. */
  npu_cache_invalidate();
  {
    const uint32_t out_end = ((uint32_t)out_ptr + out_len + 31U) & ~31U;
    mcu_cache_invalidate_range((uint32_t)out_ptr, out_end);
  }
  dump_hex16("OUT post-NPU   ", (uint32_t)out_ptr, 0);

  /* 8. Output read + argmax + all_DE check */
  int8_t *out = (int8_t *)out_ptr;
  uint32_t n = (out_len < 12U) ? out_len : 12U;
  int8_t best_val = -128;
  int     best_idx = 0;
  int     all_de = 1;
  for (uint32_t i = 0; i < n; i++) {
    if (out[i] > best_val) { best_val = out[i]; best_idx = (int)i; }
    if ((uint8_t)out[i] != 0xDE) all_de = 0;
  }

  /* Self-test için 12 byte'ı dışarı kopyala (hesaplama mantığına dokunmaz) */
  for (uint32_t i = 0; i < n; i++) g_last_npu_output[i] = out[i];
  for (uint32_t i = n; i < 12U; i++) g_last_npu_output[i] = 0;

  uart_print("[L%lu] yes=%d no=%d up=%d down=%d left=%d right=%d on=%d off=%d stop=%d go=%d unk=%d sil=%d  cy=%lu all_DE=%d\r\n",
             (unsigned long)infer_call,
             (int)out[0], (int)out[1], (int)out[2], (int)out[3],
             (int)out[4], (int)out[5], (int)out[6], (int)out[7],
             (int)out[8], (int)out[9], (int)out[10], (int)out[11],
             (unsigned long)last_infer_cycles, all_de);

  /* STAI: deinit happens at shutdown, not per-call */

  if (best_idx < 10 && best_val < -51) return;

#if KWS_MODE == KWS_MODE_BENCHMARK
  uint32_t pct = (uint32_t)(((int32_t)best_val + 128) * 100 / 256);
  uart_print("[KWS] %s  %u%%\r\n", kws_labels[best_idx], (unsigned)pct);
#else
  uart_print("%s\r\n", kws_labels[best_idx]);
#endif
}

/* DMA RxCpltCallback polling refactor sırasında kaldırıldı —
   HAL_SAI_Receive (blocking) callback kullanmıyor.
   Detay: STM32N6_DMA_DIAGNOSE_REPORT.md §10. */

#if KWS_NPU_SELFTEST
/* Header auto-generated, [101][40] flat initializer kullanıyor (geçerli C ama
   GCC -Wmissing-braces uyarısı veriyor). Sadece include sırasında bastır. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-braces"
#include "kws_npu_test_vectors.h"
#pragma GCC diagnostic pop

/* Her inference'tan önce çağrılır: NPU peripheral reset + weight reload +
   cache + runtime — I1 ile tamamen aynı soğuk-başlatma durumunu üretir.
   Hipotez: ikinci ve sonraki inference'larda STREAM engine CTRL.RUNNING bit
   stuck-clear kalıyor; bu hard reset sonraki epoch'ların bunu temizleyip
   temizlemediğini ortaya koyar. */
static void npu_cold_restart(void)
{
  uart_print("\r\n==== COLD RESTART (STAI v1.1.3) ====\r\n");
  dump_npu_state("PRE-COLD");

  /* 1. NPU peripheral reset */
  __HAL_RCC_NPU_FORCE_RESET();
  __HAL_RCC_NPU_RELEASE_RESET();
  dump_npu_state("POST-NPU-RST");

  /* 2. AXISRAM6 clock + RAMCFG wake */
  __HAL_RCC_AXISRAM6_MEM_CLK_ENABLE();
  RAMCFG_SRAM6_AXI->CR &= ~RAMCFG_CR_SRAMSD;
  dump_npu_state("POST-RAM");

  /* 3. Weight reload to AXISRAM6 (NPU reset doesn't touch SRAM but be explicit) */
  npu_weights_axisram6_load();

  /* 4. CACHEAXI reinit + enable (new API) */
  npu_cache_enable_clocks_and_reset();
  npu_cache_enable();
  dump_npu_state("POST-CACHE");

  /* 5. LL_ATON_Init (called internally by STAI runtime but harmless to re-do) */
  LL_ATON_Init();
  dump_npu_state("POST-ATON-INIT");

  /* Weight region RAM truth check (cache invalidate first) */
  dump_hex16("W base 0x34350000", 0x34350000UL, 1);
  uart_print("==== COLD RESTART DONE ====\r\n");
}

/* NPU sayısal doğrulama + cold-restart testi:
   Her inference'tan önce hard NPU reset yapılır (MX_X_CUBE_AI_Init + npu_runtime_init
   dizisi). Böylece tüm 6 vektör I1 ile aynı koşuldan başlar.
   Yorum rehberi (görev spesifikasyonundan):
   - cy ~9.65M + Conv2D_5_out 6 vektörde FARKLI + final'ler farklı → cold restart BUG CONFIRMATION + FIX
   - cy ~9.65M ama Conv2D_5_out 6'sında AYNI → input conv'a ulaşmıyor
   Conv2D_5_out adresi: 0x342E0000 + 36160 = 0x342E8D40
   (epoch 4: Conv2D_22_suboff_33 output, STRENG-3 → Conv2D_22 input; epoch 4'te
   yazılır, epoch 5'te okunur, sonraki epoch'lar tarafından üzerine yazılmaz) */
static void kws_npu_selftest(void)
{
  uart_print("\r\n=== KWS NPU SELFTEST (COLD-RESTART) START ===\r\n");

  /* === A: NPU WEIGHT BÖLGESİ HEX DUMP ===
     AXISRAM5 CPU-cacheable; cache invalidate ile oku ki RAM gerçeğini görelim.
     Eski "weights doğru" loglarımız aslında cache'i okuyordu → yanıltıcıydı. */
  dump_hex16("W base 0x342E0000",          0x342E0000UL, 1);
  dump_hex16("W conv5 0x342E4200 (Conv2D_5)", 0x342E4200UL, 1);

  /* Conv2D_5 (first conv) output probe address.
     network.c epoch 4: Conv2D_22_suboff_33_dma_init_out_0_4
       .addr_base = 0x342E0000, .offset_start = 36160
     Yazılır: epoch 4 (STRENG 3 output). Okunur: epoch 5 (Conv2D_22 input).
     Sonraki epoch'larda üzerine yazılmaz → run_inference() sonrası okunabilir. */
  #define CONV5_OUT_ADDR  ((volatile const uint8_t *)(0x342E0000UL + 36160U))

#if KWS_SELFTEST_SINGLE_VECTOR >= 0
  /* === TEK VEKTÖR MODU — doğal I1, cold restart YOK ===
     Hedef: T0 ve T5 için ayrı flash, output'ların farklı olup olmadığını kontrol et.
     Farklıysa NPU input-duyarlı ama cold_restart döngüsü bozuyor demek.
     Aynıysa input zaten conv'a ulaşmıyor (sorun daha önce). */
  {
    const uint32_t k = (uint32_t)(KWS_SELFTEST_SINGLE_VECTOR);
    uart_print("SV mode: vector %lu (no cold_restart)\r\n", (unsigned long)k);
    memcpy(mel_buf, kws_test_inputs[k], sizeof(mel_buf));
    run_inference();

    volatile const uint8_t *cv = CONV5_OUT_ADDR;
    uart_print("SV CONV5=[%02x %02x %02x %02x %02x %02x %02x %02x "
               "%02x %02x %02x %02x %02x %02x %02x %02x]\r\n",
               cv[0],cv[1],cv[2],cv[3],cv[4],cv[5],cv[6],cv[7],
               cv[8],cv[9],cv[10],cv[11],cv[12],cv[13],cv[14],cv[15]);

    const int8_t *out = g_last_npu_output;
    int8_t best_val = out[0]; int best_idx = 0;
    for (int i = 1; i < 12; i++) {
      if (out[i] > best_val) { best_val = out[i]; best_idx = i; }
    }
    const int8_t *in = (const int8_t *)mel_buf;
    uart_print("SV k=%lu cy=%lu in=[%d,%d,%d] exp=%d "
               "out=[%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d] argmax=%d\r\n",
               (unsigned long)k,
               (unsigned long)last_infer_cycles,
               (int)in[0], (int)in[1], (int)in[2],
               (int)kws_expected_argmax[k],
               (int)out[0], (int)out[1], (int)out[2], (int)out[3],
               (int)out[4], (int)out[5], (int)out[6], (int)out[7],
               (int)out[8], (int)out[9], (int)out[10], (int)out[11],
               best_idx);
  }
#else
  /* === 6 VEKTÖR × 2 LAYOUT (H1 transpose test) MODU === */
  int pass_count_direct = 0;
  int pass_count_transpose = 0;
  for (uint32_t k = 0; k < KWS_NUM_TEST_VECTORS; k++) {
   for (uint8_t layout = 0; layout < 2; layout++) {
    g_test_input_layout = layout;
    uart_print("\r\n--- VECTOR %lu / LAYOUT=%s ---\r\n",
               (unsigned long)k, layout == 0 ? "DIRECT" : "TRANSPOSE");

    /* 1) Her inference'tan önce cold restart — I1 ile aynı NPU state */
    npu_cold_restart();

    /* 2) Test vector'ünü mel_buf'a yaz */
    memcpy(mel_buf, kws_test_inputs[k], sizeof(mel_buf));

    /* 3) Normal inference (Init_Network → RunEpochBlock → DeInit_Network) */
    run_inference();

    /* 4) Conv2D_5 output + diğer probe noktaları — DAİMA CPU D-cache invalidate
          ile oku. AXISRAM5 CPU-cacheable olduğundan invalidate olmadan cache'te
          kalan eski (boot zamanındaki 0x00) değer görünür ve yalan söyler. */
    dump_hex16("CONV5_OUT  +36160", (uint32_t)CONV5_OUT_ADDR, 1);
    /* Activation pool muhtemel bölgeleri — boundary'lerini görmek için */
    dump_hex16("AP @0x342E6000",   0x342E6000UL, 1);
    dump_hex16("AP @0x342E6940",   0x342E6940UL, 1);  /* I1 A1 ARITH input gözlendi */
    dump_hex16("AP @0x342E6A70",   0x342E6A70UL, 1);  /* I1 in_ptr */
    dump_hex16("AP @0x342E6B80",   0x342E6B80UL, 1);  /* I1 out_ptr */
    dump_hex16("AP @0x342E8D40",   0x342E8D40UL, 1);  /* = CONV5_OUT_ADDR alias */
    /* Weight RAM gerçeği — bayat değil mi yine kontrol et */
    dump_hex16("W base 0x342E0000", 0x342E0000UL, 1);
    dump_hex16("W conv5 0x342E4200", 0x342E4200UL, 1);

    /* 5) run_inference 12 byte'ı g_last_npu_output'a kopyaladı */
    const int8_t *out = g_last_npu_output;

    /* 6) argmax */
    int8_t best_val = out[0];
    int     best_idx = 0;
    for (int i = 1; i < 12; i++) {
      if (out[i] > best_val) { best_val = out[i]; best_idx = i; }
    }
    int expected = (int)kws_expected_argmax[k];
    int pass = (best_idx == expected) ? 1 : 0;
    if (pass) {
      if (layout == 0) pass_count_direct++;
      else pass_count_transpose++;
    }

    /* 7) Sonuç satırı */
    const int8_t *in = (const int8_t *)mel_buf;
    uart_print("T%lu/%s cy=%lu in=[%d,%d,%d] exp=%d "
               "out=[%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d] argmax=%d %s\r\n",
               (unsigned long)k,
               layout == 0 ? "DIR" : "TRP",
               (unsigned long)last_infer_cycles,
               (int)in[0], (int)in[1], (int)in[2],
               expected,
               (int)out[0], (int)out[1], (int)out[2], (int)out[3],
               (int)out[4], (int)out[5], (int)out[6], (int)out[7],
               (int)out[8], (int)out[9], (int)out[10], (int)out[11],
               best_idx, pass ? "PASS" : "FAIL");
   } /* end layout loop */
  } /* end vector loop */

  uart_print("=== SUMMARY: DIRECT=%d/%d  TRANSPOSE=%d/%d ===\r\n",
             pass_count_direct, (int)KWS_NUM_TEST_VECTORS,
             pass_count_transpose, (int)KWS_NUM_TEST_VECTORS);
#endif /* KWS_SELFTEST_SINGLE_VECTOR */

  /* Çıktı sabit kalsın — normal döngü ezmesin. Yeni test için kart reset. */
  while (1) { __NOP(); }
}
#endif /* KWS_NPU_SELFTEST */

/* === KWS NPU BENCH (n=20 latency + 6-vector accuracy) ===
   Self-test'in sadeleştirilmiş, dump'sız sürümü. Bench mode'da çağrılır. */
#define KWS_NPU_BENCH 1

#if KWS_NPU_BENCH
#if (KWS_NPU_SELFTEST == 0)
/* Selftest header'ı zaten dahil etmemiş — bench için biz dahil edelim. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-braces"
#include "kws_npu_test_vectors.h"
#pragma GCC diagnostic pop
#endif

#define BENCH_N_SAMPLES   20U

/* sade-iteration: STAI run + cycle ölç, dump'sız. out[12] tampona kopyala. */
static uint32_t s_bench_last_cy = 0;
static stai_return_code run_inference_bench(int8_t out12[12])
{
  uint8_t *in_ptr  = (uint8_t *)s_inputs[0];
  uint8_t *out_ptr = (uint8_t *)s_outputs[0];
  uint32_t in_len  = (uint32_t)s_info.inputs[0].size_bytes;
  uint32_t out_len = (uint32_t)s_info.outputs[0].size_bytes;
  uint32_t copy_len = (in_len < sizeof(mel_buf)) ? in_len : sizeof(mel_buf);

  memcpy(in_ptr, mel_buf, copy_len);
#if !KWS_CPU_BUILD
  {
    const uint32_t in_end  = ((uint32_t)in_ptr  + copy_len + 31U) & ~31U;
    mcu_cache_clean_range((uint32_t)in_ptr, in_end);
  }
  npu_cache_clean_invalidate_range((uint32_t)in_ptr, (uint32_t)in_ptr + copy_len);
#endif

  uint32_t t0 = DWT->CYCCNT;
  stai_return_code rc = stai_network_run(s_net, STAI_MODE_SYNC);
  s_bench_last_cy = DWT->CYCCNT - t0;

#if !KWS_CPU_BUILD
  npu_cache_invalidate();
  {
    const uint32_t out_end = ((uint32_t)out_ptr + out_len + 31U) & ~31U;
    mcu_cache_invalidate_range((uint32_t)out_ptr, out_end);
  }
#endif
  uint32_t n = (out_len < 12U) ? out_len : 12U;
  for (uint32_t i = 0; i < n; i++) out12[i] = ((int8_t *)out_ptr)[i];
  for (uint32_t i = n; i < 12U; i++) out12[i] = 0;
  return rc;
}

static void kws_npu_bench(void)
{
  uart_print("\r\n=== KWS NPU BENCH START ===\r\n");
  uart_print("[BENCH] model=%s arch=%s board=%s n=%u cpu_hz_dwt=%lu\r\n",
             BENCH_MODEL, BENCH_ARCH, BENCH_BOARD,
             (unsigned)BENCH_N_SAMPLES, (unsigned long)SystemCoreClock);

  int8_t out12[12];

  /* Warm-up — ilk inference soğuk başlatma maliyetli olabilir, hesaba katma. */
  memcpy(mel_buf, kws_test_inputs[0], sizeof(mel_buf));
  (void)run_inference_bench(out12);
  uart_print("[BENCH] warmup cy=%lu\r\n", (unsigned long)s_bench_last_cy);

  /* n=20 ardışık inference, vector 0 sabit input. */
  uint32_t cy[BENCH_N_SAMPLES];
  for (uint32_t i = 0; i < BENCH_N_SAMPLES; i++) {
    memcpy(mel_buf, kws_test_inputs[0], sizeof(mel_buf));
    (void)run_inference_bench(out12);
    cy[i] = s_bench_last_cy;
    uart_print("[BENCH] i=%lu cy=%lu\r\n", (unsigned long)i, (unsigned long)cy[i]);
  }

  /* min/max/mean/std (sample). uint64_t accumulator overflow'a karşı emin. */
  uint32_t mn = cy[0], mx = cy[0];
  uint64_t sum = 0;
  for (uint32_t i = 0; i < BENCH_N_SAMPLES; i++) {
    if (cy[i] < mn) mn = cy[i];
    if (cy[i] > mx) mx = cy[i];
    sum += cy[i];
  }
  uint64_t mean = sum / BENCH_N_SAMPLES;
  uint64_t var_acc = 0;
  for (uint32_t i = 0; i < BENCH_N_SAMPLES; i++) {
    int64_t d = (int64_t)cy[i] - (int64_t)mean;
    var_acc += (uint64_t)(d * d);
  }
  uint64_t var_sample = var_acc / (BENCH_N_SAMPLES - 1U);
  uint64_t std_int = 0;
  while ((std_int + 1ULL) * (std_int + 1ULL) <= var_sample) std_int++;

  uart_print("[BENCH-SUMMARY] model=%s n=%u mean_cy=%lu std_cy=%lu min_cy=%lu max_cy=%lu hz=%lu\r\n",
             BENCH_MODEL, (unsigned)BENCH_N_SAMPLES,
             (unsigned long)mean, (unsigned long)std_int,
             (unsigned long)mn, (unsigned long)mx,
             (unsigned long)SystemCoreClock);

  /* Accuracy — 6 vector DIRECT layout, argmax-vs-expected. */
  g_test_input_layout = 0;
  int pass = 0;
  for (uint32_t k = 0; k < KWS_NUM_TEST_VECTORS; k++) {
    memcpy(mel_buf, kws_test_inputs[k], sizeof(mel_buf));
    (void)run_inference_bench(out12);
    int8_t best_val = out12[0];
    int best_idx = 0;
    for (int i = 1; i < 12; i++) {
      if (out12[i] > best_val) { best_val = out12[i]; best_idx = i; }
    }
    int exp = (int)kws_expected_argmax[k];
    int ok = (best_idx == exp);
    if (ok) pass++;
    uart_print("[ACC] T%lu exp=%d got=%d cy=%lu out=[%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d] %s\r\n",
               (unsigned long)k, exp, best_idx, (unsigned long)s_bench_last_cy,
               (int)out12[0],(int)out12[1],(int)out12[2],(int)out12[3],
               (int)out12[4],(int)out12[5],(int)out12[6],(int)out12[7],
               (int)out12[8],(int)out12[9],(int)out12[10],(int)out12[11],
               ok ? "PASS" : "FAIL");
  }
  uart_print("[ACC-SUMMARY] model=%s accuracy=%d/%d\r\n",
             BENCH_MODEL, pass, (int)KWS_NUM_TEST_VECTORS);

  uart_print("[BENCH-DONE]\r\n");
  while (1) { __NOP(); }
}
#endif /* KWS_NPU_BENCH */

/* === KWS CPU IRL TEST MODE ===
   PuTTY interaktif test: mic'i sürekli dinler, mel hazırsa CPU SW inference koşar,
   tahmin edilen etiketi UART'a yazar (kullanıcı PuTTY'de canlı görür).
   Confidence = (best_val + 128) * 100 / 256.
   'a' / 'A' karakteri → soft reset.
   Sadece KWS_CPU_BUILD ile birlikte kullanılır (mic SAI pipeline aktif). */
#define KWS_CPU_IRL_TEST 1  /* IRL kullanıcı interaktif; bench için 0 yap + rebuild */

/* KWS_CPU_IRL_CLEAN=1: sadece güçlü etiket göster (silence + _unknown_ filtreli).
   "yes deyince yes görelim" — daha temiz demo video için.
   conf >= 78% (best_val >= 70) eşik; idx 10 (_unknown_) ve 11 (_silence_) skip.
   0 = orijinal verbose IRL (her inference satır + out[12]). */
#define KWS_CPU_IRL_CLEAN  1

#if (KWS_CPU_BUILD && KWS_CPU_IRL_TEST)
#if KWS_CPU_IRL_CLEAN
/* CLEAN modu: uart_print suppress, direkt HAL_UART_Transmit ile sadece etiket yaz. */
static void clean_emit(const char *s)
{
  uint16_t n = (uint16_t)strlen(s);
  HAL_UART_Transmit(&hlpuart1, (uint8_t *)s, n, 100);
}
#endif

static void kws_cpu_irl_loop(void)
{
#if KWS_CPU_IRL_CLEAN
  /* Clean mod entry: tek satır banner, uart_print suppress halinde direkt UART. */
  clean_emit("\r\n=== KWS IRL CLEAN ===\r\n");
  clean_emit("Konusun: yes/no/up/down/left/right/on/off/stop/go ('a'=reset)\r\n\r\n");
#else
  uart_print("\r\n=== KWS CPU IRL TEST (PuTTY interactive) ===\r\n");
  uart_print("[IRL] model=%s arch=%s — konusun, etiket UART'a duser\r\n",
             BENCH_MODEL, BENCH_ARCH);
  uart_print("[IRL] 'a' = soft reset, ctrl-C kapatir loglar uart_logger ile yakalanabilir\r\n");
#endif

  int8_t out12[12];
  uint32_t iter = 0;
  uint32_t infer_n = 0;

  while (1) {
    iter++;

    /* 'a' karakteri → soft reset */
    {
      uint8_t rx;
      if (HAL_UART_Receive(&hlpuart1, &rx, 1, 0) == HAL_OK) {
        if (rx == 'a' || rx == 'A') {
          uart_print("\r\n[IRL] soft reset (a)...\r\n");
          HAL_Delay(50);
          NVIC_SystemReset();
        }
      }
    }

    /* SAI mic polling — 100 ms chunk (PCM_HALF_INT32 sample = 3200) */
    uint32_t got = 0;
    uint32_t t0 = HAL_GetTick();
    while (got < PCM_HALF_INT32 && (HAL_GetTick() - t0) < 200U) {
      if (hsai_BlockB1.Instance->SR & SAI_xSR_FREQ) {
        pcm_chunk[got++] = (int32_t)hsai_BlockB1.Instance->DR;
      }
    }
    if (got != PCM_HALF_INT32) {
      /* mic timeout, bir sonraki iter tekrar dene */
      continue;
    }

    /* Mel push, hazır olursa inference */
    int mel_ready = mel_features_push(pcm_chunk, PCM_HALF_INT32);
    if (!mel_ready) {
      continue;
    }
    mel_features_get(mel_buf);

    /* CPU SW inference */
    (void)run_inference_bench(out12);
    infer_n++;

    /* argmax + confidence */
    int8_t best_val = out12[0];
    int    best_idx = 0;
    for (int i = 1; i < 12; i++) {
      if (out12[i] > best_val) { best_val = out12[i]; best_idx = i; }
    }
    /* confidence = (best_val + 128) / 256 * 100 (int8 -> percent) */
    int conf_pct = (int)(((int32_t)best_val + 128) * 100 / 256);

#if KWS_CPU_IRL_CLEAN
    /* CLEAN mod: sadece güçlü VE belirgin etiket (silence + unknown + low-margin skip).
       1) idx 10/11 (_unknown_/_silence_) skip — kullanıcı zaten _silence_ doğru çalışıyor
          ama _unknown_ model sınırı nedeniyle yanlış sınıfa düşebiliyor; üstüne margin filtre.
       2) best_val < 100 (conf < 89%) → zayıf
       3) top-1/top-2 margin < 60 → model belirsiz (iki yakın aday), atla
       → rastgele konuşma artık yes/down gibi yanlış etiket tetiklemez. */
    int8_t v1 = -128, v2 = -128;
    for (int i = 0; i < 12; i++) {
      if (out12[i] > v1) { v2 = v1; v1 = out12[i]; }
      else if (out12[i] > v2) { v2 = out12[i]; }
    }
    int margin = (int)v1 - (int)v2;

    if (best_idx == 10 || best_idx == 11) {
      /* _unknown_/_silence_ — yazma */
    } else if (best_val < 100) {
      /* zayıf conf — yazma */
    } else if (margin < 60) {
      /* model belirsiz (iki sınıf yakın) — yazma */
    } else {
      clean_emit(kws_labels[best_idx]);
      clean_emit("\r\n");
    }
    (void)conf_pct;
    (void)infer_n;
#else
    /* Verbose IRL — orijinal kapsamlı log */
    if (best_val < -40) {
      uart_print("[IRL #%lu] (silence) best=%s conf=%d%% cy=%lu\r\n",
                 (unsigned long)infer_n, kws_labels[best_idx], conf_pct,
                 (unsigned long)s_bench_last_cy);
    } else {
      uart_print("[IRL #%lu] %s  conf=%d%%  cy=%lu  out=[%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d]\r\n",
                 (unsigned long)infer_n, kws_labels[best_idx], conf_pct,
                 (unsigned long)s_bench_last_cy,
                 (int)out12[0],(int)out12[1],(int)out12[2],(int)out12[3],
                 (int)out12[4],(int)out12[5],(int)out12[6],(int)out12[7],
                 (int)out12[8],(int)out12[9],(int)out12[10],(int)out12[11]);
    }
#endif
  }
}
#endif /* KWS_CPU_BUILD && KWS_CPU_IRL_TEST */

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */
  /* ============================================================
     FPU ENABLE — EN BAŞTA, HİÇBİR ŞEYDEN ÖNCE.
     Önceki HardFault: CFSR=0x00080000 (UFSR.NOCP), HFSR=FORCED →
     FPU instruction çalıştırılmış ama CPACR.CP10/CP11 NS-context'te
     enable değildi. SystemInit / libc_init_array / HAL_Init derinine
     girince float kullanan kod patlıyor. Bu satırlar HAL_Init'ten
     ÖNCE çalışmalı. AppliSecure tarafında da defansif olarak NS-CPACR
     pre-set ediliyor. */
  SCB->CPACR |= ((3UL << 20U) | (3UL << 22U));    /* CP10+CP11 full access */
  __DSB(); __ISB();
  /* ============================================================ */

  /* CLEAN mod: tüm boot+diagnostic uart_print'i suppress et (push spam yok).
     CLEAN loop kendi içinde HAL_UART_Transmit ile sadece etiket yazar. */
#if (KWS_CPU_BUILD && KWS_CPU_IRL_TEST && KWS_CPU_IRL_CLEAN)
  g_uart_silent = 1;
#endif

  /* ============================================================
     IRQ STORM PREVENTION — boot'tan miras pending IRQ'ları söndür.
     BootROM/FSBL XSPI1/2/3 init eder. NS'e atlayınca pending storm.
     AppliSecure tarafında da yapıldı; burası double-safety. */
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
  /* ============================================================ */

  /* Clear interrupt masks — Secure→NS transition can leave PRIMASK set */
  __set_PRIMASK(0);
  __set_FAULTMASK(0);
  __set_BASEPRI(0);
  __enable_irq();

  /* === NS-SIDE PLL ACTIVATION ===
     CPU 600 MHz hedef (FSBL kopyası). NPU clock CPU build için kullanılmaz
     ama HAL Clock'lar tutarlı olsun diye aynı patch uygulanır. */
  {
    RCC_OscInitTypeDef RCC_OscInitStruct = {0};
    RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};
    SystemCoreClockUpdate();
    if (HAL_RCC_GetCpuClockFreq() < 500000000U) {
      (void)HAL_PWREx_ConfigSupply(PWR_EXTERNAL_SOURCE_SUPPLY);
      RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
      RCC_OscInitStruct.HSIState = RCC_HSI_ON;
      RCC_OscInitStruct.HSIDiv = RCC_HSI_DIV1;
      RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
      RCC_OscInitStruct.PLL1.PLLState = RCC_PLL_NONE;
      RCC_OscInitStruct.PLL2.PLLState = RCC_PLL_NONE;
      RCC_OscInitStruct.PLL3.PLLState = RCC_PLL_NONE;
      RCC_OscInitStruct.PLL4.PLLState = RCC_PLL_NONE;
      (void)HAL_RCC_OscConfig(&RCC_OscInitStruct);
      HAL_RCC_GetClockConfig(&RCC_ClkInitStruct);
      RCC_ClkInitStruct.ClockType = (RCC_CLOCKTYPE_CPUCLK | RCC_CLOCKTYPE_SYSCLK);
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
      RCC_OscInitStruct.PLL3.PLLState = RCC_PLL_NONE;
      RCC_OscInitStruct.PLL4.PLLState = RCC_PLL_NONE;
      (void)HAL_RCC_OscConfig(&RCC_OscInitStruct);
      RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_CPUCLK|RCC_CLOCKTYPE_HCLK
                                  |RCC_CLOCKTYPE_SYSCLK|RCC_CLOCKTYPE_PCLK1
                                  |RCC_CLOCKTYPE_PCLK2|RCC_CLOCKTYPE_PCLK5
                                  |RCC_CLOCKTYPE_PCLK4;
      RCC_ClkInitStruct.CPUCLKSource = RCC_CPUCLKSOURCE_IC1;
      RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_IC2_IC6_IC11;
      RCC_ClkInitStruct.AHBCLKDivider = RCC_HCLK_DIV2;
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
      RCC_ClkInitStruct.IC11Selection.ClockDivider = 3;
      (void)HAL_RCC_ClockConfig(&RCC_ClkInitStruct);
      SystemCoreClockUpdate();
    }
  }
  /* DCache / MPU bilerek kapalı — çalışan n6_ai_project referansı bunları
     açmıyor. DCache + 0x342e0000 (NPU s-alias) yazımı cache line fill için
     bus read yapıyor ve bus erişimi RISAF tarafından stall edilince CPU
     sonsuz cache miss state'inde takılıyordu (memcpy hang). MPU region
     non-cacheable sadece AXISRAM2'yi (0x24100000-0x241FFFFF) kapsıyordu;
     NPU s-alias adresleri kapsam dışıydı. */
  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_GPDMA1_Init();
  MX_SAI1_Init();
  MX_LPUART1_UART_Init();
  MX_CACHEAXI_Init();
  MX_X_CUBE_AI_Init();
  /* USER CODE BEGIN 2 */
  /* DWT cycle counter — DEMCR.TRCENA gerekiyor (bit 24). Önceki AppliSecure
     DEMCR=0 yapıyordu, kaldırıldı. Şimdi NS'ten explicit set ediyoruz.
     Olmadan DWT->CTRL.CYCCNTENA yazılsa bile counter çalışmaz (cy=0 görür). */
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  __DSB(); __ISB();
  DWT->CYCCNT = 0;
  DWT->CTRL  |= DWT_CTRL_CYCCNTENA_Msk;

  uart_print("\r\n[KWS_N6_NS] %s | CPU=%luMHz\r\n",
             BENCH_MODEL, SystemCoreClock / 1000000UL);
  uart_print("[BUILD] %s %s\r\n", __DATE__, __TIME__);
  uart_print("[FSBL_PORT_TEST] AppliSecure ran FULL FSBL init sequence (PWR_ExtSupply + Clock + ICACHE + GPIO)\r\n");

  /* PROBE buradan kaldırıldı — SAI init'ten ÖNCE PA3 doğal floating görünür.
     SAI-INIT step5 SONRASINA taşındı (BCLK üretilmiş + mic uyanmış halde). */

#if 0  /* Eski büyük diagnostic blok — kapali kal */
  /* PA3 fiziksel hat sondalaması + PROBE'un kendisini doğrulama.
     Eğer NS context'ten PUPDR yazımı RIF tarafından sessizce reddediliyorsa
     pin gerçek pull-up/pull-down almaz ve PROBE yanlış "floating" raporlar.
     Bu yüzden PUPDR'yi yazdıktan sonra geri okuyup gerçekten ayarlandığını
     doğruluyoruz. PUPDR_u=01, PUPDR_d=10 görmek zorunlu. */
  {
    GPIO_InitTypeDef gp = {0};
    gp.Pin = GPIO_PIN_3;

    gp.Mode = GPIO_MODE_INPUT;
    gp.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(GPIOA, &gp);
    uint32_t pupdr_u = (GPIOA->PUPDR >> 6) & 0x3;
    HAL_Delay(2);
    uint8_t pu = (uint8_t)HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_3);

    gp.Pull = GPIO_PULLDOWN;
    HAL_GPIO_Init(GPIOA, &gp);
    uint32_t pupdr_d = (GPIOA->PUPDR >> 6) & 0x3;
    HAL_Delay(2);
    uint8_t pd = (uint8_t)HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_3);

    /* Restore SAI1_SD_B alternate function */
    gp.Mode = GPIO_MODE_AF_PP;
    gp.Pull = GPIO_NOPULL;
    gp.Speed = GPIO_SPEED_FREQ_LOW;
    gp.Alternate = GPIO_AF6_SAI1;
    HAL_GPIO_Init(GPIOA, &gp);

    uart_print("[PROBE] pu=%u pd=%u PUPDR_u=%lx PUPDR_d=%lx (need 1 / 2)\r\n",
               (unsigned)pu, (unsigned)pd,
               (unsigned long)pupdr_u, (unsigned long)pupdr_d);
  }

  /* TANISAL — kalıcı değil, sadece bir kerelik: SAI'yi DMA olmadan kısa süre
     etkinleştirip CPU ile SAI->DR'dan 200 sample doğrudan oku. Mic gerçekten
     veri gönderiyorsa max/min sıfırdan farklı olur (24-bit signed). DMA buffer
     0 görüyor + bu test de 0 görürse: sorun fiziksel (mic/kablo).
     DMA 0 + bu test non-zero: sorun DMA-SAI etkileşiminde. Bu testin amacı
     pollinge geçmek değil, kanıt toplamak — sonra DMA normal akışına devam. */
  {
    __HAL_SAI_DISABLE(&hsai_BlockB1);
    __HAL_SAI_ENABLE(&hsai_BlockB1);
    int32_t mx = 0, mn = 0;
    uint32_t got = 0, t0 = HAL_GetTick();
    while (got < 200U && (HAL_GetTick() - t0) < 100U) {
      if (hsai_BlockB1.Instance->SR & SAI_xSR_FREQ) {
        int32_t v = (int32_t)hsai_BlockB1.Instance->DR;
        v = (v << 8) >> 8;          /* 24-bit sign extend (slot=32 bit) */
        if (v > mx) mx = v;
        if (v < mn) mn = v;
        got++;
      }
    }
    __HAL_SAI_DISABLE(&hsai_BlockB1);
    uart_print("[POLL] samples=%lu max=%ld min=%ld\r\n",
               (unsigned long)got, (long)mx, (long)mn);
  }

  /* SAI clock zinciri doğrulaması.
     INMP441 datasheet: BCLK 1.024-4.096 MHz. Hedef: 32k × 64 = 2.048 MHz.
     SAI clock SAI1 IP'sine giden çekirdek freq. MCKDIV 8-bit (N6 yeni format),
     NODIV=0 ise MCLK = SAI_CLK / (MCKDIV × 2), BCLK = MCLK / oversampling.
     Eğer SAI_CLK çok düşükse veya MCKDIV çok büyükse BCLK aralık dışında
     kalır, mic clock görmez, SD pin LOW kalır. */
  {
    uint32_t sai_clk = HAL_RCCEx_GetPeriphCLKFreq(RCC_PERIPHCLK_SAI1);
    uint32_t pclk2   = HAL_RCC_GetPCLK2Freq();
    uint32_t mckdiv  = (hsai_BlockB1.Instance->CR1 >> 20) & 0xFF;
    uint32_t nodiv   = (hsai_BlockB1.Instance->CR1 >> 19) & 0x1;
    uint32_t mclk_hz = (mckdiv > 0) ? (sai_clk / (mckdiv * 2U)) : 0;
    uint32_t bclk_hz = mclk_hz / 4U;  /* 32k × 64 bit / 32k × 256 oversamp = /4 */
    uart_print("[CLK] SystemCore=%luHz PCLK2=%luHz SAI1_CLK=%luHz\r\n",
               (unsigned long)SystemCoreClock,
               (unsigned long)pclk2, (unsigned long)sai_clk);
    uart_print("[CLK] MCKDIV=%lu NODIV=%lu  MCLK_est=%luHz BCLK_est=%luHz\r\n",
               (unsigned long)mckdiv, (unsigned long)nodiv,
               (unsigned long)mclk_hz, (unsigned long)bclk_hz);
  }

  /* MCKDIV SWEEP — HAL'in hesabı 24 verdi, BCLK 1.04 MHz; INMP441 1.024-4.096
     MHz BCLK ister, sweet spot 2-3 MHz. SAI_CLK=200 MHz için MCKDIV doğru
     olarak ne? Birkaç değer deneyip non-zero data hangi MCKDIV'de geliyor
     gözle göstereceğiz. mic INMP441 uyanması için her sweep'te 50ms ver. */
  {
    static const uint8_t sweep[] = {6, 8, 12, 16, 24, 48};
    for (uint32_t i = 0; i < sizeof(sweep)/sizeof(sweep[0]); i++) {
      __HAL_SAI_DISABLE(&hsai_BlockB1);
      uint32_t cr1 = hsai_BlockB1.Instance->CR1;
      cr1 &= ~SAI_xCR1_MCKDIV_Msk;
      cr1 |= ((uint32_t)sweep[i] << SAI_xCR1_MCKDIV_Pos);
      hsai_BlockB1.Instance->CR1 = cr1;
      __HAL_SAI_ENABLE(&hsai_BlockB1);
      HAL_Delay(60);  /* INMP441 wake-up + a few sample periods */

      int32_t mx = 0, mn = 0;
      uint32_t got = 0, t0 = HAL_GetTick();
      while (got < 1000U && (HAL_GetTick() - t0) < 80U) {
        if (hsai_BlockB1.Instance->SR & SAI_xSR_FREQ) {
          int32_t v = (int32_t)hsai_BlockB1.Instance->DR;
          v = (v << 8) >> 8;
          if (v > mx) mx = v;
          if (v < mn) mn = v;
          got++;
        }
      }
      __HAL_SAI_DISABLE(&hsai_BlockB1);
      uint32_t mclk_est = 200000000U / ((uint32_t)sweep[i] * 2U);
      uint32_t bclk_est = mclk_est / 4U;
      uart_print("[SWEEP] MCKDIV=%2u BCLK~%luHz samples=%lu max=%ld min=%ld\r\n",
                 (unsigned)sweep[i], (unsigned long)bclk_est,
                 (unsigned long)got, (long)mx, (long)mn);
    }
    /* MCKDIV'i CubeMX'in default değerine geri yükle, sonrasında DMA o
       konfigden başlasın — fix'i ayrı bir adımda kalıcı yapacağız. */
    __HAL_SAI_DISABLE(&hsai_BlockB1);
    uint32_t cr1 = hsai_BlockB1.Instance->CR1;
    cr1 &= ~SAI_xCR1_MCKDIV_Msk;
    cr1 |= (24U << SAI_xCR1_MCKDIV_Pos);
    hsai_BlockB1.Instance->CR1 = cr1;
    __HAL_SAI_ENABLE(&hsai_BlockB1);
  }
#endif  /* Diagnostic boot blokları */

  /* GPDMA migration sonrası eski HPDMA mega-diagnose kaldırıldı. */
#if 0
  {
    static const uint32_t tsrc[8] = {
      0xA1A1A1A1, 0xB2B2B2B2, 0xC3C3C3C3, 0xD4D4D4D4,
      0xE5E5E5E5, 0xF6F6F6F6, 0x07070707, 0x18181818
    };

    /* T0: Controller-level RIF dump — RCFGLOCKR (lock config), MISR/SMISR
       (interrupt status). LOCK0=1 ise ch0 attributes kilitli, Secure'da bile
       SECCFGR clear çalışmaz, DMA default SEC kalır. */
    uart_print("[T0] RCFGLOCKR=%08lx MISR=%08lx SMISR=%08lx\r\n",
               (unsigned long)HPDMA1->RCFGLOCKR,
               (unsigned long)HPDMA1->MISR,
               (unsigned long)HPDMA1->SMISR);

    /* T1: HAL_DMA_Init + Start + Poll'ün her birinin dönüş kodu + ErrorCode */
    HAL_DMA_Abort(&handle_HPDMA1_Channel0);
    HAL_DMA_DeInit(&handle_HPDMA1_Channel0);
    handle_HPDMA1_Channel0.Instance = HPDMA1_Channel0;
    handle_HPDMA1_Channel0.Init.Request          = DMA_REQUEST_SW;
    handle_HPDMA1_Channel0.Init.BlkHWRequest     = DMA_BREQ_SINGLE_BURST;
    handle_HPDMA1_Channel0.Init.Direction        = DMA_MEMORY_TO_MEMORY;
    handle_HPDMA1_Channel0.Init.SrcInc           = DMA_SINC_INCREMENTED;
    handle_HPDMA1_Channel0.Init.DestInc          = DMA_DINC_INCREMENTED;
    handle_HPDMA1_Channel0.Init.SrcDataWidth     = DMA_SRC_DATAWIDTH_WORD;
    handle_HPDMA1_Channel0.Init.DestDataWidth    = DMA_DEST_DATAWIDTH_WORD;
    handle_HPDMA1_Channel0.Init.Priority         = DMA_LOW_PRIORITY_LOW_WEIGHT;
    handle_HPDMA1_Channel0.Init.SrcBurstLength   = 1;
    handle_HPDMA1_Channel0.Init.DestBurstLength  = 1;
    handle_HPDMA1_Channel0.Init.TransferAllocatedPort =
        DMA_SRC_ALLOCATED_PORT1 | DMA_DEST_ALLOCATED_PORT1;
    handle_HPDMA1_Channel0.Init.TransferEventMode = DMA_TCEM_BLOCK_TRANSFER;
    handle_HPDMA1_Channel0.Init.Mode = DMA_NORMAL;
    HAL_StatusTypeDef st_init = HAL_DMA_Init(&handle_HPDMA1_Channel0);
    uart_print("[T1] init=%d err=%lx state=%d\r\n",
               (int)st_init, (unsigned long)handle_HPDMA1_Channel0.ErrorCode,
               (int)handle_HPDMA1_Channel0.State);

    /* T2: Pre-transfer full channel register dump */
    uart_print("[T2-PRE] CCR=%08lx CSR=%08lx CTR1=%08lx CTR2=%08lx CBR1=%08lx CLBAR=%08lx CLLR=%08lx\r\n",
               (unsigned long)HPDMA1_Channel0->CCR,
               (unsigned long)HPDMA1_Channel0->CSR,
               (unsigned long)HPDMA1_Channel0->CTR1,
               (unsigned long)HPDMA1_Channel0->CTR2,
               (unsigned long)HPDMA1_Channel0->CBR1,
               (unsigned long)HPDMA1_Channel0->CLBAR,
               (unsigned long)HPDMA1_Channel0->CLLR);

    /* T3: pcm_buf'a memcpy başlat, anlık peek + final + CACHEAXI invalidate */
    for (uint32_t i = 0; i < 8; i++) pcm_buf_a[i] = 0xDEADBEEF;
    HAL_StatusTypeDef st_start = HAL_DMA_Start(&handle_HPDMA1_Channel0,
                                                (uint32_t)tsrc,
                                                (uint32_t)pcm_buf_a, 32U);
    uint32_t csr_mid = HPDMA1_Channel0->CSR;
    uint32_t cdar_mid = HPDMA1_Channel0->CDAR;
    uint32_t cbr1_mid = HPDMA1_Channel0->CBR1;
    HAL_StatusTypeDef st_poll = HAL_DMA_PollForTransfer(&handle_HPDMA1_Channel0,
                                                        HAL_DMA_FULL_TRANSFER, 50U);
    uint32_t pre_cache_inv = pcm_buf_a[0];     /* cache invalidate ÖNCESİ */
    HAL_CACHEAXI_Invalidate(&hcacheaxi);        /* AXI cache'i flush */
    __DSB(); __ISB();
    uint32_t post_cache_inv = pcm_buf_a[0];    /* cache invalidate SONRASI */
    uart_print("[T3] start=%d poll=%d err=%lx mid:CSR=%08lx CDAR=%08lx CBR1=%lu post:CSR=%08lx CDAR=%08lx CBR1=%lu buf[0]_preinv=%08lx postinv=%08lx\r\n",
               (int)st_start, (int)st_poll, (unsigned long)handle_HPDMA1_Channel0.ErrorCode,
               (unsigned long)csr_mid, (unsigned long)cdar_mid, (unsigned long)cbr1_mid,
               (unsigned long)HPDMA1_Channel0->CSR,
               (unsigned long)HPDMA1_Channel0->CDAR,
               (unsigned long)HPDMA1_Channel0->CBR1,
               (unsigned long)pre_cache_inv,
               (unsigned long)post_cache_inv);

    /* T4: HAL'i tamamen bypass — manuel register write ile transfer */
    pcm_buf_a[0] = 0xDEADBEEF;
    HAL_DMA_Abort(&handle_HPDMA1_Channel0);
    HPDMA1_Channel0->CLBAR = 0;
    HPDMA1_Channel0->CLLR  = 0;
    HPDMA1_Channel0->CTR1  = (2U << 16) | (2U << 0);   /* DDW=word, SDW=word */
    HPDMA1_Channel0->CTR2  = 0;                        /* SW request, no trigger */
    HPDMA1_Channel0->CBR1  = 32U;                      /* 32 bytes */
    HPDMA1_Channel0->CSAR  = (uint32_t)tsrc;
    HPDMA1_Channel0->CDAR  = (uint32_t)pcm_buf_a;
    HPDMA1_Channel0->CCR   = (1U << 0);                /* EN */
    for (volatile uint32_t i = 0; i < 100000; i++) {
      if (HPDMA1_Channel0->CSR & (1U << 8)) break;     /* TCF bit 8 */
    }
    uart_print("[T4-MANUAL] CSR=%08lx CBR1=%lu buf[0]=%08lx\r\n",
               (unsigned long)HPDMA1_Channel0->CSR,
               (unsigned long)HPDMA1_Channel0->CBR1,
               (unsigned long)pcm_buf_a[0]);
    HPDMA1_Channel0->CCR = 0;

    /* T5: DTCM (no-RIF, core-coupled) destination dene */
    volatile uint32_t *tcm = (volatile uint32_t *)0x20000000;
    *tcm = 0xDEADBEEF;
    if ((*tcm) == 0xDEADBEEF) {  /* TCM yazılabilir mi önce CPU ile dene */
      HAL_DMA_Abort(&handle_HPDMA1_Channel0);
      HAL_DMA_DeInit(&handle_HPDMA1_Channel0);
      handle_HPDMA1_Channel0.Instance = HPDMA1_Channel0;
      handle_HPDMA1_Channel0.Init.Request = DMA_REQUEST_SW;
      handle_HPDMA1_Channel0.Init.BlkHWRequest = DMA_BREQ_SINGLE_BURST;
      handle_HPDMA1_Channel0.Init.Direction = DMA_MEMORY_TO_MEMORY;
      handle_HPDMA1_Channel0.Init.SrcInc = DMA_SINC_INCREMENTED;
      handle_HPDMA1_Channel0.Init.DestInc = DMA_DINC_INCREMENTED;
      handle_HPDMA1_Channel0.Init.SrcDataWidth = DMA_SRC_DATAWIDTH_WORD;
      handle_HPDMA1_Channel0.Init.DestDataWidth = DMA_DEST_DATAWIDTH_WORD;
      handle_HPDMA1_Channel0.Init.Priority = DMA_LOW_PRIORITY_LOW_WEIGHT;
      handle_HPDMA1_Channel0.Init.SrcBurstLength = 1;
      handle_HPDMA1_Channel0.Init.DestBurstLength = 1;
      handle_HPDMA1_Channel0.Init.TransferAllocatedPort = DMA_SRC_ALLOCATED_PORT0|DMA_DEST_ALLOCATED_PORT0;
      handle_HPDMA1_Channel0.Init.TransferEventMode = DMA_TCEM_BLOCK_TRANSFER;
      handle_HPDMA1_Channel0.Init.Mode = DMA_NORMAL;
      HAL_DMA_Init(&handle_HPDMA1_Channel0);
      HAL_DMA_Start(&handle_HPDMA1_Channel0, (uint32_t)tsrc, (uint32_t)tcm, 32U);
      HAL_DMA_PollForTransfer(&handle_HPDMA1_Channel0, HAL_DMA_FULL_TRANSFER, 50U);
      uart_print("[T5-DTCM] cpu_write_ok=1 dma_dst[0]=%08lx\r\n",
                 (unsigned long)tcm[0]);
    } else {
      uart_print("[T5-DTCM] cpu_write_failed (no TCM at 0x20000000)\r\n");
    }

    /* T6: FLEXRAM (0x30000000) destination dene */
    volatile uint32_t *flex = (volatile uint32_t *)0x30000000;
    *flex = 0xDEADBEEF;
    if ((*flex) == 0xDEADBEEF) {
      HAL_DMA_Abort(&handle_HPDMA1_Channel0);
      HAL_DMA_Start(&handle_HPDMA1_Channel0, (uint32_t)tsrc, (uint32_t)flex, 32U);
      HAL_DMA_PollForTransfer(&handle_HPDMA1_Channel0, HAL_DMA_FULL_TRANSFER, 50U);
      uart_print("[T6-FLEXRAM] cpu_write_ok=1 dma_dst[0]=%08lx\r\n",
                 (unsigned long)flex[0]);
    } else {
      uart_print("[T6-FLEXRAM] cpu_write_failed (no/protected FLEXRAM)\r\n");
    }

    /* T7: CCIDCFGR CFEN=1 + SCID=0 ayarı dene — CID filter ile NS-CPU master ID */
    pcm_buf_a[0] = 0xDEADBEEF;
    HAL_DMA_Abort(&handle_HPDMA1_Channel0);
    HPDMA1_Channel0->CCIDCFGR = (1U << 5) | (0U << 0);  /* CFEN=1 SCID=0 NS-CPU */
    HAL_DMA_Init(&handle_HPDMA1_Channel0);
    HAL_DMA_Start(&handle_HPDMA1_Channel0, (uint32_t)tsrc, (uint32_t)pcm_buf_a, 32U);
    HAL_DMA_PollForTransfer(&handle_HPDMA1_Channel0, HAL_DMA_FULL_TRANSFER, 50U);
    uart_print("[T7-CCID-SCID0] buf[0]=%08lx CCIDCFGR=%08lx\r\n",
               (unsigned long)pcm_buf_a[0],
               (unsigned long)HPDMA1_Channel0->CCIDCFGR);

    /* T8: CCIDCFGR CFEN=1 + SCID=1 ayarı dene (force CID=1 attribute) */
    pcm_buf_a[0] = 0xDEADBEEF;
    HAL_DMA_Abort(&handle_HPDMA1_Channel0);
    HPDMA1_Channel0->CCIDCFGR = (1U << 5) | (1U << 0);  /* CFEN=1 SCID=1 */
    HAL_DMA_Init(&handle_HPDMA1_Channel0);
    HAL_DMA_Start(&handle_HPDMA1_Channel0, (uint32_t)tsrc, (uint32_t)pcm_buf_a, 32U);
    HAL_DMA_PollForTransfer(&handle_HPDMA1_Channel0, HAL_DMA_FULL_TRANSFER, 50U);
    uart_print("[T8-CCID-SCID1] buf[0]=%08lx CCIDCFGR=%08lx\r\n",
               (unsigned long)pcm_buf_a[0],
               (unsigned long)HPDMA1_Channel0->CCIDCFGR);

    /* T9: SCID=2 dene (başka master ID — DMA default farklı bir CID kullanıyorsa) */
    pcm_buf_a[0] = 0xDEADBEEF;
    HAL_DMA_Abort(&handle_HPDMA1_Channel0);
    HPDMA1_Channel0->CCIDCFGR = (1U << 5) | (2U << 0);
    HAL_DMA_Init(&handle_HPDMA1_Channel0);
    HAL_DMA_Start(&handle_HPDMA1_Channel0, (uint32_t)tsrc, (uint32_t)pcm_buf_a, 32U);
    HAL_DMA_PollForTransfer(&handle_HPDMA1_Channel0, HAL_DMA_FULL_TRANSFER, 50U);
    uart_print("[T9-CCID-SCID2] buf[0]=%08lx CCIDCFGR=%08lx\r\n",
               (unsigned long)pcm_buf_a[0],
               (unsigned long)HPDMA1_Channel0->CCIDCFGR);

    /* T10: HPDMA1 başka kanal (channel 1) dene — ch0'a özgü bozukluk mu? */
    pcm_buf_a[0] = 0xDEADBEEF;
    HPDMA1_Channel0->CCIDCFGR = 0;  /* ch0 restore */
    DMA_HandleTypeDef hch1 = {0};
    hch1.Instance = HPDMA1_Channel1;
    hch1.Init = handle_HPDMA1_Channel0.Init;
    hch1.Init.TransferAllocatedPort = DMA_SRC_ALLOCATED_PORT0|DMA_DEST_ALLOCATED_PORT0;
    HAL_DMA_Init(&hch1);
    HAL_DMA_Start(&hch1, (uint32_t)tsrc, (uint32_t)pcm_buf_a, 32U);
    HAL_StatusTypeDef ch1_poll = HAL_DMA_PollForTransfer(&hch1, HAL_DMA_FULL_TRANSFER, 50U);
    uart_print("[T10-CH1] poll=%d err=%lx buf[0]=%08lx ch1.SECCFGR_bit1=%lu CTR1=%08lx\r\n",
               (int)ch1_poll, (unsigned long)hch1.ErrorCode,
               (unsigned long)pcm_buf_a[0],
               (unsigned long)((HPDMA1->SECCFGR >> 1) & 1),
               (unsigned long)HPDMA1_Channel1->CTR1);
    HAL_DMA_DeInit(&hch1);

    /* T11: PCM_BUF adresine doğrudan CPU yazma post-test — yazılabiliyor mu? */
    pcm_buf_a[0] = 0x12345678;
    uart_print("[T11-CPU-WRITE] pcm_buf_a[0] after CPU write=%08lx\r\n",
               (unsigned long)pcm_buf_a[0]);

    HAL_DMA_DeInit(&handle_HPDMA1_Channel0);
  }
#endif  /* eski HPDMA mega-diagnose */

  mel_features_init(MEL_MODEL_TCRESNET);
  npu_runtime_init();
  uart_print("[KWS_N6_NS] NPU ready\r\n");

#if 0  /* RAMCFG dump — AXISRAM2 write protection hipotezi (Faz 1 Test A).
          Sonuç: RAMCFG'de WP register YOK (sadece CR/IER/ISR/ESEAR/EDEAR/
          ICR/ECCKEYR/ERKEYR). Hipotez elendi, kanıt için saklandı. */
  uart_print("[RAMCFG] SRAM2_AXI: CR=%08lx IER=%08lx ISR=%08lx ESEAR=%08lx EDEAR=%08lx\r\n",
             (unsigned long)RAMCFG_SRAM2_AXI->CR,
             (unsigned long)RAMCFG_SRAM2_AXI->IER,
             (unsigned long)RAMCFG_SRAM2_AXI->ISR,
             (unsigned long)RAMCFG_SRAM2_AXI->ESEAR,
             (unsigned long)RAMCFG_SRAM2_AXI->EDEAR);
  uart_print("[RAMCFG] SRAM1_AXI CR=%08lx | SRAM3_AXI CR=%08lx | FLEXRAM CR=%08lx\r\n",
             (unsigned long)RAMCFG_SRAM1_AXI->CR,
             (unsigned long)RAMCFG_SRAM3_AXI->CR,
             (unsigned long)RAMCFG_FLEXRAM->CR);
#endif

#if 0  /* LPUART DMA test (Faz 1 Test B) — DMA bus üzerinde TX HİÇ
          transaction yapabiliyor mu? Sonuç: marker satırları arasında
          inline string yok → peripheral DMA da silent drop. Hipotez
          elendi, kanıt için saklandı. */
  {
    static const char dma_test_str[] = ">>> DMA_TEST_INLINE_FROM_GPDMA <<<\r\n";

    HAL_DMA_Abort(&handle_GPDMA1_Channel0);
    HAL_DMA_DeInit(&handle_GPDMA1_Channel0);

    handle_GPDMA1_Channel0.Instance = GPDMA1_Channel0;
    handle_GPDMA1_Channel0.Init.Request          = GPDMA1_REQUEST_LPUART1_TX;
    handle_GPDMA1_Channel0.Init.BlkHWRequest     = DMA_BREQ_SINGLE_BURST;
    handle_GPDMA1_Channel0.Init.Direction        = DMA_MEMORY_TO_PERIPH;
    handle_GPDMA1_Channel0.Init.SrcInc           = DMA_SINC_INCREMENTED;
    handle_GPDMA1_Channel0.Init.DestInc          = DMA_DINC_FIXED;
    handle_GPDMA1_Channel0.Init.SrcDataWidth     = DMA_SRC_DATAWIDTH_BYTE;
    handle_GPDMA1_Channel0.Init.DestDataWidth    = DMA_DEST_DATAWIDTH_BYTE;
    handle_GPDMA1_Channel0.Init.Priority         = DMA_HIGH_PRIORITY;
    handle_GPDMA1_Channel0.Init.SrcBurstLength   = 1;
    handle_GPDMA1_Channel0.Init.DestBurstLength  = 1;
    handle_GPDMA1_Channel0.Init.TransferAllocatedPort =
        DMA_SRC_ALLOCATED_PORT1 | DMA_DEST_ALLOCATED_PORT0;
    handle_GPDMA1_Channel0.Init.TransferEventMode = DMA_TCEM_BLOCK_TRANSFER;
    handle_GPDMA1_Channel0.Init.Mode = DMA_NORMAL;
    HAL_StatusTypeDef st_init = HAL_DMA_Init(&handle_GPDMA1_Channel0);
    HAL_DMA_ConfigChannelAttributes(&handle_GPDMA1_Channel0,
        DMA_CHANNEL_NPRIV | DMA_CHANNEL_NSEC |
        DMA_CHANNEL_SRC_NSEC | DMA_CHANNEL_DEST_NSEC);

    /* LPUART DMA TX enable */
    LPUART1->CR3 |= USART_CR3_DMAT;

    uart_print("[LPUART-DMA] start — watch for inline string between markers\r\n");
    uart_print("[LPUART-DMA] >>>>> BEGIN MARKER >>>>>\r\n");
    HAL_Delay(50);

    HAL_StatusTypeDef st_start = HAL_DMA_Start(&handle_GPDMA1_Channel0,
                                                (uint32_t)dma_test_str,
                                                (uint32_t)&LPUART1->TDR,
                                                sizeof(dma_test_str) - 1);
    HAL_StatusTypeDef st_poll = HAL_DMA_PollForTransfer(&handle_GPDMA1_Channel0,
                                                        HAL_DMA_FULL_TRANSFER, 500U);
    HAL_Delay(100);  /* UART FIFO flush */

    uart_print("[LPUART-DMA] <<<<< END MARKER <<<<<\r\n");
    uart_print("[LPUART-DMA] init=%d start=%d poll=%d err=%lx CCR=%08lx CSR=%08lx CDAR=%08lx CBR1=%lu\r\n",
               (int)st_init, (int)st_start, (int)st_poll,
               (unsigned long)handle_GPDMA1_Channel0.ErrorCode,
               (unsigned long)GPDMA1_Channel0->CCR,
               (unsigned long)GPDMA1_Channel0->CSR,
               (unsigned long)GPDMA1_Channel0->CDAR,
               (unsigned long)GPDMA1_Channel0->CBR1);

    /* LPUART DMA TX disable + SAI için yeniden setup */
    LPUART1->CR3 &= ~USART_CR3_DMAT;
    HAL_DMA_DeInit(&handle_GPDMA1_Channel0);
    HAL_SAI_DeInit(&hsai_BlockB1);
    MX_SAI1_Init();   /* MSP yeniden DMA init eder SAI için */
    __HAL_SAI_DISABLE(&hsai_BlockB1);
    hsai_BlockB1.Instance->CR2 = (hsai_BlockB1.Instance->CR2 & ~SAI_xCR2_FTH_Msk) | SAI_FIFOTHRESHOLD_EMPTY;
    /* BUGFIX: SlotActive bitmap SLOTEN field'inde (HIGH 16 bits). Önceki yazım
   LOW 16 bits'i sıfırlayarak NBSLOT=0 (1 slot) + FBOFF=3 üretiyordu. */
hsai_BlockB1.Instance->SLOTR = (hsai_BlockB1.Instance->SLOTR & 0x0000FFFFU) | ((uint32_t)0x0003U << 16);
    __HAL_SAI_ENABLE(&hsai_BlockB1);
  }
#endif  /* LPUART DMA test */

  /* SAI manuel CPU polling pipeline — HAL_SAI_Receive bypass.
     Yoğun tracing — hangi adımda kaldığını mutlaka göster. */
  uart_print("[SAI-INIT] step1: DMA handle release\r\n");
  if (hsai_BlockB1.hdmarx != NULL) {
    HAL_DMA_DeInit(hsai_BlockB1.hdmarx);
    hsai_BlockB1.hdmarx = NULL;
  }
  hsai_BlockB1.State = HAL_SAI_STATE_READY;
  hsai_BlockB1.ErrorCode = HAL_SAI_ERROR_NONE;
  uart_print("[SAI-INIT] step2: disable+config\r\n");
  __HAL_SAI_DISABLE(&hsai_BlockB1);
  hsai_BlockB1.Instance->CR2 = (hsai_BlockB1.Instance->CR2 & ~SAI_xCR2_FTH_Msk)
                             | SAI_FIFOTHRESHOLD_EMPTY;
  /* BUGFIX: SlotActive bitmap SLOTEN field'inde (bits[31:16]). Eski yazım
   LOW 16 bits'i sıfırlayarak NBSLOT=0 (1 slot/frame) + FBOFF=3 üretiyordu. */
hsai_BlockB1.Instance->SLOTR = (hsai_BlockB1.Instance->SLOTR & 0x0000FFFFU)
                             | ((uint32_t)0x0003U << 16);
  uart_print("[SAI-INIT] step3: enable\r\n");
  __HAL_SAI_ENABLE(&hsai_BlockB1);
  uart_print("[SAI-INIT] step4: delay 50ms (INMP441 wake-up)\r\n");
  HAL_Delay(50);
  uart_print("[SAI-INIT] step5: DONE  CR1=%08lx SR=%08lx SLOTR=%08lx\r\n",
             (unsigned long)hsai_BlockB1.Instance->CR1,
             (unsigned long)hsai_BlockB1.Instance->SR,
             (unsigned long)hsai_BlockB1.Instance->SLOTR);

  /* DOĞRU DIAGNOSTIC — output pin'leri (BCLK PG1, WS PG2) MODER=INPUT yapıp
     probe'lamak yanlış (SAI driver kopuyor). Onun yerine AF mode KALIRKEN
     GPIO IDR register'ı hızlıca oku, transition sayar. SAI clock aktifse
     bit toggle eder.
     BCLK target: 32 kHz × 64 = 2.048 MHz → 1ms'de ~2000 transition.
     WS target: 32 kHz → 1ms'de ~32 transition. */
  {
    /* Pinler AF6 SAI1 modunda kalır — direkt IDR oku */
    uint32_t bclk_trans = 0, ws_trans = 0;
    uint32_t last_bclk = (GPIOG->IDR >> 1) & 1U;
    uint32_t last_ws   = (GPIOG->IDR >> 2) & 1U;
    /* 1ms boyunca hızlıca samplele (~600 MHz CPU, 600k loop iter ≈ 1ms) */
    for (uint32_t i = 0; i < 600000U; i++) {
      uint32_t cur_bclk = (GPIOG->IDR >> 1) & 1U;
      uint32_t cur_ws   = (GPIOG->IDR >> 2) & 1U;
      if (cur_bclk != last_bclk) { bclk_trans++; last_bclk = cur_bclk; }
      if (cur_ws   != last_ws)   { ws_trans++;   last_ws   = cur_ws; }
    }
    uart_print("[CLK-TRANS] BCLK(PG1) trans=%lu (target ~2000), WS(PG2) trans=%lu (target ~32)\r\n",
               (unsigned long)bclk_trans, (unsigned long)ws_trans);
  }

  /* SAI clock source FIX — CubeMX PCLK2 (300 MHz) seçmiş, INMP441 max 3 MHz
     BCLK destekliyor. HSI (64 MHz) seç → SAI MCKDIV ile 2 MHz BCLK kolay.
     Ayrıca FSOffset = BEFOREFIRSTBIT (I2S Philips 1 BCLK delay). */
  uart_print("[SAI-FIX] Switching clock source PCLK2 (300MHz) -> HSI (64MHz)\r\n");
  {
    RCC_PeriphCLKInitTypeDef PeriphClkInit = {0};
    PeriphClkInit.PeriphClockSelection = RCC_PERIPHCLK_SAI1;
    PeriphClkInit.Sai1ClockSelection   = RCC_SAI1CLKSOURCE_HSI;
    if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInit) != HAL_OK) {
      uart_print("[SAI-FIX] PeriphCLKConfig FAIL\r\n");
    } else {
      uart_print("[SAI-FIX] SAI1 source = HSI OK\r\n");
    }
  }

  /* Re-init SAI after clock source switch (HSI). CubeMX-generated config
     (FALLINGEDGE = sample on RISING edge, FSOffset=FIRSTBIT = FBOFF=0) is
     identical to the working KWS_Ses_N6 / KWS_OLARTIKSES_N6 references —
     do NOT override those fields here. */
  uart_print("[SAI-REINIT] Re-init SAI after HSI clock switch (preserve CubeMX defaults)\r\n");
  __HAL_SAI_DISABLE(&hsai_BlockB1);
  if (HAL_SAI_DeInit(&hsai_BlockB1) != HAL_OK) {
    uart_print("[SAI-REINIT] DeInit FAIL\r\n");
  }
  if (HAL_SAI_Init(&hsai_BlockB1) != HAL_OK) {
    uart_print("[SAI-REINIT] Init FAIL\r\n");
  }
  /* SLOTR'ı tekrar override et (DeInit ile değişebilir) */
  /* BUGFIX: SlotActive bitmap SLOTEN field'inde (bits[31:16]). Eski yazım
   LOW 16 bits'i sıfırlayarak NBSLOT=0 (1 slot/frame) + FBOFF=3 üretiyordu. */
hsai_BlockB1.Instance->SLOTR = (hsai_BlockB1.Instance->SLOTR & 0x0000FFFFU)
                             | ((uint32_t)0x0003U << 16);
  __HAL_SAI_ENABLE(&hsai_BlockB1);
  HAL_Delay(50);
  uart_print("[SAI-REINIT] DONE  CR1=%08lx SR=%08lx SLOTR=%08lx FRCR=%08lx\r\n",
             (unsigned long)hsai_BlockB1.Instance->CR1,
             (unsigned long)hsai_BlockB1.Instance->SR,
             (unsigned long)hsai_BlockB1.Instance->SLOTR,
             (unsigned long)hsai_BlockB1.Instance->FRCR);

  /* Yeniden BCLK/WS transition counter — fix sonrası clock hala üretiliyor mu? */
  {
    uint32_t sai_freq = HAL_RCCEx_GetPeriphCLKFreq(RCC_PERIPHCLK_SAI1);
    uart_print("[SAI-CLK] HAL kernel freq = %lu Hz  (HSI=64MHz, PCLK2=300MHz)\r\n",
               (unsigned long)sai_freq);
    uint32_t bclk_trans = 0, ws_trans = 0;
    uint32_t last_bclk = (GPIOG->IDR >> 1) & 1U;
    uint32_t last_ws   = (GPIOG->IDR >> 2) & 1U;
    uint32_t t_start = DWT->CYCCNT;
    for (uint32_t i = 0; i < 600000U; i++) {
      uint32_t cur_bclk = (GPIOG->IDR >> 1) & 1U;
      uint32_t cur_ws   = (GPIOG->IDR >> 2) & 1U;
      if (cur_bclk != last_bclk) { bclk_trans++; last_bclk = cur_bclk; }
      if (cur_ws   != last_ws)   { ws_trans++;   last_ws   = cur_ws; }
    }
    uint32_t t_end = DWT->CYCCNT;
    uint32_t loop_cy = t_end - t_start;
    uint32_t loop_us = loop_cy / (SystemCoreClock / 1000000U);
    /* BCLK frekansı: transition / 2 = bclk cycles; freq = bclk_cycles / time_s.
       OVERFLOW FIX: uint64_t kullan (87504 * 1e6 = 8.75e10 > uint32 max). */
    uint64_t bclk_hz_64 = ((uint64_t)bclk_trans * 1000000ULL) / (2ULL * (uint64_t)(loop_us ? loop_us : 1U));
    uint64_t ws_hz_64   = ((uint64_t)ws_trans   * 1000000ULL) / (2ULL * (uint64_t)(loop_us ? loop_us : 1U));
    uint32_t bclk_hz = (uint32_t)bclk_hz_64;
    uint32_t ws_hz   = (uint32_t)ws_hz_64;
    uart_print("[CLK-AFTER-FIX] BCLK trans=%lu WS trans=%lu loop=%lu us\r\n",
               (unsigned long)bclk_trans, (unsigned long)ws_trans, (unsigned long)loop_us);
    uart_print("[CLK-AFTER-FIX] BCLK ~%lu Hz, WS ~%lu Hz (target BCLK=2048000, WS=32000)\r\n",
               (unsigned long)bclk_hz, (unsigned long)ws_hz);

    /* SAI register state — MCKDIV ve diğer bits */
    uint32_t cr1 = hsai_BlockB1.Instance->CR1;
    uint32_t mckdiv = (cr1 >> 20) & 0x3FU;  /* SAI_xCR1 bits [25:20] = MCKDIV */
    uart_print("[CLK-AFTER-FIX] CR1=%08lx MCKDIV=%lu (kernel/MCKDIV/2 = BCLK)\r\n",
               (unsigned long)cr1, (unsigned long)mckdiv);
  }

  /* PA3 PROBE (mic SD pin — bu pin INPUT olarak doğru test edilir) */
  {
    GPIO_InitTypeDef gpp = {0};
    uint8_t pu_a3, pd_a3;
    gpp.Pin = GPIO_PIN_3; gpp.Mode = GPIO_MODE_INPUT;
    gpp.Pull = GPIO_PULLUP;   HAL_GPIO_Init(GPIOA, &gpp); HAL_Delay(2);
    pu_a3 = (uint8_t)HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_3);
    gpp.Pull = GPIO_PULLDOWN; HAL_GPIO_Init(GPIOA, &gpp); HAL_Delay(2);
    pd_a3 = (uint8_t)HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_3);
    gpp.Mode = GPIO_MODE_AF_PP; gpp.Pull = GPIO_NOPULL;
    gpp.Speed = GPIO_SPEED_FREQ_HIGH; gpp.Alternate = GPIO_AF6_SAI1;  /* HIGH speed */
    HAL_GPIO_Init(GPIOA, &gpp);
    uart_print("[PROBE] PA3 (SD) pu=%u pd=%u (mic driver test - bu pin INPUT, INMP441 OUTPUT)\r\n",
               (unsigned)pu_a3, (unsigned)pd_a3);
  }

  /* GPIO speed HIGH override — PG1 (BCLK) ve PG2 (WS) için
     CubeMX FREQ_LOW set etmiş; 2 MHz BCLK için yetersiz olabilir (rise/fall time). */
  {
    GPIO_InitTypeDef gpp = {0};
    gpp.Pin = GPIO_PIN_1 | GPIO_PIN_2;
    gpp.Mode = GPIO_MODE_AF_PP;
    gpp.Pull = GPIO_NOPULL;
    gpp.Speed = GPIO_SPEED_FREQ_HIGH;
    gpp.Alternate = GPIO_AF6_SAI1;
    HAL_GPIO_Init(GPIOG, &gpp);
    uart_print("[GPIO-SPEED] PG1 PG2 speed -> HIGH (BCLK/WS rise/fall time)\r\n");
  }

  /* SAI REGISTER FULL DUMP — config'in gerçekten ne olduğunu göstermek için */
  {
    uint32_t cr1 = hsai_BlockB1.Instance->CR1;
    uint32_t cr2 = hsai_BlockB1.Instance->CR2;
    uint32_t frcr = hsai_BlockB1.Instance->FRCR;
    uint32_t slotr = hsai_BlockB1.Instance->SLOTR;
    uint32_t sr = hsai_BlockB1.Instance->SR;
    uart_print("[SAI-REG] CR1=%08lx  CR2=%08lx  FRCR=%08lx  SLOTR=%08lx  SR=%08lx\r\n",
               (unsigned long)cr1, (unsigned long)cr2, (unsigned long)frcr,
               (unsigned long)slotr, (unsigned long)sr);
    /* SLOTR decode */
    uint32_t fboff = slotr & 0x1FU;
    uint32_t slotsz = (slotr >> 6) & 0x3U;
    uint32_t nbslot = (slotr >> 8) & 0xFU;
    uint32_t sloten = (slotr >> 16) & 0xFFFFU;
    uart_print("[SAI-SLOTR] FBOFF=%lu SLOTSZ=%lu NBSLOT=%lu SLOTEN=%04lx\r\n",
               (unsigned long)fboff, (unsigned long)slotsz,
               (unsigned long)nbslot, (unsigned long)sloten);
    /* CR1 decode */
    uint32_t mckdiv = (cr1 >> 20) & 0x3FU;
    uint32_t ckstr  = (cr1 >> 9) & 0x1U;
    uint32_t lsbfirst = (cr1 >> 8) & 0x1U;
    uint32_t ds = (cr1 >> 5) & 0x7U;
    uint32_t prtcfg = (cr1 >> 2) & 0x3U;
    uint32_t mode = cr1 & 0x3U;
    uart_print("[SAI-CR1] MODE=%lu PRTCFG=%lu DS=%lu LSBFIRST=%lu CKSTR=%lu MCKDIV=%lu\r\n",
               (unsigned long)mode, (unsigned long)prtcfg, (unsigned long)ds,
               (unsigned long)lsbfirst, (unsigned long)ckstr, (unsigned long)mckdiv);
    /* SR decode */
    uart_print("[SAI-SR] OVRUDR=%lu MUTEDET=%lu WCKCFG=%lu FREQ=%lu CNRDY=%lu AFSDET=%lu LFSDET=%lu FLVL=%lu\r\n",
               (unsigned long)(sr & 1U), (unsigned long)((sr>>1)&1U),
               (unsigned long)((sr>>2)&1U), (unsigned long)((sr>>3)&1U),
               (unsigned long)((sr>>4)&1U), (unsigned long)((sr>>5)&1U),
               (unsigned long)((sr>>6)&1U), (unsigned long)((sr>>16)&7U));
  }

  /* SAI->DR DİREKT POLLING — DMA bypass, peripheral'dan ham 16 sample oku */
  {
    uart_print("[SAI-DR] Direct polling 16 raw samples from SAI->DR:\r\n");
    for (int i = 0; i < 16; i++) {
      /* FREQ flag bekle (FIFO'da data var) */
      uint32_t timeout = 100000U;
      while (((hsai_BlockB1.Instance->SR >> 3) & 1U) == 0 && --timeout) { /* busy wait */ }
      if (timeout == 0) {
        uart_print("[SAI-DR] timeout @i=%d (FREQ flag yok)\r\n", i);
        break;
      }
      uint32_t raw = hsai_BlockB1.Instance->DR;
      /* Tüm interpretation'lar */
      int32_t s_lsb_align = ((int32_t)raw << 8) >> 8;     /* assume LSB-aligned 24-bit */
      int32_t s_msb_align = (int32_t)raw >> 8;            /* assume MSB-aligned 24-bit */
      uart_print("[SAI-DR] #%d raw=%08lx  lsbAlign=%ld  msbAlign=%ld\r\n",
                 i, (unsigned long)raw,
                 (long)s_lsb_align, (long)s_msb_align);
    }
  }
  #if 0  /* eski HPDMA diagnostic blokları (GPDMA migration sonrası kaldırıldı) */
  uart_print("[DR-NOW] SAI_DR_raw=%08lx signed24=%ld\r\n",
             (unsigned long)sai_dr_now, (long)sai_dr_se);

  /* DMA kanal güvenlik durumunu doğrula. CTR1.SSEC (bit11) ve CTR1.DSEC
     (bit27) 1 ise DMA secure attribute ile transaction gönderir; NS AXISRAM
     yazımı RIF tarafından sessizce drop edilir, sentinel pcm_buf'ta kalır.
     Aynı şekilde HPDMA1->SECCFGR ch0 bit 0 = 1 ise kanal secure. NS bu
     register'ları read-only olarak görebilir (Secure side'da set edildi). */
  uart_print("[RIF] HPDMA1.SECCFGR=%08lx HPDMA1.PRIVCFGR=%08lx\r\n",
             (unsigned long)HPDMA1->SECCFGR, (unsigned long)HPDMA1->PRIVCFGR);
  uart_print("[RIF] ch0.CTR1=%08lx (SSEC bit11=%lu DSEC bit27=%lu) CCIDCFGR=%08lx\r\n",
             (unsigned long)HPDMA1_Channel0->CTR1,
             (unsigned long)((HPDMA1_Channel0->CTR1 >> 11) & 1),
             (unsigned long)((HPDMA1_Channel0->CTR1 >> 27) & 1),
             (unsigned long)HPDMA1_Channel0->CCIDCFGR);

  /* SANITY TEST — DMA gerçekten yazabiliyor mu? SAI'siz, RAM-to-RAM memcpy
     test. handle_HPDMA1_Channel0 SAI için Init edilmiş ama HAL_DMA_Start
     ile geçici manual transfer yapabiliriz. pcm_buf_a'ya başka bir
     RAM'den 8 word kopyala, sonra ilk 4 word'üne bak. Eğer hâlâ deadbeef
     ise DMA gerçekten destination'a yazamıyor demek (SAI'den bağımsız).
     Sonra HAL_DMA_DeInit ile temizle ki SAI Init MSP yine bağlasın. */
  {
    static const uint32_t test_src[8] = {
      0x11112222, 0x33334444, 0x55556666, 0x77778888,
      0x9999AAAA, 0xBBBBCCCC, 0xDDDDEEEE, 0x12345678
    };
    /* DMA'yı abort + reinit memcpy modunda */
    HAL_DMA_Abort(&handle_HPDMA1_Channel0);
    HAL_DMA_DeInit(&handle_HPDMA1_Channel0);
    handle_HPDMA1_Channel0.Instance = HPDMA1_Channel0;
    handle_HPDMA1_Channel0.Init.Request = DMA_REQUEST_SW;  /* mem-to-mem */
    handle_HPDMA1_Channel0.Init.BlkHWRequest = DMA_BREQ_SINGLE_BURST;
    handle_HPDMA1_Channel0.Init.Direction = DMA_MEMORY_TO_MEMORY;
    handle_HPDMA1_Channel0.Init.SrcInc = DMA_SINC_INCREMENTED;
    handle_HPDMA1_Channel0.Init.DestInc = DMA_DINC_INCREMENTED;
    handle_HPDMA1_Channel0.Init.SrcDataWidth = DMA_SRC_DATAWIDTH_WORD;
    handle_HPDMA1_Channel0.Init.DestDataWidth = DMA_DEST_DATAWIDTH_WORD;
    handle_HPDMA1_Channel0.Init.Priority = DMA_LOW_PRIORITY_LOW_WEIGHT;
    handle_HPDMA1_Channel0.Init.SrcBurstLength = 1;
    handle_HPDMA1_Channel0.Init.DestBurstLength = 1;
    handle_HPDMA1_Channel0.Init.TransferAllocatedPort =
        DMA_SRC_ALLOCATED_PORT1 | DMA_DEST_ALLOCATED_PORT1;  /* iki yan AXI */
    handle_HPDMA1_Channel0.Init.TransferEventMode = DMA_TCEM_BLOCK_TRANSFER;
    handle_HPDMA1_Channel0.Init.Mode = DMA_NORMAL;
    HAL_DMA_Init(&handle_HPDMA1_Channel0);

    HAL_StatusTypeDef st = HAL_DMA_Start(&handle_HPDMA1_Channel0,
                                         (uint32_t)test_src,
                                         (uint32_t)pcm_buf_a,
                                         8U * 4U);  /* 32 byte */
    HAL_StatusTypeDef pt = HAL_DMA_PollForTransfer(&handle_HPDMA1_Channel0,
                                                   HAL_DMA_FULL_TRANSFER, 100U);
    uart_print("[MEMCPY] start=%d poll=%d errc=%lx buf[0..3]=%08lx %08lx %08lx %08lx\r\n",
               (int)st, (int)pt,
               (unsigned long)handle_HPDMA1_Channel0.ErrorCode,
               (unsigned long)pcm_buf_a[0], (unsigned long)pcm_buf_a[1],
               (unsigned long)pcm_buf_a[2], (unsigned long)pcm_buf_a[3]);

    /* Restore SAI-Init configuration ki HAL_SAI_Receive_DMA çalışsın */
    HAL_DMA_DeInit(&handle_HPDMA1_Channel0);
    /* sentinel'i geri yaz */
    for (uint32_t i = 0; i < PCM_HALF_INT32; i++) pcm_buf_a[i] = 0xDEADBEEF;
    /* SAI MSP yeniden init etsin: SAI deinit + init */
    HAL_SAI_DeInit(&hsai_BlockB1);
    MX_SAI1_Init();
    /* SAI1_Init 2 USER CODE FIFOTHRESHOLD override'u tekrar uygula */
    __HAL_SAI_DISABLE(&hsai_BlockB1);
    hsai_BlockB1.Instance->CR2 = (hsai_BlockB1.Instance->CR2 & ~SAI_xCR2_FTH_Msk)
                               | SAI_FIFOTHRESHOLD_EMPTY;
    __HAL_SAI_ENABLE(&hsai_BlockB1);
  }
  #endif  /* eski HPDMA diagnostic blokları */
  uart_print("[KWS_N6_NS_POLLING] capture+inference loop running\r\n");

#if KWS_NPU_SELFTEST
  /* NPU sayısal self-test — TÜM init tamamlandıktan sonra çağrılır.
     while(1){} ile sonsuza kadar durur, normal mikrofon döngüsüne girilmez. */
  kws_npu_selftest();
#endif
#if (KWS_CPU_BUILD && KWS_CPU_IRL_TEST)
  /* CPU IRL test mode: mic + inference + UART label loop.
     PuTTY ile interaktif test, KWS_NPU_BENCH'i bypass eder. */
  kws_cpu_irl_loop();
#elif KWS_NPU_BENCH
  /* n=20 ardışık inference latency + 6-vector accuracy.
     Sade log (dump'sız). while(1){} ile durur. */
  kws_npu_bench();
#endif
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  uart_print("[KWS_N6_NS] WHILE entered\r\n");
  uint32_t alive_last = HAL_GetTick();
  uint32_t chunk_count = 0, sai_err_count = 0;
  uint32_t iter = 0;
  while (1)
  {
    iter++;
    int verbose = (iter <= 3);  /* ilk 3 iter için yoğun tracing */

    if (verbose) uart_print("[L%lu] start\r\n", (unsigned long)iter);

    /* 'a' key → soft reset (non-blocking) */
    {
      uint8_t rx;
      if (HAL_UART_Receive(&hlpuart1, &rx, 1, 0) == HAL_OK) {
        if (rx == 'a' || rx == 'A') {
          uart_print("\r\n[KWS_N6_NS] soft reset via 'a' key...\r\n");
          HAL_Delay(50);
          NVIC_SystemReset();
        }
      }
    }
    if (verbose) uart_print("[L%lu] uart_check ok\r\n", (unsigned long)iter);

    /* MANUEL CPU POLLING — POLL_BOOT testinde çalışmış pattern. */
    if (verbose) uart_print("[L%lu] poll_start SR=%08lx\r\n",
                            (unsigned long)iter,
                            (unsigned long)hsai_BlockB1.Instance->SR);
    uint32_t got = 0;
    uint32_t t0 = HAL_GetTick();
    while (got < PCM_HALF_INT32 && (HAL_GetTick() - t0) < 200U) {
      if (hsai_BlockB1.Instance->SR & SAI_xSR_FREQ) {
        pcm_chunk[got++] = (int32_t)hsai_BlockB1.Instance->DR;
      }
    }
    HAL_StatusTypeDef st = (got == PCM_HALF_INT32) ? HAL_OK : HAL_TIMEOUT;
    if (verbose) uart_print("[L%lu] poll_end got=%lu st=%d  elapsed=%lu ms\r\n",
                            (unsigned long)iter,
                            (unsigned long)got, (int)st,
                            (unsigned long)(HAL_GetTick() - t0));

    if (st == HAL_OK) {
      chunk_count++;
#if MIC_DIAG
      if (verbose) uart_print("[L%lu] before mic_diag\r\n", (unsigned long)iter);
      mic_diag_feed(pcm_chunk, PCM_HALF_INT32);
      if (verbose) uart_print("[L%lu] mic_diag ok\r\n", (unsigned long)iter);
#endif
      if (verbose) uart_print("[L%lu] before mel_push\r\n", (unsigned long)iter);
      int mel_ret = mel_features_push(pcm_chunk, PCM_HALF_INT32);
      if (verbose) uart_print("[L%lu] mel_push=%d\r\n", (unsigned long)iter, mel_ret);
      if (mel_ret) {
        uart_print("[INFER] start iter=%lu\r\n", (unsigned long)iter);
        mel_features_get(mel_buf);
        run_inference();
        uart_print("[INFER] done\r\n");
#if KWS_MODE == KWS_MODE_BENCHMARK
        bench_collect();
#endif
      }
    } else {
      sai_err_count++;
      if (verbose) uart_print("[L%lu] TIMEOUT got=%lu / need %lu\r\n",
                              (unsigned long)iter,
                              (unsigned long)got,
                              (unsigned long)PCM_HALF_INT32);
    }
    if (verbose) uart_print("[L%lu] end\r\n", (unsigned long)iter);

    /* Liveness/health her saniye */
    uint32_t now = HAL_GetTick();
    if ((now - alive_last) >= 1000U) {
      alive_last = now;
      uart_print("[ALIVE] t=%lu iter=%lu chunks=%lu errs=%lu SAI_SR=%08lx\r\n",
                 (unsigned long)now,
                 (unsigned long)iter,
                 (unsigned long)chunk_count,
                 (unsigned long)sai_err_count,
                 (unsigned long)hsai_BlockB1.Instance->SR);
    }
    /* USER CODE END WHILE */

  MX_X_CUBE_AI_Process();
    /* USER CODE BEGIN 3 */
  }
  /* USER CODE END 3 */
}

/**
  * @brief CACHEAXI Initialization Function
  * @param None
  * @retval None
  */
static void MX_CACHEAXI_Init(void)
{

  /* USER CODE BEGIN CACHEAXI_Init 0 */

  /* USER CODE END CACHEAXI_Init 0 */

  /* USER CODE BEGIN CACHEAXI_Init 1 */

  /* USER CODE END CACHEAXI_Init 1 */
  hcacheaxi.Instance = CACHEAXI;
  if (HAL_CACHEAXI_Init(&hcacheaxi) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN CACHEAXI_Init 2 */

  /* USER CODE END CACHEAXI_Init 2 */

}

/**
  * @brief GPDMA1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPDMA1_Init(void)
{

  /* USER CODE BEGIN GPDMA1_Init 0 */

  /* USER CODE END GPDMA1_Init 0 */

  /* Peripheral clock enable */
  __HAL_RCC_GPDMA1_CLK_ENABLE();

  /* GPDMA1 interrupt Init */
    HAL_NVIC_SetPriority(GPDMA1_Channel0_IRQn, 0, 0);
    HAL_NVIC_EnableIRQ(GPDMA1_Channel0_IRQn);

  /* USER CODE BEGIN GPDMA1_Init 1 */

  /* USER CODE END GPDMA1_Init 1 */
  /* USER CODE BEGIN GPDMA1_Init 2 */

  /* USER CODE END GPDMA1_Init 2 */

}

/**
  * @brief LPUART1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_LPUART1_UART_Init(void)
{

  /* USER CODE BEGIN LPUART1_Init 0 */

  /* USER CODE END LPUART1_Init 0 */

  /* USER CODE BEGIN LPUART1_Init 1 */

  /* USER CODE END LPUART1_Init 1 */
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
  if (HAL_UART_Init(&hlpuart1) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_UARTEx_SetTxFifoThreshold(&hlpuart1, UART_TXFIFO_THRESHOLD_1_8) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_UARTEx_SetRxFifoThreshold(&hlpuart1, UART_RXFIFO_THRESHOLD_1_8) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_UARTEx_DisableFifoMode(&hlpuart1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN LPUART1_Init 2 */

  /* USER CODE END LPUART1_Init 2 */

}

/**
  * @brief SAI1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_SAI1_Init(void)
{

  /* USER CODE BEGIN SAI1_Init 0 */

  /* USER CODE END SAI1_Init 0 */

  /* USER CODE BEGIN SAI1_Init 1 */

  /* USER CODE END SAI1_Init 1 */
  hsai_BlockB1.Instance = SAI1_Block_B;
  hsai_BlockB1.Init.Protocol = SAI_FREE_PROTOCOL;
  hsai_BlockB1.Init.AudioMode = SAI_MODEMASTER_RX;
  hsai_BlockB1.Init.DataSize = SAI_DATASIZE_24;
  hsai_BlockB1.Init.FirstBit = SAI_FIRSTBIT_MSB;
  hsai_BlockB1.Init.ClockStrobing = SAI_CLOCKSTROBING_FALLINGEDGE;
  hsai_BlockB1.Init.Synchro = SAI_ASYNCHRONOUS;
  hsai_BlockB1.Init.OutputDrive = SAI_OUTPUTDRIVE_ENABLE;
  hsai_BlockB1.Init.NoDivider = SAI_MASTERDIVIDER_ENABLE;
  hsai_BlockB1.Init.FIFOThreshold = SAI_FIFOTHRESHOLD_EMPTY;
  hsai_BlockB1.Init.AudioFrequency = SAI_AUDIO_FREQUENCY_32K;
  hsai_BlockB1.Init.SynchroExt = SAI_SYNCEXT_DISABLE;
  hsai_BlockB1.Init.MckOutput = SAI_MCK_OUTPUT_DISABLE;
  hsai_BlockB1.Init.MonoStereoMode = SAI_STEREOMODE;
  hsai_BlockB1.Init.CompandingMode = SAI_NOCOMPANDING;
  hsai_BlockB1.Init.PdmInit.Activation = DISABLE;
  hsai_BlockB1.Init.PdmInit.MicPairsNbr = 1;
  hsai_BlockB1.Init.PdmInit.ClockEnable = SAI_PDM_CLOCK1_ENABLE;
  hsai_BlockB1.FrameInit.FrameLength = 64;
  hsai_BlockB1.FrameInit.ActiveFrameLength = 32;
  /* INMP441 = Philips I2S: MSB, WS kenarından 1 BCLK gecikmeli gelir.
     SAI'de bu BEFOREFIRSTBIT (FBOFF=3) + CHANNEL_IDENTIFICATION ile karşılanır.
     FIRSTBIT (FBOFF=0) yanlış pencereden okur → bit shift → sample bazen 0x7FFFFF
     civarı (komşu bit=1), bazen küçük (komşu bit=0) → clip 800/800 ↔ 0/800
     dalgalanması. Referans projeler farklı mic (PDM/codec) için FIRSTBIT
     kullanmış olabilir; INMP441 için bu yanlış. */
  hsai_BlockB1.FrameInit.FSDefinition = SAI_FS_CHANNEL_IDENTIFICATION;
  hsai_BlockB1.FrameInit.FSPolarity = SAI_FS_ACTIVE_LOW;
  hsai_BlockB1.FrameInit.FSOffset = SAI_FS_BEFOREFIRSTBIT;
  hsai_BlockB1.SlotInit.FirstBitOffset = 0;
  hsai_BlockB1.SlotInit.SlotSize = SAI_SLOTSIZE_32B;
  hsai_BlockB1.SlotInit.SlotNumber = 2;
  hsai_BlockB1.SlotInit.SlotActive = 0x0000FFFF;
  if (HAL_SAI_Init(&hsai_BlockB1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN SAI1_Init 2 */
  /* CubeMX FIFOTHRESHOLD_EMPTY default'unu HF'ye çevir + SlotActive maskını
     0xFFFF (16 slot) yerine 0x0003 (sadece slot 0,1) yap. SlotNumber=2 ile
     çakışma, hardware belirsiz davranabilir.
     SAI'yi MANUEL ENABLE ETMEYİZ: HAL_SAI_Receive (polling) ilk çağrıda
     state machine üzerinden ENABLE eder. Manuel enable BUSY_RX state ile
     çakışır → HAL_BUSY döner → sai_err_count infinity. */
  __HAL_SAI_DISABLE(&hsai_BlockB1);
  hsai_BlockB1.Instance->CR2 = (hsai_BlockB1.Instance->CR2 & ~SAI_xCR2_FTH_Msk)
                             | SAI_FIFOTHRESHOLD_EMPTY;
  /* BUGFIX: SlotActive bitmap SLOTEN field'inde (bits[31:16]). Eski yazım
   LOW 16 bits'i sıfırlayarak NBSLOT=0 (1 slot/frame) + FBOFF=3 üretiyordu. */
hsai_BlockB1.Instance->SLOTR = (hsai_BlockB1.Instance->SLOTR & 0x0000FFFFU)
                             | ((uint32_t)0x0003U << 16);
  hsai_BlockB1.Init.FIFOThreshold = SAI_FIFOTHRESHOLD_EMPTY;
  hsai_BlockB1.SlotInit.SlotActive = 0x0003;
  /* USER CODE END SAI1_Init 2 */

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  /* USER CODE BEGIN MX_GPIO_Init_1 */

  /* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOE_CLK_ENABLE();
  __HAL_RCC_GPIOG_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */
#if MIC_DIAG
static void mic_diag_feed(const int32_t *p, uint32_t n_int32)
{
  for (uint32_t i = 0; i + 1 < n_int32; i += 2) {
    int32_t sL = (p[i]     << 8) >> 8;
    int32_t sR = (p[i + 1] << 8) >> 8;
    diag_sumL2 += (uint64_t)((int64_t)sL * sL);
    diag_sumR2 += (uint64_t)((int64_t)sR * sR);
    if (sL > diag_pkL_p) diag_pkL_p = sL;
    if (sL < diag_pkL_n) diag_pkL_n = sL;
    if (sR > diag_pkR_p) diag_pkR_p = sR;
    if (sR < diag_pkR_n) diag_pkR_n = sR;
    diag_n++;
  }
  if (++diag_push >= 10U) {
    diag_push = 0;
    uint32_t rmsL = (diag_n) ? (uint32_t)sqrtf((float)((double)diag_sumL2 / diag_n)) : 0;
    uint32_t rmsR = (diag_n) ? (uint32_t)sqrtf((float)((double)diag_sumR2 / diag_n)) : 0;
    uart_print("[MIC] L:rms=%lu pk=%ld..%ld R:rms=%lu pk=%ld..%ld n=%lu\r\n",
               (unsigned long)rmsL, (long)diag_pkL_n, (long)diag_pkL_p,
               (unsigned long)rmsR, (long)diag_pkR_n, (long)diag_pkR_p,
               (unsigned long)diag_n);
    /* Sanity: PA3 must be AF6 (SAI1_SD_B). */
    uint32_t moder = GPIOA->MODER;
    uint32_t afrl  = GPIOA->AFR[0];
    uart_print("[PIN] PA3 MODER[6:7]=%lx AFRL[12:15]=%lx (need 10 / 6)\r\n",
               (unsigned long)((moder >> 6) & 0x3),
               (unsigned long)((afrl  >> 12) & 0xF));
    diag_sumL2 = diag_sumR2 = 0;
    diag_pkL_p = diag_pkR_p = 0;
    diag_pkL_n = diag_pkR_n = 0;
    diag_n = 0;
  }
}
#endif

#if KWS_MODE == KWS_MODE_BENCHMARK
static void bench_stats_calc(uint32_t *cy, uint32_t n, uint32_t mhz,
                              float *mean_us, float *std_us,
                              uint32_t *min_us, uint32_t *max_us)
{
  uint64_t sum = 0;
  *min_us = cy[0] / mhz; *max_us = cy[0] / mhz;
  for (uint32_t i = 0; i < n; i++) {
    sum += cy[i];
    if (cy[i] / mhz < *min_us) *min_us = cy[i] / mhz;
    if (cy[i] / mhz > *max_us) *max_us = cy[i] / mhz;
  }
  float mean_cy = (float)(sum / n);
  *mean_us = mean_cy / (float)mhz;
  float var = 0.0f;
  for (uint32_t i = 0; i < n; i++) {
    float d = (float)cy[i] - mean_cy;
    var += d * d;
  }
  *std_us = sqrtf(var / (float)n) / (float)mhz;
}

static void bench_collect(void)
{
  if (bench_done) return;
  bench_preproc_cy[bench_idx] = mel_features_last_preproc_cycles();
  bench_infer_cy[bench_idx]   = last_infer_cycles;
  if (++bench_idx >= BENCH_N) { bench_done = 1; bench_print(); }
}

static void bench_print(void)
{
  uint32_t mhz = SystemCoreClock / 1000000U;
  float pm, ps, im, is;
  uint32_t pmn, pmx, imn, imx;
  bench_stats_calc(bench_preproc_cy, BENCH_N, mhz, &pm, &ps, &pmn, &pmx);
  bench_stats_calc(bench_infer_cy,   BENCH_N, mhz, &im, &is, &imn, &imx);
  char spm[16], sps[16], sim[16], sis[16];
  fmt_float(spm, sizeof(spm), pm, 2); fmt_float(sps, sizeof(sps), ps, 2);
  fmt_float(sim, sizeof(sim), im, 2); fmt_float(sis, sizeof(sis), is, 2);
  uart_print("\r\n===== BENCHMARK (%s) =====\r\n", BENCH_MODEL);
  uart_print("CPU: %u MHz | n=%u\r\n", (unsigned)mhz, (unsigned)BENCH_N);
  uart_print("preproc_us: mean=%s std=%s min=%u max=%u\r\n",
             spm, sps, (unsigned)pmn, (unsigned)pmx);
  uart_print("infer_us  : mean=%s std=%s min=%u max=%u\r\n",
             sim, sis, (unsigned)imn, (unsigned)imx);
  uart_print("CSV: %s,%s,%s,%s,%u,%s,%s,%u,%u,%s,%s\r\n",
             BENCH_MODEL, BENCH_DATASET, BENCH_ARCH, BENCH_BOARD,
             (unsigned)BENCH_N, sim, sis, (unsigned)imn, (unsigned)imx,
             spm, sps);
  uart_print("===========================\r\n\r\n");
}
#endif
/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
