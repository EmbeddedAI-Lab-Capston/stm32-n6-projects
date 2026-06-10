# STM32N6 Bitirme Raporu — Ham Materyal

**Üretim tarihi:** 2026-05-30
**Kapsam:** STM32N6 (NUCLEO-N657X0-Q) üzerinde 3 ayrı KWS bring-up çalışmasının
(KWS_Ses_N6, KWS_Basinc_N6, KWS_Deploy_N6) **detay kaybetmeden** toplandığı
ham materyal. Workspace MD'leri + Claude auto-memory + CSV + 9 JSONL session
parse (~55 MB ham log) kaynaklı.

**Kullanım:** Bu rapor doğrudan PDF/dergi haline getirilmek için değil,
kullanıcının ayıklayıp seçeceği ham havuzdur. Her iddia kaynağa bağlı
(`{path}` veya `{session-id}` kısaltmaları). Özetleme yapılmadı; sayılar,
kod alıntıları, register dump'ları orijinal kaynaklardan birebir aktarıldı.

**Kaynak yolları (kısaltmalar):**
- `KWSN6F/` = `d:/kodlama/Stm32Workplace/KWS_N6_FINAL/`
- `NS_TUZ` = `d:/kodlama/Stm32Workplace/STM32N6_NS_TUZAKLAR.md`
- `DMA_DIA` = `d:/kodlama/Stm32Workplace/STM32N6_DMA_DIAGNOSE_REPORT.md`
- `PORT` = `d:/kodlama/Stm32Workplace/PORT_REPORT.md`
- `STAI_FIX` = `d:/kodlama/Stm32Workplace/STM32N6_STAI_INPUT_BUFFER_FIX.md`
- `INV` = `d:/kodlama/Stm32Workplace/KWS_N6_FINAL/docs/NPU_INVESTIGATION_REPORT.md`
- `DURUM` = `d:/kodlama/Stm32Workplace/KWS_N6_FINAL/DURUM_RAPORU.md`
- `N6EXP/` = `d:/kodlama/Stm32Workplace/N6_EXPERIMENTAL_TEST/`
- `SES_RAP` = `N6EXP/KWS_SES_N6_FINAL_RAPOR.md`
- `BAS_RAP` = `N6EXP/KWS_BASINC_N6_FINAL_RAPOR.md` (mirror: `KWSN6F/KWS_BASINC_N6_FINAL_RAPOR.md`)
- `DEP_RAP` = `KWSN6F/KWS_DEPLOY_N6_NPU_FINAL_RAPOR.md`
- `ST_BUG` = `N6EXP/ST_BUG_REPORT_TCRESNET_NPU_PERMUTATION.md`
- `STOP` = `d:/kodlama/Stm32Workplace/N6_PROJECT_STOP.md`
- `MEM/` = `C:/Users/muham/.claude/projects/d--kodlama-Stm32Workplace/memory/`
- `CSV_MASTER` = `d:/kodlama/Stm32Workplace/BenchmarkOzet/benchmark_MASTER.csv`

**Session ID kısaltmaları (parse edilmiş JSONL):**
- `S03A` = 2a1a30fd (2026-05-03, 0.7 MB, 163 satır) — H7 benchmark normalizasyon
- `S03B` = c1094e51 (2026-05-03→05-09, 5.75 MB, 1729 satır) — H7 proje analizi + N6 ilk CubeMX
- `S09A` = caecd6ea (2026-05-09, 0.15 MB) — GitHub push
- `S09B` = aae36c99 (2026-05-09→05-23, 20.75 MB, 4748 satır) — **EN BÜYÜK**, KWS_N6_FINAL bring-up + DMA + cache + EP2 keşfi
- `S23` = d6312ed4 (2026-05-23→05-29, 12.25 MB, 3959 satır) — NPU diagnose + cache fix + CPU runtime kararı + STAI fix
- `S29A` = f865ea00 (2026-05-29, 4.06 MB, 1771 satır) — STEdgeAI 4.0.0 CLI pipeline keşif + KWS_N6_TZ_TEST
- `S29B` = 86050c9a (2026-05-29, 3.25 MB, 1533 satır) — KWS_Ses_N6 4 build + NS-side PLL fix
- `S29C` = aa8f6164 (2026-05-29, 5.73 MB, 2620 satır) — KWS_BASINC_N6 + STAI scratch FIX
- `S30A` = b3eacc5c (2026-05-29→30, 2.79 MB, 1057 satır) — KWS_DEPLOY_N6 + WISDM + ATONN CPU SW workaround keşfi

---

## Bölüm 0 — Üst Yönetici Özet

3 farklı KWS pipeline'ı STM32N6 NPU üzerinde deneysel olarak ayağa kaldırıldı.
Sonuç matrisi:

| Proje | Sensör | Model sayısı | NPU build | CPU SW build | NPU latency | Accuracy |
|---|---|---|---|---|---|---|
| **KWS_Ses_N6** | INMP441 mic | 4 (DNN+TC-ResNet+DS-CNN NPU + TC-ResNet CPU SW) | ✅ deployed | ✅ TC-ResNet 6/6 PASS | DNN 733 µs / TC-ResNet 1.42 ms / DS-CNN 3.08 ms / CPU SW 20.6 ms | NPU TC-ResNet 1/6 (ATONN bug); CPU 6/6 |
| **KWS_Basinc_N6** | BME280 (donanım sorununda) | 4 INT8 (anomaly_cnn/mlp + weather_cnn/mlp) | ✅ deployed | — | 712 / 376 / 1860 / 724 µs | anomaly_cnn 13/20 (STAI fix sonrası, kalan 7 ATONN permute) |
| **KWS_Deploy_N6** | MPU6050 (sensor bağlı değil) | 2 NPU + 2 CPU SW | ✅ deployed | ✅ 6/6 PASS her ikisi | NPU CNN1D 2.31 ms / MLP 1.31 ms; CPU SW CNN1D 117.5 ms / MLP 5.0 ms | NPU 0/6 (ATONN bug); CPU SW byte-byte Python birebir |

**Ana bulgular:**
1. **TrustZone STM32N6'da kapatılamaz** — FSBL+S+NS chain mimari zorunluluk. {`MEM/stm32n6_tz_mandatory.md`}
2. **HPDMA/GPDMA NS context'te AXISRAM'e silent write drop** (40+ hipotez denendi, silicon errata seviyesi). Polling fallback. {`DMA_DIA`}
3. **CPU D-cache + NPU CACHEAXI çift flush gerek** — tek başına npu_cache_* yetmez. {`MEM/stm32n6_cpu_dcache_npu_coherency.md`}
4. **STAI `stai_network_get_inputs()` SCRATCH adresi dönüyor** — gerçek input network.c'de hardcoded offset'te. Hardcoded `NPU_REAL_IN_ADDR` workaround. {`STAI_FIX`}
5. **ATONN v1.1.3-262 class index permutation bug** — 7+ INT8 modelde compile-aşaması output channel scramble. ST tarafı bug, raporu hazır. {`ST_BUG`}
6. **NS-side PLL aktivasyon** — AppliSecure FSBL_PORT_SystemClock_Config guard'ı yanlış tetikleniyordu; AppliNonSecure'dan HAL_RCC_OscConfig+ClockConfig ile CPU 600 / NPU 800 MHz aktif. {`MEM/stm32n6_ns_side_pll_fix.md`}
7. **SAI Philips I2S için FSOffset=BEFOREFIRSTBIT + SLOTR.SLOTEN HIGH 16 bits** — referans projeler INMP441 ile doğru çalışmıyor olabilir; spec referans projeden üstün. {`MEM/stm32n6_sai_inmp441_config.md`}, {`MEM/feedback_spec_over_reference.md`}
8. **CPU SW workaround**: `stedgeai generate --st-neural-art FLAG'siz` → lite_operators runtime, ATONN bug bypass, 6/6 PASS Python birebir, latency 51× artar (CNN1D). {`MEM/stm32n6_atonn_cpu_sw_workaround.md`}

**Karar (2026-05-30):** N6 NPU yolu **DURDURULDU**, atonn fix sürümü bekleniyor.
{`STOP`}: *"NPU compute path sağlıklı, latency rakamları deterministik
... AMA compute path Python ile byte-byte uyumsuz sonuç üretiyor ... kullanıcı
tarafında fix edilemez — atonn compile path'inde compiler bug."*

---

## Bölüm 1 — Donanım & Genel Bağlam

### 1.1 Donanım Künyesi {`INV §1`, `DMA_DIA §1.1`, `DURUM §1`}

| Alan | Değer |
|---|---|
| **Geliştirme kartı** | NUCLEO-N657X0-Q (MB1940) |
| **MCU** | STM32N657X0HXQ (Cortex-M55 @ 600 MHz + Neural-ART NPU 1 GOPS) |
| **AXISRAM bankaları** | AXISRAM1 (1 MB @ 0x24000000), AXISRAM2 (1 MB @ 0x24100000), AXISRAM3-6 (4 MB, NPU için) |
| **DTCM** | 256 KB @ 0x20000000 (core-coupled, RIF dışı) |
| **FLEXRAM** | 256 KB @ 0x30000000 |
| **xSPI2 NOR Flash** | external, 0x70000000+ XIP region |
| **NPU** | Neural-ART, integer-only, 8-channel vectorization |
| **Boot mode (test)** | Dev Boot: BOOT0=0 (JP1 PRINTED), BOOT1=1 (JP2 NOT-PRINTED) |
| **UART** | LPUART1 (PE5/PE6 AF3), **COM9 @ 209700 baud** (NOT: 115200 değil!) |

### 1.2 Toolchain {`INV §1`, `S29A`, `BAS_RAP §0`}

| Bileşen | Sürüm | Konum |
|---|---|---|
| **STM32CubeIDE** | 2.1.1 (GCC ARM 14.3.rel1, embedded prog 2.2.400) | `C:\ST\STM32CubeIDE_2.1.1\` |
| **STEdgeAI Core** | **4.0.0**-20500 (`359356bb0`) | `C:\ST\New_STEdgeAI\4.0\` |
| **atonn compiler** | **v1.1.3-262** | (STEdgeAI içinde) |
| **STM32CubeAI** | 12.0.0-RC4 | (STEdgeAI içinde) |
| **NetworkRuntime** | `NetworkRuntime1200_CM55_GCC.a` | (X-CUBE-AI middleware) |
| **CubeProgrammer** | (gerekli — gdbserver `-cp` flag'i için) | `C:\Program Files\STMicroelectronics\STM32Cube\STM32CubeProgrammer\bin\` |
| **Eski stack (KWS_N6_FINAL)** | X-CUBE-AI **10.2.0** + atonn **v1.1.1-14-ge619e8606** | `~\STM32Cube\Repository\Packs\STMicroelectronics\X-CUBE-AI\10.2.0\` |
| **HAL Driver** | STM32N6xx_HAL_Driver (CubeMX 6.x ile) | `Drivers/STM32N6xx_HAL_Driver/` |

### 1.3 H7 vs N6 Mimari Farklar {`S03B 13:07`}

| Özellik | STM32H723ZG | STM32N657X0HxQ |
|---|---|---|
| CPU | Cortex-M7, 550 MHz | Cortex-M55, 600 MHz + Helium SIMD |
| NPU | Yok | Neural-ART, 1 GOPS, integer-only |
| İç Flash | 1 MB var | **YOK** — external XSPI flash |
| SRAM | ~1 MB | **4.2 MB** |
| D-Cache | 32 KB | 64 KB |
| Security | TrustZone (M-class basit) | **TrustZone zorunlu** (FSBL+S+NS chain) |
| Boot | İç flash XIP | Dev Boot (RAM yükleme) / Run App (xSPI XIP) |
| Toolchain | X-CUBE-AI 7.x CPU SW | STEdgeAI 4.0.0 + atonn (NPU) ya da CPU SW |

### 1.4 Bringup'ın H7'den Farkı (özet)

- TrustZone: H7'de opsiyonel, N6'da zorunlu (3-binary chain).
- NPU: H7'de yok, N6'da Neural-ART (CACHEAXI, ATON runtime).
- HPDMA/GPDMA: N6'da NS context'ten AXISRAM'e silent drop bug var ({`DMA_DIA`}).
- SAI clock: H7 PCLK1, N6 PCLK2 (300 MHz) ya da HSI (64 MHz).
- Pin pin: H7 I2S2 PB13/PB15/PB12, N6 SAI1 PG1/PA3/PG2.
- LRUN mode: N6 ELF'leri STLINK ile RAM'e yüklenir (xSPI XIP değil).

---

## Bölüm 2 — Mimari Tuzaklar (STM32N6_NS_TUZAKLAR.md tam alıntı)

Bu bölüm `STM32N6_NS_TUZAKLAR.md` (17.6 KB, 16 tuzak) dosyasının başlık+belirti+sebep+çözüm yapısında tam içeriğidir.

### Çalışan nihai mimari {`NS_TUZ`}

> **FSBL → AppliSecure → AppliNonSecure** (CubeMX SecureNSecure context)
>
> **AppliSecure**:
> - `SystemInit` → `TZ_SAU_Setup` (NVIC ITNS dahil) → S+NS CPACR'da CP10/CP11 full access
> - `MX_HPDMA1_Init` (clock enable Secure'dan)
> - `SystemIsolation_Config` (RIF: SAI/UART pinleri NSEC|NPRIV)
> - `HAL_SuspendTick` → `NonSecure_Init` → NS'a sıçra
>
> **AppliNonSecure**:
> - PRIMASK/FAULTMASK/BASEPRI temizle + `__enable_irq()`
> - SCB->CPACR FPU access (yedeklilik)
> - `MX_HPDMA1_Init` (NS clock enable + NVIC enable)
> - `MX_LPUART1_UART_Init`, `MX_SAI1_Init`, `MX_CACHEAXI_Init`
> - NPU runtime init (AXISRAM2-6 + NPU CLK + reset + cache + `LL_ATON_RT_RuntimeInit`)
> - SAI DMA **plain mode + ping-pong** (linked-list **kullanma**)
> - Inference **active polling** (WFE **kullanma**)

### TUZAK 1 — `.noncacheable` linker'da boşa düşüyor

**Belirti:** `__attribute__((section(".noncacheable")))` ile tanımladığın
buffer aslında `.bss`'e düşüyor; DMA cache'lenmiş bellek üzerinden çalışmaya
çalışıyor.

**Sebep:** `STM32N657X0HXQ_LRUN.ld` script'i sadece `noncacheable_buffer`
INPUT section'ı topluyor, ama `stm32n6xx_hal_def.h`'daki `__NON_CACHEABLE`
macro'su `.noncacheable` adına kullanıyor.

**Çözüm:**
```ld
.noncacheable :
{
    . = ALIGN(8);
    __snoncacheable = .;
    KEEP(*(noncacheable_buffer))
    KEEP(*(.noncacheable))
    KEEP(*(.noncacheable*))
    . = ALIGN(8);
    __enoncacheable = .;
} > RAM
```

### TUZAK 2 — X-CUBE-AI sadece `network.c` üretiyor, middleware boşta

**Belirti:** Build'de `LL_ATON_RT_Init_Network`, `npu_cache_init`,
`LL_ATON_RT_RunEpochBlock` vb. **undefined reference** linker hataları.

**Sebep:** CubeMX'te X-CUBE-AI eklerken **"Application: Application Template"**
seçilmemişse `app_x-cube-ai.c/h` ve `mw_*.c` redirector dosyaları
üretilmiyor.

**Çözüm:** [n6_ai_project/AppliNonSecure/X-CUBE-AI/App/](n6_ai_project/AppliNonSecure/X-CUBE-AI/App/)
altındaki **17 adet** `mw_*.c` redirector dosyasını kopyala. Her biri tek
satırlık `#include "../../../Middlewares/ST/AI/Npu/.../*.c"` içeriyor.
İdeal: CubeMX'te X-CUBE-AI altında **Application Template** seçip regenerate et.

### TUZAK 3 — `.cproject` source path'lerinde X-CUBE-AI yok

**Belirti:** `mw_*.c` ve `network.c` dosyaları diskte var ama derlemeye girmiyor.

**Sebep:** CubeMX `.cproject`'in `<sourceEntries>` bloğuna sadece `Core`,
`Middlewares`, `Drivers` ekliyor. `X-CUBE-AI` klasörü compile edilmiyor.

**Çözüm:** `.cproject` iki `<sourceEntries>` bloğuna (Debug + Release):
```xml
<entry flags="VALUE_WORKSPACE_PATH|RESOLVED" kind="sourcePath" name="X-CUBE-AI"/>
```
Sonra **proje Close → Open**.

### TUZAK 4 — HAL'in `DMA_NodeConfTypeDef::SrcSecure/DestSecure` alanları yok

**Belirti:** Build'de `'DMA_NodeConfTypeDef' has no member named 'SrcSecure'`.

**Sebep:** Eski reference projede vardı, güncel STM32N6 HAL'inden kaldırılmış.
RIF üzerinden DMA channel security'si konfigüre ediliyor.

**Çözüm:** `stm32n6xx_hal_msp.c`'den `NodeConfig.SrcSecure` ve
`NodeConfig.DestSecure` satırlarını sil.

### TUZAK 5 — SAI MSP'de `DMA_SRC_DATAWIDTH_BYTE` (CubeMX bug)

**Belirti:** SAI 24-bit slot (32-bit kapsayıcı) okurken DMA hiç çalışmaz veya
hatalı veri.

**Sebep:** CubeMX `DataSize=SAI_DATASIZE_24` için DMA SrcDataWidth'i `BYTE`
üretiyor. SAI DR register'ı 32-bit; 4 ayrı byte fetch hem yanlış hem RXNE
flag'iyle uyumsuz.

**Çözüm:**
```c
NodeConfig.Init.SrcDataWidth = DMA_SRC_DATAWIDTH_WORD;  // BYTE değil!
NodeConfig.Init.DestDataWidth = DMA_DEST_DATAWIDTH_WORD;
```

### TUZAK 6 — HPDMA Linked-list circular USEF atıyor (büyük tuzak)

**Belirti:** `HAL_SAI_Receive_DMA` HAL_OK döner; SAI mikrofon verisi alır
(FIFO doluyor, `SAI_SR=0x00050009`'da OVRUDR=1); ama DMA hiç transfer yapmaz.
`cb=0`, `DMA_CCR.EN=0`, `DMA_CSR=0x00001001` (IDLEF + USEF=User Setting Error).

**Sebep:** N6 HPDMA'nın **linked-list circular** modu (`DMA_LINKEDLIST_CIRCULAR`)
bu HAL revizyonunda silently USEF atıyor. CubeMX, plain DMA'da circular
desteği olmadığı için linked-list üretiyor — ama linked-list start sırasında
channel "user setting error" diyerek başlamıyor.

**Çözüm:** Linked-list'i tamamen bırak, **plain DMA + RxCpltCallback'te
restart** (ping-pong) kullan.

```c
handle_HPDMA1_Channel0.Instance                   = HPDMA1_Channel0;
handle_HPDMA1_Channel0.Init.Request               = HPDMA1_REQUEST_SAI1_B;
handle_HPDMA1_Channel0.Init.BlkHWRequest          = DMA_BREQ_SINGLE_BURST;
handle_HPDMA1_Channel0.Init.Direction             = DMA_PERIPH_TO_MEMORY;
handle_HPDMA1_Channel0.Init.SrcInc                = DMA_SINC_FIXED;
handle_HPDMA1_Channel0.Init.DestInc               = DMA_DINC_INCREMENTED;
handle_HPDMA1_Channel0.Init.SrcDataWidth          = DMA_SRC_DATAWIDTH_WORD;
handle_HPDMA1_Channel0.Init.DestDataWidth         = DMA_DEST_DATAWIDTH_WORD;
handle_HPDMA1_Channel0.Init.Priority              = DMA_LOW_PRIORITY_LOW_WEIGHT;
handle_HPDMA1_Channel0.Init.SrcBurstLength        = 1;
handle_HPDMA1_Channel0.Init.DestBurstLength       = 1;
handle_HPDMA1_Channel0.Init.TransferAllocatedPort = DMA_SRC_ALLOCATED_PORT0|DMA_DEST_ALLOCATED_PORT0;
handle_HPDMA1_Channel0.Init.TransferEventMode     = DMA_TCEM_BLOCK_TRANSFER;
handle_HPDMA1_Channel0.Init.Mode                  = DMA_NORMAL;
HAL_DMA_Init(&handle_HPDMA1_Channel0);
__HAL_LINKDMA(hsai, hdmarx, handle_HPDMA1_Channel0);
```

main.c tarafında iki buffer (A/B) tut, callback'te aktif olmayanı yeniden başlat:
```c
void HAL_SAI_RxCpltCallback(SAI_HandleTypeDef *hsai) {
    int32_t *just_filled = (int32_t *)next_dma_buf;
    int32_t *other = (just_filled == pcm_buf_a) ? pcm_buf_b : pcm_buf_a;
    next_dma_buf = other;
    HAL_SAI_Receive_DMA(hsai, (uint8_t *)other, PCM_HALF_INT32);
    if (just_filled == pcm_buf_a) buf_a_ready = 1;
    else                          buf_b_ready = 1;
}
```

**Not:** Restart penceresi ~125 µs (SAI FIFO 8×32-bit = 32B / 256KB/s).

### TUZAK 7 — NS context'te PRIMASK set kalıyor → tüm IRQ'lar maskeli (en sinsi)

**Belirti:** DMA transfer aslında tamamlanıyor (CSR.TCF=1), NVIC ISER bit
set, ISPR bit set (pending), ITNS NS olarak ayarlı — **ama IRQ handler hiç
çağrılmıyor**. `cb=0` sürer durur.

**Sebep:** AppliSecure'dan AppliNonSecure'a sıçrarken (`HAL_SuspendTick`,
`NonSecure_Init` veya FPU init sırasında) **PRIMASK NS tarafında set kalıyor**.
CPU bütün maskelenebilir IRQ'ları görmezden geliyor.

**Çözüm:** `main()`'in en başında — HAL_Init'ten ÖNCE — mask'leri temizle:

```c
SCB->CPACR |= ((3UL << 20U) | (3UL << 22U));  // FPU
__DSB(); __ISB();
__set_PRIMASK(0);
__set_FAULTMASK(0);
__set_BASEPRI(0);
__enable_irq();
```

**Bunu unutmak = ölü kilit**: kod "çalışıyor" görünür (loop dönüyor, UART
basıyor) ama hiçbir IRQ-tabanlı işlev (DMA callback, SysTick, peripheral IRQ)
tetiklenmez.

**Teşhis ipucu:** `__get_PRIMASK()/_FAULTMASK()/_BASEPRI()` değerlerini UART'a
bas. Sıfır olmayanlar suçlu.

### TUZAK 8 — `LL_ATON_RT_WFE` polling'i sonsuz uykuya geçiyor

**Belirti:** İlk inference'a girer, asla geri dönmez. CPU `__WFE` üzerinde
uyur, NPU bitse bile uyanmaz.

**Sebep:** `LL_ATON_RT_MODE=LL_ATON_RT_ASYNC` modu NPU IRQ'ları üzerinden
CPU'yu uyandırır. NPU IRQ'ları (NPU0-3, CDNRA vb.) NS NVIC'te enable değilse
veya partition'da S olarak işaretliyse `__WFE` cevapsız kalır.

**Çözüm:** Inference'da `__WFE` çağrısını **at**, aktif polling kullan:
```c
do {
    ret = LL_ATON_RT_RunEpochBlock(&NN_Instance_Default);
    /* if (ret == LL_ATON_RT_WFE) __WFE();  // KULLANMA — sonsuz uyku */
} while (ret != LL_ATON_RT_DONE);
```

### TUZAK 9 — `LL_ATON_Get_User_Input_Buffer` NULL döner

**Belirti:** Reference n6_ai_project'in main.c'sindeki örnek kullanım
`void *in_ptr = LL_ATON_Get_User_Input_Buffer(...); if (!in_ptr) return;`
şeklinde. NULL döner ve sessizce inference atlanır.

**Sebep:** ST Edge AI compiler `--user-allocated-i-o` opsiyonuyla generate
edilmediğinde network input/output buffer'ları kullanıcıya verilmez.
`network.c` içinde `Get_User_Input_Buffer_Default` doğrudan `return NULL` yapar.

**Çözüm:** Network'ün dahili buffer adresini info table'dan al:
```c
const LL_Buffer_InfoTypeDef *in_info  = LL_ATON_Input_Buffers_Info(&NN_Instance_Default);
const LL_Buffer_InfoTypeDef *out_info = LL_ATON_Output_Buffers_Info(&NN_Instance_Default);
uint8_t *in_ptr  = LL_Buffer_addr_start(in_info);   // npuRAM5 içinde, örn. 0x342E0000
uint8_t *out_ptr = LL_Buffer_addr_start(out_info);
memcpy(in_ptr, mel_buf, LL_Buffer_len(in_info));
```

### TUZAK 10 — `HAL_RIF_MODULE_ENABLED` AppliSecure conf'unda aktif olmalı

**Belirti:** AppliSecure'da RIF setup kodu var ama derlemeye girmez veya RIF
konfigürasyonu işlemez.

**Çözüm:** `AppliSecure/Core/Inc/stm32n6xx_hal_conf.h` içinde
`HAL_RIF_MODULE_ENABLED` define'ını yorumdan çıkar.
FSBL'de gerek yok.

### TUZAK 11 — Üç projeyi de Run sırasına ekleme

**Belirti:** Sadece NS'i flash'larsan board AppliSecure'a düşer veya boş
Secure stub çalıştırır; NS hiç başlamaz, terminale çıktı gelmez.

**Çözüm:** Run/Debug Configuration'ında **FSBL + AppliSecure + AppliNonSecure**
üçünü de **External Loader / Multi-binary** sırasına ekle. CubeMX
SecureNSecure projesinin .launch dosyası bunu zaten içerir.

### TUZAK 12 — HPDMA1 channel default'ta Secure → NS context'te SAI'den 0 okur

**Belirti:** SAI peripheral kusursuz çalışıyor (BCLK/FS üretiyor, FIFO mic
verisiyle doluyor, CPU NS context'inden `SAI->DR` okuyunca gerçek sample
değeri geliyor). Ama HPDMA1 başlatıldığında buffer'a hep **0x00000000**
yazıyor.

**Sebep:** N6 HPDMA channel'larının kendi **SEC/PRIV/CID attribute**'ları var
(peripheral içinde `CSECCFGR`/`CPRIVCFGR`/`CCIDCFGR` register'ları). Boot'ta
default **Secure**. CubeMX bunu otomatik düzeltmiyor. NS context'te
HAL_SAI_Receive_DMA başarılı olur (HAL_OK), DMA çalışır gibi görünür — ama
channel'ın bus master attribute'u S olduğu için SAI peripheral'ından
(NS-accessible) okuduğu transaction'lar RIF filter tarafından kesilir ve **0**
döner.

**Çözüm (Secure context'ten):**
```c
DMA_HandleTypeDef ch0 = {0};
ch0.Instance = HPDMA1_Channel0;
HAL_DMA_ConfigChannelAttributes(&ch0,
    DMA_CHANNEL_NSEC | DMA_CHANNEL_NPRIV |
    DMA_CHANNEL_SRC_NSEC | DMA_CHANNEL_DEST_NSEC);
```

Kullanılan tüm HPDMA channel'lar için tek tek ayrı kayıt gerek. GPDMA için de
aynı pattern (`GPDMA1_Channel0` vb.).

### TUZAK 13 — SAI RX DMA `FIFOTHRESHOLD_EMPTY` ile sessizce 0 yazar

**Belirti:** SAI peripheral aktif (`CR1.SAIEN=1`, `CR1.DMAEN=1`), DMA
yapılandırılmış, transfer-complete callback'leri düzenli tetikleniyor,
`CDAR/CBR1` ilerliyor, hata bayrağı yok — ama buffer'da hep `00000000`.
`SAI->SR=00000000` (FREQ bayrağı bile yok, FIFO hiç dolmamış görünür).

**Sebep:** CubeMX SAI ayarında default olarak
`FIFOThreshold = SAI_FIFOTHRESHOLD_EMPTY` koyuyor. Bu RX modunda toksik:
"FIFO boş olduğunda DMA request gönder" demek → DMA SAI FIFO'ya henüz word
koyulmadan istek alıp `SAI->DR`'dan boş okur → buffer 0 dolar. TX modunda
EMPTY mantıklı, RX'te değil.

**Çözüm:** `MX_SAI1_Init` USER CODE 2 bloğunda override:

```c
__HAL_SAI_DISABLE(&hsai_BlockB1);
hsai_BlockB1.Instance->CR2 = (hsai_BlockB1.Instance->CR2 & ~SAI_xCR2_FTH_Msk)
                           | SAI_FIFOTHRESHOLD_HF;
hsai_BlockB1.Init.FIFOThreshold = SAI_FIFOTHRESHOLD_HF;
__HAL_SAI_ENABLE(&hsai_BlockB1);
```

`SR=0x00030008` (FREQ + FLVL alanları) görmeye başlarsan SAI FIFO doluyor.

### TUZAK 14 — SD pini floating mı yoksa register hatası mı? PIN PROBE tekniği

**Teşhis tekniği:** Bir kerelik startup'ta pin'i geçici GPIO input yap,
pull-up ile oku, pull-down ile oku, sonra alternate function'a geri yükle:

```c
GPIO_InitTypeDef gp = {0};
gp.Pin = GPIO_PIN_3;
gp.Mode = GPIO_MODE_INPUT;
gp.Pull = GPIO_PULLUP;   HAL_GPIO_Init(GPIOA, &gp); HAL_Delay(2);
uint8_t pu = HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_3);
gp.Pull = GPIO_PULLDOWN; HAL_GPIO_Init(GPIOA, &gp); HAL_Delay(2);
uint8_t pd = HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_3);
gp.Mode = GPIO_MODE_AF_PP; gp.Pull = GPIO_NOPULL;
gp.Speed = GPIO_SPEED_FREQ_LOW; gp.Alternate = GPIO_AF6_SAI1;
HAL_GPIO_Init(GPIOA, &gp);
uart_print("[PROBE] pu=%u pd=%u\r\n", pu, pd);
```

**Yorum:**

| pu | pd | Anlam |
|---|---|---|
| 1 | 0 | Floating — hattı süren yok = kablo kopuk veya mic SD high-Z (L/R floating, VDD yok, mic ölü) |
| 1 | 1 | Always-HIGH — SD hattı sürekli 1, mic ölü veya VDD'ye kısa devre |
| 0 | 0 | Always-LOW — SD hattı sürekli 0, GND'ye kısa veya INMP441 SCK görmüyor |

**Ek hatırlatma:** INMP441 modülünde **L/R (bazı board'larda "SEL") pini
floating olmamalı** — GND'ye bağlamazsan mic SD çıkışı high-Z'de kalır.

### TUZAK 15 — TZ kapatılamaz {`MEM/stm32n6_tz_mandatory.md`}

**Kural:** STM32N6'da TrustZone **mimari olarak kapatılamaz**. Reset sonrası
bootrom HER ZAMAN secure mode'da başlar, FSBL'yi çağırır. ST'nin "bare metal"
(BM) build'i bile FSBL + secure-mode BM application zincirini kullanır —
tek-binary TZ-disabled standalone app NUCLEO/DK'da boot etmez.

**Kanıt:** N6_EXPERIMENTAL_TEST/TestApp'in (108 KB minimal BM tek-binary)
NUCLEO'da boot etmemesi. CubeProgrammer ile her yükleme `0xCAFEDEAD` sentinel
+ PC=0x18003514 (bootrom error trap) ile sonuçlandı — `-t ssbl`, `-t fsbl`,
raw binary, signed binary fark etmedi.

ST community: *"TrustZone Cannot Be Disabled on STM32N6 — Due to its
architecture. After reset, the device always starts the BootROM execution in
secure mode, then jumps to a FSBL application which is still in secure mode."*

### TUZAK 16 — STM32N6 CPU D-cache vs NPU CACHEAXI {`MEM/stm32n6_cpu_dcache_npu_coherency.md`}

STM32N6'da NPU (Neural-ART) ayrı bus master olarak AXISRAM5'i doğrudan
okur/yazar. CPU yazıp NPU okuduğu (ya da tersi) paylaşımlı tüm bölgeler için
**iki ayrı cache** flush'lanmalı:

- **CPU D-cache** (Cortex-M55, `mcu_cache.c` içindeki `mcu_cache_clean_range`
  / `mcu_cache_invalidate_range` — SCB_CleanDCache_by_Addr /
  SCB_InvalidateDCache_by_Addr sarıcısı)
- **NPU CACHEAXI** (NPU-side AXI cache, `npu_cache.c` içindeki
  `npu_cache_clean_invalidate_range` / `npu_cache_invalidate`)

**Why:** Sadece `npu_cache_*` çağırmak yetmez — CPU memcpy verileri CPU
D-cache'te kalır, RAM'e inmez. NPU CACHEAXI invalidate olsa bile NPU RAM'den
bayat veri okur. `dsb` cache flush etmez, sadece store ordering sağlar.

**How to apply:**
- CPU yazıp NPU okuyacak (weights, input buffer): memcpy SONRASI
  `mcu_cache_clean_range` + `npu_cache_clean_invalidate_range`.
- NPU yazıp CPU okuyacak (output buffer): NPU bitti sonrası
  `npu_cache_invalidate` + `mcu_cache_invalidate_range`.
- Range'i 32-byte cache line katına yuvarla: `end = (end + 31) & ~31`.
- Semptom: build'ler arası farklı çıktı, "hex dump weight'leri doğru
  gösteriyor ama NPU yanlış" paradoksu (CPU hex dump cache'i okur, NPU
  RAM'i — ikisi farklı şeyler görür).

### Hızlı sağlık kontrolü (yeni N6 NS projesinde tekrar etme listesi) {`NS_TUZ`}

- [ ] `HAL_RIF_MODULE_ENABLED` AppliSecure conf'da açık mı?
- [ ] AppliSecure `SystemIsolation_Config` SAI/UART/GPIO pinlerini NSEC|NPRIV yapıyor mu?
- [ ] `partition_stm32n657xx.h`'da kullanılan IRQ'ların ITNS bit'i NS olarak işaretli mi?
- [ ] NS main başında PRIMASK/FAULTMASK/BASEPRI temizleniyor mu? `__enable_irq()` var mı?
- [ ] Linker script'te `.noncacheable` input section toplanıyor mu?
- [ ] `.cproject` source path'lerinde `X-CUBE-AI` var mı (Debug + Release)?
- [ ] `mw_*.c` redirector dosyaları `X-CUBE-AI/App/` altında mevcut mu?
- [ ] SAI DMA: `DMA_NORMAL` mode + ping-pong restart-in-callback?
- [ ] SAI MSP DMA SrcDataWidth = `WORD`?
- [ ] **AppliSecure'da kullanılan tüm HPDMA/GPDMA channel'lar için `HAL_DMA_ConfigChannelAttributes` ile NSEC|NPRIV|SRC_NSEC|DEST_NSEC ayarlandı mı?** (Yoksa DMA buffer'a 0 yazar)
- [ ] LL_ATON inference: `__WFE` **yok**, aktif polling?
- [ ] Network input: `LL_ATON_Input_Buffers_Info` + `LL_Buffer_addr_start` (Get_User_Buffer NULL döner)?

---

## Bölüm 3 — KWS_N6_FINAL Bring-up (TC-ResNet, AppliNonSecure)

KWS_N6_FINAL projesi, H7'de çalışan KWS_Ses_H7'nin N6 NPU portu. 2026-05-09'da
KWS_OLARTIKSES_N6 olarak başladı, ~2 hafta bring-up + EP2 izolasyon ile sonra
KWS_N6_FINAL'a evrildi. Asıl çıkmaz: TC-ResNet INT8 NPU üzerinde I1 PASS,
I2-I6 hep FAIL (EP2/Conv2D_5 anında bitiyor).

### 3.1 Pipeline {`DURUM §1`, `INV §3.1`}

```
INMP441 (I²S, 24-bit, 32 kHz)
  → SAI1_Block_B (master RX, FREE_PROTOCOL, Philips I²S)
  → CPU polling FIFO (3200 int32 / 50 ms chunk, HAL_SAI_Receive blocking)
  → mel_features.c
       decimate 32→16 kHz, FFT 512, 40 mel filter,
       dB, CMVN (mean/std), INT8 quantize
  → mel_buf[101][40] int8     (= 4040 byte, RAM 0x241238d0)
  → memcpy → NPU input buffer (AXISRAM5 offset 27248 = 0x342E6A70)
  → LL_ATON_RT_RunEpochBlock loop (19 epoch)
  → NPU output buffer        (AXISRAM5 offset 27520 = 0x342E6B80, 12 byte)
  → argmax → label
```

### 3.2 NPU Memory Map (network.c'den + runtime gözleminden) {`INV §3.2`}

| Bölge | Adres | Boyut | İçerik |
|---|---|---|---|
| AXISRAM5 / npuRAM5 base | `0x342E0000` | 448 KB phys, 36.89 KB kullanılan | NPU pool (weights + activations) |
| Weight blob | `0x342E0000..+37776` | 37,776 byte | `network_atonbuf.AXISRAM5.raw` içeriği |
| Conv2D_5 weights probe | `0x342E4200` | — | İlk Conv2D'nin kernel'lerinin başlangıcı |
| ARITH bias/scale | `0x342E65A0..0x342E6940` | — | Affine katmanlarının A_vector/C_vector |
| **Input buffer** (mel) | `0x342E6A70` | 4040 byte | `Input_0_out_0...` — STRENG2'nin oku-ofset'i (27248) |
| **Output buffer** (logits) | `0x342E6B80` | 12 byte | 12 sınıf softmax-quantized |
| Conv2D_5 output (probe) | `0x342E8D40` | offset 36160 | EP2 sonrası STRENG3'ün yazdığı |

Diğer pool tanımları (network.c yorumlarından): `npuRAM3 @ 0x34200000`,
`npuRAM4 @ 0x34270000`, `npuRAM6 @ 0x34350000`. KWS_N6_FINAL tüm aktif
tensorlar npuRAM5'te.

### 3.3 Memory Profile (network.c, satır 70) {`INV §3.3`}

```
AXISRAM5 / npuRAM5: cacheable=OFF, byte width=8, freq ratio=1.25,
                    burst penalty=0, pipelined=ON
```

**Önemli not:** "cacheable=OFF" burada **NPU pool descriptor**'ün özelliği —
yani Neural-ART derleyicisinin bu pool'u nasıl modellediği. CPU MPU policy
bundan bağımsız; M55 D-cache açık (`SCB.CCR.DC=1`, log doğrulamasıyla) ve
AXISRAM5 adres aralığı CPU tarafından cache'leniyor. Bu ayrım iki bug'ın
yorumu için kritik.

### 3.4 Epoch yapısı (19 epoch — KWS_N6_FINAL eski X-CUBE-AI 10.2.0) {`INV §3.4, §14.3`}

| Epoch | Mask | Açıklama |
|---|---|---|
| EP0 | 0x20 (STRENG5) | DMA: STRENG4 → STRSWITCH → STRENG5 |
| EP1 | 0x100 (STRENG8) | DMA transpose: → offset 27248 (in_ptr alanı) |
| **EP2** | **0x108 (STRENG3+8)** | **Conv2D_5 + CONVACC0..3 + ARITH0..3 + STRENG0,1,2,5,7** |
| EP3 | 0x41 (STRENG0+6) | — |
| EP4 | 0x20 (STRENG5) | — |
| EP5 | 0x200 (STRENG9) | — |
| EP6 | 0x18 (STRENG3+4) | — |
| EP7 | 0x88 (STRENG3+7) | — |
| EP8 | 0x101 (STRENG0+8) | — |
| EP9 | 0x102 (STRENG1+8) | — |
| EP10 | 0x14 (STRENG2+4) | — |
| EP11 | 0x101 (STRENG0+8) | — |
| EP12 | 0x02 (STRENG1) | — |
| EP13 | 0x110 (STRENG4+8) | — |
| EP14 | 0x04 (STRENG2) | — |
| EP15 | 0x04 (STRENG2) | — |
| EP16 | 0x08 (STRENG3) | — |
| EP17 | 0x08 (STRENG3) | — |
| EP18 | 0x08 (STRENG3) | DONE'la birlikte ret=2 dönüyor |

### 3.5 Semptom evrimi (Aşama A → B → C) {`INV §4`, `DURUM §4`}

**Aşama A — Input-invariant ÇÖP (bring-up sonrası ilk kararlı durum)**
- 5 farklı sentetik mel pattern (0, +100, -100, diagonal, +127) → **identical uniform softmax `[-107]×12`**.
- Sessiz ortamda canlı mikrofon → `no=127` stuck.
- I1 cycle ≈ 9.65M, I2+ cycle ≈ 325k.
- Yorum: NPU input'u görmüyor.

**Aşama B — Non-determinism (cache hipotezi turundan önce)**
- Aynı kod, ardışık iki build → farklı çıktılar.
- I3/I4 bir build'de non-uniform, diğer build'de uniform.
- 6/6 uniform `[-107]` → tek seferlik anomali çıktılar.
- Yorum: cache eviction zamanlamasına bağlı yarı-bayat data.

**Aşama C — Deterministik ama yanlış (cache fix sonrası, mevcut durum)**
- 6 vector cold-restart döngüsünde:
  - **I1: PASS** (`yes`, expected=yes, output `[126,-128,...,-128,-126,-128,-128]`)
  - I2-I6: **EP2 deterministik fail** (22,732..22,956 cycle vs. I1'in 9,350,848). 1/6 PASS.

### 3.6 Bug 1 — Weight blob hiç yüklenmiyordu {`INV §7 Bug 1`}

| Alan | İçerik |
|---|---|
| **Belirti** | NPU output input-invariant (uniform `[-107]`). Saturated/dejenere çıktılar. |
| **Kök neden** | `AppliNonSecure/STM32N657X0HXQ_LRUN.ld` MEMORY bloğunda AXISRAM5 (`0x342E0000`) **tanımlı değil**. ST'nin `network_atonbuf.AXISRAM5.raw` (37,776 byte) generated weight image'ı linker tarafından firmware'e gömülmüyor; runtime'da AXISRAM5 başlangıçta sıfır → NPU sıfır weight ile compute yapıyor. ST validation flow'da CubeProgrammer ayrıca yüklüyor, production firmware bu adımı atlıyordu. |
| **Fix** | `npu_weights_blob.h/c`: raw image C array'i + `npu_weights_load()` (memcpy + dsb). Çağrı boot zamanı tek sefer, `MX_X_CUBE_AI_Init()` içinde AXISRAM5 clock/RAMCFG wake + NPU reset sonrası, `npu_cache_init` öncesi. |
| **Doğrulama** | `[WEIGHTS] 0x342E0000..+32` hex dump network.c metadata'sıyla byte-byte eşleşti. Conv2D_5 weight bölgesi (`0x342E4200`) da dolu. |
| **Linker ld snippet** | `RAM (xrw) : ORIGIN = 0x24100400, LENGTH = 511K` — AXISRAM5 için MEMORY tanımı YOK |

### 3.7 Bug 2 — CPU D-cache → AXISRAM5 koherensi (CPU writes flush eksikti) {`INV §7 Bug 2`}

| Alan | İçerik |
|---|---|
| **Belirti** | Aşama B non-determinism. "Hex dump doğru, NPU yanlış" paradoksu. |
| **Kök neden** | AXISRAM5 CPU MPU policy'sinde cacheable (`SCB.CCR.DC=1`). CPU `memcpy` ile AXISRAM5'e yazılan veriler CPU D-cache'inde tutuluyor; `dsb` cache'i RAM'e flush etmez. NPU ayrı bus master olarak RAM'i doğrudan okuduğunda — `mcu_cache_clean_range` çağrılmadığı için — bayat veri görüyor. CPU'nun kendi hex dump'ı kendi cache'inden okuduğu için doğru görünüyor; bu ikilik analizi başından beri yanılttı. |
| **Fix** | `mcu_cache.c`'deki mevcut sarıcılar kullanıldı (SCB_CleanDCache_by_Addr / SCB_InvalidateDCache_by_Addr): • `npu_weights_blob.c::npu_weights_load()` — memcpy sonrası `mcu_cache_clean_range(0x342E0000, +((37776+31)&~31))` + dsb • `main.c::run_inference()` — CPU yazımı sonrası `mcu_cache_clean_range(in_ptr,...)` + `mcu_cache_clean_range(out_ptr,...)`; NPU compute sonrası `mcu_cache_invalidate_range(out_ptr,...)` • NPU CACHEAXI tarafı için mevcut `npu_cache_clean_invalidate_range` / `npu_cache_invalidate` çağrıları korundu |
| **Doğrulama** | Aşama C'ye geçiş: I1 deterministik PASS. Build'ler arası çıktı tekrarlanabilir. |

### 3.8 Tur 8 — Genişletilmiş diagnostic (2026-05-25 build 19:26:05) {`INV §6 Tur 8`}

Kapsamlı state dump turu. Eklenen instrumentation:
- `dump_npu_state(tag)`: CLKCTRL, AGATES0/1, BGATES, INTCTRL, CACHEAXI.CR1/SR, SCB.CCR, RAMCFG_SRAM5 — 11 ayrı noktada
- `dump_hex16(label, addr, invalidate)`: 13 ayrı bölge, mcu_cache_invalidate_range ile RAM gerçeği
- WDIAG (LL_Streng_Wait immediate-exit capture, ll_aton.c modifikasyonu): mask, BGATES, 10 STRENG + 4 CONVACC + 4 ARITH CTRL register'larının snapshot'ı
- Wait stats: her epoch için `wait{mask, iters, exit_running}`
- mel checksum (FNV-1a) — input determinism kanıtı

**Tur 8 EP2 ölçümleri (6 inference):**

| Inference | EP2 cycle | mel_checksum | argmax | beklenen | sonuç |
|---|---|---|---|---|---|
| I1 | **9,350,848** | 662de9c0 | 0 (yes) | 0 | **PASS** |
| I2 | 22,956 | 9f938bc9 | 0 (yes) | 3 (down) | FAIL |
| I3 | 22,767 | c6c2902a | 3 (down) | 4 (left) | FAIL |
| I4 | 22,800 | 9fabbd3d | 7 (off) | 8 (stop) | FAIL |
| I5 | 22,732 | c370e163 | 0 (yes) | 9 (go) | FAIL |
| I6 | 22,890 | 7bb40c4d | 3 (down) | 10 (_unknown_) | FAIL |

**Bulgular (Tur 8 verisi):**
- Tüm 19 epoch'un `wait{mask,iters}` pattern'i I1-I6'da identik, EP2 cycle dışında
- Clock/enable/INT state'leri kararlı: `CLKCTRL=00000009, AGATES0/1=0000000f, BGATES=00000000, INTCTRL=00000001` her epoch sınırında
- WDIAG hiç tetiklenmedi — `enableFlags==0` first-iter exit hiç olmadı. STRENG'ler enable, RUNNING bit normal pattern (set → clear)
- EP2 fail "RUNNING set olmadı" değil — **NPU pipeline başladı, hızlıca tamamlandı** (no useful work)

### 3.9 KWS_N6_FINAL UART Log Örneği (Aşama C build May 25 2026 19:26:05) {`INV §14.2`}

```
==== COLD RESTART ====
[NPU PRE-COLD] CLKCTRL=00000009 AGATES0=0000000f AGATES1=0000000f BGATES=00000000 INTCTRL=00000001
[NPU POST-NPU-RST] CLKCTRL=00000000 AGATES0=00000000 AGATES1=00000000 BGATES=00000000 INTCTRL=00000000
[NPU POST-ATON-INIT] CLKCTRL=00000009 AGATES0=0000000f AGATES1=0000000f BGATES=00000000 INTCTRL=00000001
[HEX] W base 0x342E0000 @342e0000 = fa d2 f5 06 ca 05 20 15  f8 1d 4d 0f 0e ee 1b e8
[HEX] W conv5 0x342E4200 @342e4200 = 2e 5c 51 07 22 a6 ed 07  d6 0b 1d 14 0f 37 e6 e3
==== COLD RESTART DONE ====

---- [I1] ENTER run_inference ----
[I1] BUF in_ptr=0x342e6a70 in_len=4040  out_ptr=0x342e6b80 out_len=12  mel_buf=0x241238d0
[I1] mel_checksum=662de9c0
[HEX] IN  post-clean  @342e6a70 = 7f 03 08 e8 5b 9e 7f fb  3b 19 7f ad 14 10 6c e7
[HEX] OUT post-paint  @342e6b80 = de de de de de de de de  de de de de 2b 34 28 32
[EP0] cy=18181  ret=0  wait{mask=00000020 iters=100 exit_running=00000000}
[EP1] cy=13354  ret=0  wait{mask=00000100 iters=81 exit_running=00000000}
[EP2] cy=9350848  ret=0  wait{mask=00000108 iters=36 exit_running=00000000}
[EP3] cy=30137  ret=0  wait{mask=00000041 iters=48 exit_running=00000000}
...
[EP_TOTAL] n=19 cy=50561555
[HEX] OUT post-NPU    @342e6b80 = 7e 80 80 80 80 80 80 80  80 82 80 80 2b 34 28 32
[L1] yes=126 no=-128 ... go=-126 ... cy=50561555 all_DE=0
T0 cy=50561555 in=[127,3,8] exp=0 ... argmax=0 PASS

---- [I2] ENTER run_inference ----
[I2] mel_checksum=9f938bc9
[EP2] cy=22956  ret=0  wait{mask=00000108 iters=36 exit_running=00000000}
[L2] yes=127 no=-128 ... argmax=0 FAIL
```

### 3.10 DMA Diagnose — NS HPDMA/GPDMA Silent Write Drop {`DMA_DIA`}

Bu altyapı bringup'ın **en büyük çıkmazı** oldu. 5+ saatlik tanı + 40+ hipotez
sonunda silicon errata hipotezi en güçlü kalan açıklama olarak çıktı; polling
fallback gerekli oldu.

**Semptom kanıtları:** {`DMA_DIA §3.1`}
```
[SAI-DMA] st=0 hdmarx.Mode=00000000 ErrCode=0
[SAI-DMA] CCR=00005f01 CSR=00000000 CSAR=42005840 CDAR=24121f00 CBR1=12480 CLBAR=00000000 CLLR=00000000
[ALIVE] t=1689 cb=10 buf_a=0 buf_b=0 CCR=00005f01 CSR=00000000 CDAR=24123984 CBR1=5692
[MIC] L:rms=3812190 pk=-5390609..0 R:rms=3812190 pk=-5390609..0 n=16000 cb=10
[BUF] a[0]=deadbeef a[100]=deadbeef a[1000]=deadbeef | b[0]=cafebabe b[100]=cafebabe b[1000]=cafebabe
```

**Çelişen kanıtlar:**
| Kanıt | Anlam |
|---|---|
| `CCR.EN=1` | DMA channel enabled |
| `CDAR ilerliyor` (0x24121f00 → 0x24123984) | Counter increment |
| `CBR1 azalıyor` (12480 → 5692) | Remaining byte azalıyor |
| `cb_count=10` | HAL_SAI_RxCpltCallback tetikleniyor |
| `CSR.IDLEF=0`, hata bayrakları=0 | DMA controller "sağlıklı" |
| **`pcm_buf_a[0,100,1000]=deadbeef`** | CPU bütün offset'lerde sentinel görüyor (DMA YAZMADI) |

**Test edilen 40+ hipotez kategorisi:** {`DMA_DIA §5`}
- DMA controller seçimi (HPDMA1 vs GPDMA1, NORMAL vs LINKED_LIST_CIRCULAR)
- Channel security (SECCFGR/PRIVCFGR/CCIDCFGR ile NS, CTR1.SSEC/DSEC)
- RIF Slave (RISAF region, PrivWhitelist 255 vs RIF_CID_NONE, ReadWhitelist=255)
- Cache layer (SCB DCache disable/enable, SCB ICache, CACHEAXI disable, MPU non-cacheable region)
- Memory placement (default .bss, .noncacheable section, AXISRAM1 absolute, DTCM, FLEXRAM)
- DMA init parameters (TransferAllocatedPort 4 kombinasyon, NodeConfig zero-init, Priority HIGH)
- SAI peripheral (FIFOThreshold EMPTY→HF, SlotActive 0xFFFF→0x0003, MCKDIV sweep 6/8/12/16/24/48)
- Hardware validation (PIN PROBE, SAI polling CPU okuma)
- Boot mode (Dev Boot vs Run App)
- FSBL init port to AppliSecure (PWR_ExtSupply, Clock, ICACHE, GPIO)
- Secure context DMA test (mem-to-mem, BKPT + Memory View)

**Faz 1B kanıt (peripheral destination da fail):** {`DMA_DIA §13.5.2`}
```
[LPUART-DMA] >>>>> BEGIN MARKER >>>>>
[LPUART-DMA] <<<<< END MARKER <<<<<
[LPUART-DMA] init=0 start=0 poll=0 err=0 CCR=00c00000 CSR=00000001 CDAR=46000c28 CBR1=0
```
CDAR LPUART1 TDR adresine ilerlemiş, CBR1=0, IDLEF set — ama UART terminal'de
**inline string YOK**. Silent drop bus master seviyesinde, destination type
(RAM/peripheral) fark etmiyor.

**Faz 2 retry kanıt (Secure context'te de fail):** {`PORT §11.5`}
```
(gdb) x/8xw 0x3400e8a8     # src_sec — referans pattern
0x3400e8a8 <src_sec.1>:    0xa1a1a1a1  0xb2b2b2b2  0xc3c3c3c3  0xd4d4d4d4
(gdb) x/8xw 0x3400e934     # dst_sec — DMA hedefi
0x3400e934 <dst_sec.0>:    0xdeadbeef  0xdeadbeef  0xdeadbeef  0xdeadbeef
```
GPDMA1_Channel0: `CCR = 0x5F00`, `CSR = 0x00000001 (IDLEF)`, `CBR1 = 0`.
Controller "32 byte aktarıldı, idle" raporluyor; dst'de hiç değişim yok.
SEC context'te de fail → NS-spesifik değil, silicon level.

**Kümülatif kanıt {`DMA_DIA §13.5.5`, `PORT §11.7`}:**
| Test | Hipotez | Sonuç |
|---|---|---|
| Faz 1A | RAMCFG WriteProtect | ✗ Register yok |
| Faz 1B | NS-DMA peripheral yazıyor, memory yazamıyor | ✗ Hem peripheral hem memory fail |
| Faz 2 retry | Secure DMA çalışıyor → NS-spesifik | ✗ Secure'da da fail |
| Faz 3 | FSBL bypass → init eksik → DMA broken | ✗ FSBL port edildi, davranış değişmedi |

**Çözüm — polling fallback:** {`DMA_DIA §10.2`}
```c
static int32_t pcm_chunk[PCM_HALF_INT32];
while (1) {
  if (HAL_SAI_Receive(&hsai_BlockB1, (uint8_t *)pcm_chunk,
                       PCM_HALF_INT32, HAL_MAX_DELAY) == HAL_OK) {
    mic_diag_feed(pcm_chunk, PCM_HALF_INT32);
    if (mel_features_push(pcm_chunk, PCM_HALF_INT32)) {
      mel_features_get(mel_buf);
      run_inference();
    }
  }
}
```
600 MHz Cortex-M55 için 32 kHz × 2 ch × 4 byte = 256 KB/s polling yükü
işlemci kapasitesinin **%0.1'inin altında**.

**Web araştırması — ST community paralel raporlar:** {`DMA_DIA §7.5`}
- "STM32N657X0 SAI Rx DMA: Callbacks not firing" (td-p/849109)
- "STM32N6 Nucleo audio input using SAI with GPDMA" (td-p/832770) —
  *"HAL_SAI_RxCpltCallback ve HAL_SAI_RxHalfCpltCallback functions were
  being called, the acquisition buffer remained unchanged (full of zeros)"*
  birebir aynı semptom, çözüm public değil
- "DMA2D Transfer Complete but destination AXI SRAM is zero" (td-p/892565)
- "GPDMA & HPDMA on STM32N6" (td-p/822485) — *"Resource isolation slave unit
  for address space protection must be configured to allow HPDMA master to
  access SRAM regions."*

---

## Bölüm 4 — NPU Investigation Report (TC-ResNet) {`INV`}

KWS_N6_FINAL'in NPU yolu kapatılma kararının gerekçesi. 14 bölüm 37 KB
kapsamlı arşiv rapor; özet aşağıda.

### 4.1 Yönetici özet {`INV §0`}

12 sınıflı bir KWS modelini (TC-ResNet INT8, `.tflite`) STM32N6
(NUCLEO-N657X0-Q) NPU'sunda — X-CUBE-AI 10.2.0 / ST Edge AI Core ile derlenen
Neural-ART grafiği üzerinden — çalıştırmak hedeflendi. Pipeline (mikrofon →
mel → NPU → argmax) ayağa kalktı; NPU mekanik olarak çalışıyor: 19 epoch
deterministik tamamlanıyor, cycle counter'lar tutarlı, hardware enable/clock
state'leri spec'e uygun. **Ama çıktı yanlış sınıflandırma üretiyor.**

Aynı `.tflite` model STM32H7'de aynı mel pipeline ile yüksek doğrulukla
çalışıyor, masaüstü `tflite` runner ile %100 referans doğruluğu var. Yapılan
adım adım eleme sonunda kontrolümüzdeki her şey doğrulandı: **kalan kusur
ST'nin derlenmiş NPU grafiğinde (Conv2D_5 / EP2 yürütme yolunda) izole
edildi**. Kesinlik iddiası değil; tüm bilinen failure mode'ları sistematik
elendi ve son fail tek bir epoch'a indirgendi. Karar: NPU yolu kapatıldı,
**CPU runtime (STM32Cube.AI MCU runtime)** ile devam edilecek.

### 4.2 Eski vs yeni runtime karşılaştırması {`MEM/stm32n6_runtime_epoch_diff.md`}

Aynı `kws_tcresnet_direct_int8.tflite` STEdgeAI'nin iki farklı sürümünde
farklı parse ediliyor:
- **X-CUBE-AI 10.2.0 + atonn v1.1.1-14**: **19 epoch** (KWS_N6_FINAL'de bu kullanılıyor, EP2 = Conv2D_5 deterministik fail)
- **STEdgeAI 4.0.0 + atonn v1.1.3-262**: **14 epoch** (1 SW Softmax + 13 HW). 19→14 büyük yapısal değişim.

Memory layout da değişiyor:
- Eski: AXISRAM5 @ 0x342E0000, weights + activations + I/O hep aynı pool'da (~37 KB)
- Yeni: weights octoFlash xSPI2 @ 0x70180000 (26.6 KB), activations npuRAM6 @ 0x34350000 (8.3 KB)
  - Sonra RAM-only mpool için: AXISRAM6 @ 0x34356A70 (27.5 KB total)

### 4.3 Üç ortamdaki davranış {`MEM/n6_npu_root_cause_confirmed.md`}

| Ortam | T0 yes | T1 down | T2 left | T3 stop | T4 go | T5 unk | TOPLAM |
|---|---|---|---|---|---|---|---|
| **Python TFlite (referans)** | PASS (127) | PASS (127) | PASS (127) | PASS (127) | PASS (127) | PASS (127) | **6/6** |
| Eski runtime (X-CUBE-AI 10.2.0 / atonn v1.1.1-14) | PASS (126) | FAIL | FAIL | FAIL | FAIL | FAIL | 1/6 |
| Yeni runtime (STEdgeAI 4.0.0 / atonn v1.1.3-262) | FAIL (off) | PASS (down) | FAIL (no) | FAIL (right) | PASS (go) | FAIL (stop) | 2/6 |

Python TFlite **her test için doğru sınıf 127 (max), diğer hepsi -128 (min)**
— kararlı, deterministik, full confidence.

### 4.4 İki bug ayrımı (revize edilmiş) {`MEM/n6_npu_root_cause_confirmed.md`, `STAI_FIX`, `ST_BUG`}

İlk versiyondaki "tek STEdgeAI numerical bug" iddiası iki ayrı bug'ı
karıştırıyordu:

**Bug-A: STAI scratch adresi (BİZİM API kullanım hatası, FIX edildi)** —
`stai_network_get_inputs()` SCRATCH pool start adresini dönüyor, gerçek input
adresi network.c'de hardcoded farklı offset'te. FIX edildi: hardcoded
`NPU_REAL_IN_ADDR` define + volatile pointer.

**Bug-B: ATONN class index permutation (ST tarafında GERÇEK bug)** — Bug-A
fix sonrası NPU output input-reactive olur AMA argmax pozisyonları rastgele
permute. TC-ResNet 1/6 (T0 PASS, diğer 5 permute), anomaly_cnn 13/20 (kalan 7
permute), weather modellerinde gözlenmedi. 4 tweak ile bit-exact aynı
(compute deterministik, atonn compile semantiğinde class index map bozuk).

### 4.5 TC-ResNet scratch fix kanıtı (2026-05-29) {`MEM/n6_npu_root_cause_confirmed.md`}

`network.c` parse: scratch=`0x34356A70` (STAI bunu döndü, yanlış), gerçek
input=`0x34356B80`, gerçek output=`0x34356B70`. `run_inference_bench`
hardcoded volatile pointer ile patch sonrası:

| Metrik | ÖNCE (2/6 PASS) | SONRA (1/6 PASS) |
|---|---|---|
| Output pattern | Sabit `[127@idx7, -128 rest]` | Input'a duyarlı, değişken |
| T0 yes | argmax=7 (off, sabit) | **argmax=0 (yes) PASS** ✓ |
| T4 go | argmax=9 (şans PASS) | argmax=4 (left, kararlı 127) |
| Cycle | 853K | 885K (NPU gerçek compute artmış) |

**"2/6 PASS" ESKİ sonuç ŞANSTI** — sabit pattern T1/T4'e tesadüfen denk
geliyordu, NPU input görmeden hep aynı output veriyordu.

### 4.6 ATONN class permutation reproducer {`MEM/stm32n6_atonn_class_permutation_bug.md`, `ST_BUG`}

**Etkilenen modeller (gözlem matrisi):**

| Model | Class count | Python TFlite | NPU (STAI fix sonrası) | Pattern |
|-------|------------:|--------------:|------------------------|---------|
| TC-ResNet INT8 (KWS, 12-class) | 12 | 6/6 | **1/6** | T0 yes PASS, diğer 5 random permute |
| anomaly_cnn_int8 (2-class) | 2 | 20/20 | **13/20** | Soft confidence region'da slot flip |
| anomaly_mlp_int8 (2-class) | 2 | 20/20 | (post-fix re-test pending) | Pre-fix sabit inverted, post-fix bekleniyor |
| weather_cnn_int8 (4-class) | 4 | match | (post-fix re-test pending) | Permute gözlenmedi |
| weather_mlp_int8 (4-class) | 4 | match | (post-fix re-test pending) | Permute gözlenmedi |
| wisdm_cnn1d_int8 (6-class) | 6 | 6/6 | **0/6** | Pattern model-spesifik aynı; magnitude doğru |
| wisdm_mlp_int8 (6-class) | 6 | 6/6 | **0/6** | Pattern CNN1D ile birebir |

**Reproduce — KWS_Ses TC-ResNet:**
```
Vector  | Python argmax    | NPU DIRECT    | NPU TRANSPOSE
T0 yes  | 0 (yes) PASS     | 0 (yes) PASS  | 0 (yes) PASS
T1 down | 3 (down)         | 9 (go)        | 4 (left)
T2 left | 4 (left)         | 6 (on)        | 1 (no)
T3 stop | 8 (stop)         | 5 (right)     | 9 (go)
T4 go   | 9 (go)           | 4 (left)      | 11 (silence)
T5 unk  | 10 (_unknown_)   | 3 (down)      | 7 (off)
```

T0 her layout için doğru — model'in 0. kanalı doğru map'lenmiş. Diğer 11
kanal scramble. Raw output magnitude'ları Python ile çok yakın (örn. T1 NPU
`out[9]=122` vs Python `out[3]=127`). Compute sağlıklı, sadece kanal map'i
yanlış.

**Test edilen tweak'ler — hepsi BIT-EXACT aynı:**

| Tweak | Sonuç |
|---|---|
| Input layout DIRECT (h,c) → (h*40+m) | 1/6 PASS |
| Input layout TRANSPOSE (m*101+t) | 1/6 PASS, farklı permute |
| `__DSB() + __ISB()` barrier + memory clobber | Bit-exact aynı |
| Cache flush range scratch+input+output birleşik aligned | Aynı |
| NPU clock 800 MHz → 400 MHz (IC11 div 3→6) | Aynı, cycle benzer |
| Output buffer 0xAA pre-paint kontrol | NPU 12 byte yazıyor doğru adrese |

Compute deterministik (n=20 std<400 cycles) ve hardware/timing/cache'ten
bağımsız → bug ATONN compile semantiğinde.

### 4.7 ST'ye bug raporu içeriği (özet) {`ST_BUG`}

**Title:** STM32N6 NPU — TC-ResNet INT8 Class Index Permutation Bug

**Ortam:**
- MCU: STM32N657X0-Q (NUCLEO board)
- STAI Core: 4.0.0-20500 (`359356bb0`)
- atonn compiler: 1.1.3-262
- Runtime library: `NetworkRuntime1200_CM55_GCC.a`
- Toolchain: GNU Tools for STM32 14.3.rel1
- Clock: CPU 600 MHz (PLL2/IC1), NPU 800 MHz (PLL1/IC11), HCLK 200 MHz
- RAM layout: `n6-allmems-O3` mpool → AXISRAM6 (0x34350000+27248)

**Model:**
- `kws_tcresnet_direct_int8.tflite` (TC-ResNet INT8, 12-class KWS)
- Input: `[1, 101, 40, 1]` int8 (mel-spectrogram patch)
- Output: `[1, 12]` int8
- Input quant: scale=0.021429017 zp=-44
- Output quant: scale=0.00390625 zp=-128

**Generate komutu:**
```bash
stedgeai generate \
  -m kws_tcresnet_direct_int8.tflite \
  --target stm32n6 \
  --name network \
  --st-neural-art n6-allmems-O3@user_neuralart.json
```

**Reproducer dosyalar:**
- Tam reproducer: `N6_EXPERIMENTAL_TEST/KWS_N6_TZ_TEST/`
- Python reference: `N6_EXPERIMENTAL_TEST/h5_verify_vectors.py` (TF Lite 6/6 PASS)
- Test vectors: `KWS_N6_TZ_TEST/AppliNonSecure/Core/Inc/kws_npu_test_vectors.h`
- UART logs (4 tweak): `uart_dsb.log`, `uart_npu400.log`, `uart_trp.log`, `uart_scratch_v2.log` — bit-exact aynı 1/6

**ST'den talep:**
1. atonn v1.1.3-262'nin TC-ResNet INT8 modeli için generate ettiği `network.c`'yi inceleyin
2. Son FC layer + SW Softmax compute zinciri yanlış kanal indeksi map'i kullanıyor mu kontrol edin
3. Eğer atonn'da bilinen bir bug ise, fix sürümü için issue tracking ID paylaşın

### 4.8 Eski X-CUBE-AI 10.2.0 ölçülen performans verisi {`INV §10`}

> **Ayrım:** "Model accuracy" desktop'ta kanıtlı bir özelliktir; "NPU on-device
> execution" bu projede başarısız oldu. Aşağıdaki sayılar **NPU yürütme süreleri**.

**Set A — Cache fix sonrası, ılımlı diag (build May 25 2026 19:01:44, CPU 600 MHz)**
| Inference | Total cycle | Latency | Not |
|---|---|---|---|
| I1 | 18,472,129 | 30.79 ms | EP2=9.35M = NPU gerçek Conv2D_5 |
| I2 | 9,079,927 | 15.13 ms | EP2 fail (22.8k); EP3-EP18 normal |
| I3 | 9,078,642 | 15.13 ms | aynı |

**Set B — Genişletilmiş diag (build May 25 2026 19:26:05) — UART overhead yüksek**
| Inference | Total cycle | EP2 cycle |
|---|---|---|
| I1 | 50,561,555 | 9,350,848 |
| I2 | 41,169,578 | 22,956 |
| I3 | 41,168,738 | 22,767 |
| I4 | 41,169,002 | 22,800 |
| I5 | 41,168,888 | 22,732 |
| I6 | 41,168,885 | 22,890 |

**Per-epoch saf cycle (I1, EP overhead minimal — Set B):**
```
EP0=18181  EP1=13354  EP2=9350848  EP3=30137  EP4=8210
EP5=21205  EP6=10783  EP7=29904  EP8=30429  EP9=10228
EP10=22753 EP11=30668 EP12=3889 EP13=35969 EP14=7808
EP15=9880  EP16=9438  EP17=9186  EP18=137
```
Saf NPU toplamı (I1, ~9.65M): **9,650,968 cycle ≈ 16.1 ms** (UART log yokken).

### 4.9 NPU memory kullanımı (KWS_N6_FINAL)
- Weights: 26,595 byte (npuRAM5 offset 0..27248)
- Input buffer: offset 27248, 4040 byte
- Output buffer: offset 27520, 12 byte
- Activations: ~10,281 byte (npuRAM5 offset 27520..37776)
- Toplam aktif: ~36.89 KB

### 4.10 Elenen hipotezler (Bug-2 / Aşama C) {`INV §8`}

| Hipotez | Nasıl elendi |
|---|---|
| Mel preprocessing yanlış | H7 ile bit-bit aynı dosya, H7 doğru çalışıyor |
| Quantization parametreleri yanlış | Aynı sebep — H7 referansı |
| Tensor layout (NHWC vs NCHW, time-major) | H7'de aynı memcpy doğru çalışıyor |
| DC offset / signal pathology | H7'de aynı sinyal yolu doğru |
| NPU enable / clock bit hatası | Tur 8 WDIAG: hiç tetiklenmedi. CLKCTRL=0x09, AGATES=0x0f, BGATES=0x00 her epoch sınırında — tam spec değerleri |
| Epoch Controller (EC) ile mod karışıklığı | `network_ecblobs.h` projede yok → EC kullanılmıyor; pure polling yolu aktif |
| RunEpochBlock WFE/async vs polling karışıklığı | Her epoch ret kodları sırasıyla `0,0,...,0,2 (DONE)`. State machine deterministik |
| Input DMA adresi hatası | `in_ptr=0x342E6A70 = base + 27248` = network.c'nin `STRENG2 offset_start=27248` ile match |
| EP1 input bölgesini eziyor olabilir | EP1 STRENG8 output offset 27248'e yazıyor; bu transposed mel — memory reuse, kasıtlı. EP2 STRENG2 buradan okuyor |
| Input layout (Conv2D_5'in beklediği vs. yazılan) | Tur 8: mel_buf ve in_ptr `IN post-clean` hex'leri identik — memcpy doğru |
| Non-determinism (Aşama B) | Bug 2 fix sonrası iki build identik çıktı → cache eviction kaynaklıydı, kapandı |
| Çift CACHEAXI HAL handle çakışması | `CACHEAXI.CR1=0x00000001` tüm noktalarda kararlı, SR durumu epoch'larla tutarlı |

---

## Bölüm 5 — KWS Ses N6 (Speech Commands V2) {`SES_RAP`, `MEM/kws_ses_n6_4builds_done.md`, `MEM/stm32n6_ns_side_pll_fix.md`}

### 5.1 Final özet — 4 build deployed (2026-05-29)

| # | Proje | Model | Runtime | mean_us | std_us | min_us | max_us | accuracy | deployed |
|---|---|---|---|---:|---:|---:|---:|---|---|
| 1 | KWS_N6_SES_DNN/ | kws_dnn_direct_int8 | NPU | **732.83** | 0.12 | 732.68 | 733.04 | N/A* | YES |
| 2 | KWS_N6_TZ_TEST/ | kws_tcresnet_direct_int8 | NPU | **1422.52** | 0.10 | 1422.38 | 1422.73 | 1/6** | YES |
| 3 | KWS_N6_SES_DSCNN/ | kws_dscnn_direct_int8 | NPU | **3077.87** | 0.11 | 3077.64 | 3078.04 | N/A* | YES |
| 4 | KWS_N6_SES_CPU/ | kws_tcresnet_direct_int8 | CPU SW | **20609.38** | 0.46 | 20608.56 | 20610.13 | **6/6 PASS** | YES |

\* TC-ResNet test vectors ile (model-specific vectors pending)
\** Eski memory'de "2/6" idi; STAI scratch fix sonrası gerçek 1/6 (T0 yes PASS, diğer ATONN permute)

Std/mean oranı = %0.0014–0.0033 → **extreme deterministik** (H7'nin
%0.04'ünden bile daha iyi).

### 5.2 H7 vs N6 — dergi-grade speedup tablosu

| Model | H7 CPU SW (550 MHz) | N6 NPU (600/800 MHz) | N6 vs H7 |
|---|---:|---:|---:|
| DNN | 885 µs | 733 µs | **N6 NPU 1.21× hızlı** |
| TC-ResNet | 2730 µs | 1423 µs | **N6 NPU 1.92× hızlı** |
| DS-CNN | 61193 µs | 3078 µs | **N6 NPU 19.88× hızlı** ← dergi vurgusu |
| TC-ResNet CPU SW | 2730 µs | 20609 µs | N6 CPU SW 7.55× yavaş |

**DS-CNN NPU sonucu en çarpıcı**: H7 CPU 61.2 ms → N6 NPU 3.08 ms → **20×
speedup**. NPU avantajı büyük model + çok activations durumunda belirgin.

CPU SW karşılaştırması: M55 generated lite_operators kütüphanesi M7'den
~7.5× daha yavaş — bu **derleyici/ABI fark**, model değil. Aynı .tflite, aynı
6/6 accuracy.

### 5.3 NS-side PLL aktivasyon yolu (yeni keşif) {`MEM/stm32n6_ns_side_pll_fix.md`}

**Sorun:** AppliSecure'in `FSBL_PORT_SystemClock_Config()` (idempotent
guard'lı) çağrılıyor görünüyor ama AppliNonSecure'da
`HAL_RCC_GetCpuClockFreq() = 64 MHz` dönüyor. Stopwatch test ile gerçek CPU
= 64 MHz HSI doğrulandı (1M NOP / 78 ms = 64.4 MHz).

**Why:** AppliSecure FSBL_PORT_SystemClock_Config'in idempotent guard'ı
muhtemelen yanlış tetikleniyor (SystemCoreClock değişkeni FSBL'den miras
600M okur, guard >= 500M check'ini geçer, return eder; ya da NS context'e
geçişte CPU clock RCC tarafından HSI'ye geri düşüyor).

**Çözüm (yeni — kanıtlanmış 2026-05-29):** AppliNonSecure boot entry'sinde
NS-tarafından PLL zorla aktif et. NS-context'te RCC erişim İZİNLİ — patch
çalışıyor.

```c
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};
  SystemCoreClockUpdate();
  if (HAL_RCC_GetCpuClockFreq() < 500000000U) {  /* idempotent guard */
    (void)HAL_PWREx_ConfigSupply(PWR_EXTERNAL_SOURCE_SUPPLY);

    /* HSI on, PLL off — intermediate */
    RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
    RCC_OscInitStruct.HSIState = RCC_HSI_ON;
    RCC_OscInitStruct.HSIDiv = RCC_HSI_DIV1;
    RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    RCC_OscInitStruct.PLL1.PLLState = RCC_PLL_NONE;
    RCC_OscInitStruct.PLL2.PLLState = RCC_PLL_NONE;
    RCC_OscInitStruct.PLL3.PLLState = RCC_PLL_NONE;
    RCC_OscInitStruct.PLL4.PLLState = RCC_PLL_NONE;
    (void)HAL_RCC_OscConfig(&RCC_OscInitStruct);

    /* CPU/SYS HSI'ye switch (PLL stop ederken kritik) */
    HAL_RCC_GetClockConfig(&RCC_ClkInitStruct);
    RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_CPUCLK | RCC_CLOCKTYPE_SYSCLK;
    RCC_ClkInitStruct.CPUCLKSource = RCC_CPUCLKSOURCE_HSI;
    RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_HSI;
    (void)HAL_RCC_ClockConfig(&RCC_ClkInitStruct);

    /* PLL1=2400 MHz, PLL2=1200 MHz (HSI 64M × N/M) */
    RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_NONE;
    RCC_OscInitStruct.PLL1.PLLState = RCC_PLL_ON;
    RCC_OscInitStruct.PLL1.PLLSource = RCC_PLLSOURCE_HSI;
    RCC_OscInitStruct.PLL1.PLLM = 2; RCC_OscInitStruct.PLL1.PLLN = 75;
    RCC_OscInitStruct.PLL1.PLLP1 = 1; RCC_OscInitStruct.PLL1.PLLP2 = 1;
    RCC_OscInitStruct.PLL2.PLLState = RCC_PLL_ON;
    RCC_OscInitStruct.PLL2.PLLSource = RCC_PLLSOURCE_HSI;
    RCC_OscInitStruct.PLL2.PLLM = 4; RCC_OscInitStruct.PLL2.PLLN = 75;
    RCC_OscInitStruct.PLL2.PLLP1 = 2; RCC_OscInitStruct.PLL2.PLLP2 = 1;
    (void)HAL_RCC_OscConfig(&RCC_OscInitStruct);

    /* CPU=PLL2/IC1/1=600 MHz, SYS=PLL1/IC2/6=400 MHz, NPU=PLL1/IC11/3=800 MHz */
    RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_CPUCLK|RCC_CLOCKTYPE_HCLK
                                |RCC_CLOCKTYPE_SYSCLK|RCC_CLOCKTYPE_PCLK1
                                |RCC_CLOCKTYPE_PCLK2|RCC_CLOCKTYPE_PCLK5
                                |RCC_CLOCKTYPE_PCLK4;
    RCC_ClkInitStruct.CPUCLKSource = RCC_CPUCLKSOURCE_IC1;
    RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_IC2_IC6_IC11;
    RCC_ClkInitStruct.AHBCLKDivider = RCC_HCLK_DIV2;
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
```

**Sonuç (kanıtlandı):**
- `HAL_RCC_GetCpuClockFreq()` = 600,000,000 ✓
- `HAL_RCC_GetSysClockFreq()` = 400,000,000
- `HAL_RCC_GetNPUClockFreq()` = 800,000,000
- `HAL_RCC_GetHCLKFreq()` = 200,000,000
- Stopwatch: 5M cy / 8 ms = 625 MHz CPU (ölçüm hatası ile 600 MHz uyumlu)

**Log:**
```
[CLK] SystemCoreClock=600000000 HAL_CPU=600000000 HAL_SYS=400000000 HAL_NPU=800000000 HCLK=200000000
[STOPWATCH] N_NOP=1000000 dcy=5002823 dms=8 cy_per_ms=625352  (≈600 MHz CPU doğrulama)
```

### 5.4 DS-CNN NPU 800 MHz hang — IC11 div=6 (NPU=400 MHz) fix {`SES_RAP §2`}

DSCNN için **NPU 800 MHz'de stai_network_run hang** ediyor (1.74M cycle
inference SUMMARY satırı hiç gelmiyor). Hipotez: 800 MHz'de CACHEAXI/AXIRAM4
timing margin ihlali + 319 KB activation buffer access pattern + Conv2D
depthwise yoğun bus trafiği.

**Fix:** DSCNN main.c'sinde `IC11Selection.ClockDivider = 6` (PLL1 2400 MHz
/ 6 = 400 MHz NPU). DNN ve TC-ResNet 800 MHz'de sorunsuz çalışıyor — sadece
DSCNN için bu downgrade.

Trade-off: NPU yarı hızda → inference 2× yavaş olmalıydı ama gerçekte
sadece %6 slower (cycle count benzer; CPU polling + bus sync clock-ratio
bağımlı). 3.08 ms hala H7'den 20× hızlı.

### 5.5 CPU runtime mantığı {`MEM/kws_ses_n6_4builds_done.md §CPU runtime`}

`stedgeai generate --target stm32n6 --name network -m <model.tflite>` **(--st-neural-art FLAG'SIZ)**
→ 5 dosya: network.c, network.h, network_data.c, network_data.h,
network_details.h. Bu klasik CPU SW runtime (lite_operators ops).
stai_runtime_init YOK (NPU spesifik). Buffer init kullanıcı sorumluluğunda:

1. `stai_network_init(s_net)`
2. `stai_network_set_inputs(s_net, &in_ptr_arr, IN_NUM)`
3. `stai_network_set_outputs(s_net, &out_ptr_arr, OUT_NUM)`
4. `stai_network_set_activations(s_net, &act_ptr_arr, ACTIVATIONS_NUM)` ← **BU OLMAZSA** stai_network_run pre-check fail, compute yapılmaz, ~250 cycle döner.
5. `stai_network_run(s_net, STAI_MODE_SYNC)` → gerçek inference

Network.h'da makro: `STAI_NETWORK_ACTIVATIONS_SIZE_BYTES`, `_IN_SIZE_BYTES`,
`_OUT_SIZE_BYTES`, `_ACTIVATIONS_NUM`.

### 5.6 4 build lokasyonu + nasıl çalıştırılır {`SES_RAP §4`}

| Dizin | Network artifact | NPU clock | Bench log |
|---|---|---|---|
| KWS_N6_SES_DNN/ | noextmem mpool, AXISRAM5 weights 256K | 800 MHz | uart_pll_dnn.log |
| KWS_N6_TZ_TEST/ | allmems-O3, AXISRAM6 weights 36K | 800 MHz | uart_pll.log |
| KWS_N6_SES_DSCNN/ | noextmem mpool, AXISRAM5 32K + AXISRAM4 319K | **400 MHz** (downgrade) | uart_pll_dscnn_v2.log |
| KWS_N6_SES_CPU/ | CPU SW (no --st-neural-art) | n/a | uart_pll_cpu.log (bench) + uart_irl_session.log (IRL) |

### 5.7 CPU IRL test mode (kullanıcı için aktif) {`SES_RAP §IRL`}

KWS_N6_SES_CPU **şu anda IRL mode'da flash'lı, board çalışıyor**. Kullanım:

1. PuTTY aç → COM9 @ 209700 baud → Local echo: force on, Implicit CR on every LF
2. Mikrofona konuş ("yes", "no", "down", "stop"...) — UART'a düşer:
   ```
   [IRL #1] yes  conf=78%  cy=12365630  out=[127,-128,-128,-128,-128,-128,-128,-128,-128,-128,-128,-128]
   [IRL #2] (silence) best=_silence_ conf=15% cy=12365445
   [IRL #3] down conf=82% cy=12366080 out=[-128,-128,-128,127,...]
   ```
3. 'a' / 'A' karakter → soft reset

Output format:
- `conf` = (best_val + 128) × 100 / 256 (%)
- `cy` = DWT cycle counter (PLL ile ~12.4M cy = 20.6 ms inference + UART)
- silence filter: `best_val < -40` → `(silence)`

### 5.8 Pipeline kanıtı + self-healing kaydı {`SES_RAP §Pipeline kanıtı`}

| Event | Recovery |
|---|---|
| gdbserver error 138 | `-k -e` flag |
| objects.list eksik (robocopy XF) | KWS_N6_TZ_TEST baseline'dan kopya |
| CPU runtime compute=0 (250 cy) | stai_network_set_activations/inputs/outputs zorunlu |
| stai_network_get_info undefined | s_info static tensor + HAVE_NETWORK_INFO bypass |
| ST-LINK DEV_USB_COMM_ERR | USB unplug/replug (kullanıcı manuel) |
| PLL DSCNN NPU 800 MHz hang | IC11 div=6 → NPU 400 MHz |
| AppliSecure FSBL PLL idempotent guard yanlış tetiklendi | NS-side PLL aktivasyon (HAL_PWREx+RCC), AppliSecure'a dokunmadan |

---

## Bölüm 6 — KWS Basınç N6 (BME280 IoT/Weather) {`BAS_RAP`, `MEM/kws_basinc_n6_4builds_done.md`}

### 6.1 Final benchmark — 4 model NPU (n=20, NS-side PLL aktif: CPU 600/NPU 800 MHz)

| Model | Arch | Weights | MACC | H7 CPU µs | N6 NPU µs | Ratio | Accuracy (post-STAI-FIX) |
|-------|------|--------:|-----:|----------:|----------:|-------|--------------------------|
| anomaly_cnn_int8 | CNN | 7.3 KB | 15K | 134 | **712** | N6 5.3× yavaş | **13/20** (kalan 7 ATONN permute) |
| anomaly_mlp_int8 | MLP | 3.0 KB | 11K | 20 | **376** | N6 19× yavaş | pre-fix `[127,-128]×N` sabit; post-fix re-bench pending |
| weather_cnn_int8 | CNN | 28 KB | 60K | 481 | **1860** | N6 3.9× yavaş | sentetik vec0 → Cloudy (co-incident, post-fix re-bench pending) |
| weather_mlp_int8 | MLP | 12 KB | 11K | 54 | **724** | N6 13× yavaş | sentetik vec0 → Cloudy (aynı co-incidence) |

**Why:** H7 (KWS_Basinc_H7) ile karşılaştırma. 4 model BME280 (T,H,P) feature
space üzerinden çalışır. NPU avantajı yok — modeller çok küçük, NPU runtime
overhead inference compute'tan büyük. Demo karşılaştırması için "N6 NPU tiny
ML modeller için CPU SW'den yavaş" gerçeğini gösteren veri seti.

### 6.2 Bug-1: STAI scratch adresi (BIZIM API hatası, FIX edildi) {`BAS_RAP §2`, `STAI_FIX`}

20 sample × dramatic farklı input → NPU output **sabit `[-128,127]`** her
seferinde. memcpy yaptığımız `s_inputs[0]=0x34270000` aslında **scratch
pool başlangıcı**; gerçek input `0x34270210` (anomaly) veya `0x34270400`
(weather).

```text
[PRE-T5] pat=[0x12,0x34,0x56] memcpy(s_inputs[0])
         → in_ptr@0x34270000 sonra = [0xff,0xff,0xff]   ← scratch, NPU overwrite etti
         → REAL_IN@0x34270210     = [0x92,0x0e,0x0c]    ← stale uninitialized, NPU buradan okuyor
         → NPU out = [-128,127]                          ← her input için aynı
```

**Sonuç (anomaly_cnn, 20 sample DEEP_TEST):**

| Metrik | Fix ÖNCE | Fix SONRA |
|--------|----------|-----------|
| direct byte match | 0/20 | 13/20 |
| argmax doğru | **0/20** | **13/20** |
| NPU arg distribution | 0=0  1=20 (saturated) | 0=13  1=7 (input-driven) |
| Output çeşitliliği | sabit `[-128,127]` | -128..+127 (input'a göre değişiyor) |

### 6.3 Bug-2: ATONN class permutation (4 sınıflı weather model'lerinde gözlenmedi) {`BAS_RAP §3`}

Bug **model-spesifik** — 2 ve 12 sınıflı modeller etkili, 4 sınıflı modeller
şu ana kadar etkilenmedi (weather_cnn/mlp için vec0 Cloudy co-incidence
olabilir, post-fix re-bench gerekli).

### 6.4 BME280 IRL test durumu {`BAS_RAP §4`, `MEM/stm32n6_i2c_dual_bus_diagnostic.md`}

**Donanım pinleri:**
```
PC1 → BME280 SDA  (I2C1_SDA, AF4)
PH9 → BME280 SCL  (I2C1_SCL, AF4)
CSB → 3.3V   (KRİTİK — I2C modu için)
SDO → GND    (adres 0x76)
VCC → 3.3V, GND → GND
```

**TrustZone fix (AppliSecure'da):**
CubeMX default'ta I2C1 RIF SECURE, PH9/PC1 GPIO attribute SEC. Fix:
- `RIF_RISC_PERIPH_INDEX_I2C1` → `RIF_ATTRIBUTE_NSEC | RIF_ATTRIBUTE_NPRIV`
- `GPIOH PIN_9` → `GPIO_PIN_NSEC | GPIO_PIN_NPRIV`
- `GPIOC PIN_1` → `GPIO_PIN_NSEC | GPIO_PIN_NPRIV`
- `__HAL_RCC_GPIOH_CLK_ENABLE()` AppliSecure'da eklendi

**Mevcut durum — sonuç: BME280 donanim hicbir I2C bus'ta tespit edilmedi:**
```
[I2C-SCAN] I2C1(PH9/PC1) scanning 0x08..0x77...
[I2C-SCAN] I2C1(PH9/PC1) total=0
[I2C-SCAN] I2C2(PB10/PB11) scanning 0x08..0x77...
[I2C-SCAN] I2C2(PB10/PB11) total=0
[I2C-SCAN] BME280 not on either bus — synthetic vectors
[IRL-DONE] 60 iterations in 120 seconds
```

**Software tarafı OK:** I2C1 (PH9/PC1) ve I2C2 (PB10/PB11) iki ayrı bus NS
context'ten erişilebilir; her ikisi de scan koşturuyor, hang etmiyor.
HAL_I2C_MspInit (NS msp.c) her iki bus için GPIO AF + clock setup yapıyor.

**Bus'larda hiçbir slave cevap vermiyor = donanım sorunu**. Olası nedenler:
1. BME280 not powered (VCC/GND wire eksik)
2. CSB pini boş (I2C modu için 3.3V'a bağlı olmalı)
3. SDO floating (0x76 için GND, 0x77 için 3.3V)
4. Jumper/dupont temas yok
5. Yanlış pin
6. External pull-up yok
7. BME280 dead

### 6.5 Teknik anahtar noktalar {`MEM/kws_basinc_n6_4builds_done.md`}

- **TZ chain template:** KWS_N6_TZ_TEST'ten robocopy ile klonlandı, FSBL+S+NS yapısı korundu.
- **NS-side PLL fix:** main.c başında HAL_RCC_OscConfig+ClockConfig ile CPU 600 MHz, NPU 800 MHz aktif.
- **I2C1 = PH9/PC1 AF4:** STM32N6570-DK BSP + Zephyr nucleo_n657x0_q board doğrulamalı. ST Morpho header'dan jumper.
- **stm32n6xx_hal_i2c.c/_ex.c:** KWS_N6_TZ_TEST subset Drivers'ta YOK, parent Drivers'tan kopyalandı. HAL_I2C_MODULE_ENABLED açıldı.
- **TZ RIF fix (AppliSecure):** `RIF_RISC_PERIPH_INDEX_I2C1` → `NSEC|NPRIV`, `GPIOH PIN_9` → `GPIO_PIN_NSEC|NPRIV`, `GPIOC PIN_1` → `NSEC|NPRIV`, `__HAL_RCC_GPIOH_CLK_ENABLE()` AppliSecure'da.
- **Pattern rule fix:** `Drivers/STM32N6xx_HAL_Driver/stm32n6xx_hal%.o: stm32n6xx_hal%.c` — boş stem `stm32n6xx_hal.o` için match olmuyordu, `stm32n6xx_%.o: stm32n6xx_%.c` ile düzeltildi.
- **UART logger v2:** Add-Content + ReadLine() pattern packet loss yapıyordu (v1 13-14/20 yakalıyordu). StreamWriter + ReadExisting() byte-bazlı pattern ile tüm 20 sample tutarlı yakalanıyor.
- **Model swap:** `set_active_model.ps1` ACTIVE_MODEL #define + 6 dosyayı AppliNonSecure altına kopyalar.
- **CubeMX regenerate hatırlatması:** CubeMX Generate Code Middlewares dizinini de X-CUBE-AI 10.2.0'a düşürebilir; STAI 4.0.0 yedeğinden geri yüklenmesi gerekir.

### 6.6 STAI doğru API kullanım pattern (run_inference) {`STAI_FIX §run_inference`}

```c
/* === MODEL-SPESİFİK GERÇEK input/output adresleri ===
   stai_network_get_inputs() SCRATCH pool start adresini dönüyor (DEĞİL gerçek input).
   Network.c'den hardcoded gerçek adresler. */
#if IS_ANOMALY
  #define NPU_REAL_IN_ADDR   0x34270210UL
  #define NPU_REAL_OUT_ADDR  0x34270200UL
#else
  #define NPU_REAL_IN_ADDR   0x34270400UL
  #define NPU_REAL_OUT_ADDR  0x342703F0UL
#endif

static stai_return_code run_inference(const int8_t in3[3], int8_t out[8])
{
  volatile uint8_t *in_ptr  = (volatile uint8_t *)NPU_REAL_IN_ADDR;
  volatile uint8_t *out_ptr = (volatile uint8_t *)NPU_REAL_OUT_ADDR;
  uint32_t out_len = (uint32_t)s_info.outputs[0].size_bytes;
  uint32_t copy    = (uint32_t)s_info.inputs[0].size_bytes;
  if (copy > 3U) copy = 3U;

  /* Direct volatile write — input adresine */
  for (uint32_t i = 0; i < copy; i++) in_ptr[i] = (uint8_t)in3[i];

  /* Cache flush 32-byte aligned: input + output bölgesi tek range */
  uint32_t addr_min = ((uint32_t)out_ptr < (uint32_t)in_ptr) ? (uint32_t)out_ptr : (uint32_t)in_ptr;
  uint32_t addr_max = ((uint32_t)in_ptr + copy) > ((uint32_t)out_ptr + out_len)
                    ? ((uint32_t)in_ptr + copy) : ((uint32_t)out_ptr + out_len);
  uint32_t st = addr_min & ~31U;
  uint32_t en = (addr_max + 31U) & ~31U;
  mcu_cache_clean_range(st, en);
  npu_cache_clean_invalidate_range(st, en);

  uint32_t t0 = DWT->CYCCNT;
  stai_return_code rc = stai_network_run(s_net, STAI_MODE_SYNC);
  last_infer_cy = DWT->CYCCNT - t0;

  npu_cache_invalidate();
  uint32_t ost = (uint32_t)out_ptr & ~31U;
  uint32_t oen = ((uint32_t)out_ptr + out_len + 31U) & ~31U;
  mcu_cache_invalidate_range(ost, oen);

  uint32_t n = (out_len < 8U) ? out_len : 8U;
  for (uint32_t i = 0; i < n; i++) out[i] = (int8_t)out_ptr[i];
  for (uint32_t i = n; i < 8U; i++) out[i] = 0;
  return rc;
}
```

### 6.7 CSV satırları (BenchmarkOzet/benchmark_MASTER.csv) {`CSV_MASTER`}

```
KWS_Basinc_N6,Basinc/Anomali,anomaly_cnn_int8,IoTTelemetry,CNN,STM32N657X0,20,712,0,712,712,0,0,YES,SYNTH,NPU init overhead dominant - tiny model (7.3KB weights 15K MACC). H7 CPU 134us = N6 5.3x yavas. NS PLL aktif CPU 600/NPU 800 MHz. mean_cy=427406 std=88. ACC YENIDEN: STAI scratch addr FIX sonrasi 13/20 dogru argmax (pre-fix 0/20). Kalan 7/20 ATONN class permutation bug. IKI BUG: (1) STAI scratch FIX edildi; (2) atonn v1.1.3-262 ST gercek bug. IRL=SYNTH: 2dk loop calisti (60 iter 120s) ama BME280 hardware iki ayri bus tarama (I2C1 PH9/PC1 + I2C2 PB10/PB11) found=0; donanim physical wiring/power kullanici tarafinda dogrulanmali. Bkz: STM32N6_STAI_INPUT_BUFFER_FIX.md + STM32N6_ATONN_CLASS_PERMUTATION_BUG.md
KWS_Basinc_N6,Basinc/Anomali,anomaly_mlp_int8,IoTTelemetry,MLP,STM32N657X0,20,376,0,375,376,0,0,YES,SYNTH,...
KWS_Basinc_N6,Hava/Siniflandirma,weather_cnn_int8,WeatherType,CNN,STM32N657X0,20,1860,0,1860,1860,0,0,YES,SYNTH,...
KWS_Basinc_N6,Hava/Siniflandirma,weather_mlp_int8,WeatherType,MLP,STM32N657X0,20,724,0,724,724,0,0,YES,SYNTH,...
```

---

## Bölüm 7 — KWS Deploy N6 (İvme/IMU MPU6050) {`DEP_RAP`, `MEM/kws_deploy_n6_2builds_done.md`, `MEM/stm32n6_atonn_cpu_sw_workaround.md`}

### 7.1 TL;DR

- ✅ 2 model NPU build/flash başarılı (FSBL + AppliSecure + AppliNonSecure 3 ELF).
- ✅ Bench rakamları sağlam (n=20, std<500 cycles, CPU 600 MHz / NPU 800 MHz).
- ⚠ NPU build accuracy: 0/6 NPU vs Python TFlite ref (ATONN class permutation bug).
- ✅ **CPU SW build (KWS_DEPLOY_N6_CPU) ile her iki model 6/6 PASS** — ATONN compile bug bypass.
- ⚠ IRL test: PENDING — MPU6050 henüz bağlı değil; dual-bus I2C scan aktif.

### 7.2 Bench sonuçları (n=20, CPU 600 MHz / NPU 800 MHz)

| Model | Weights | Activations | NPU mean (µs) | std (cy) | H7 CPU (µs) | Hız oranı |
|---|---:|---:|---:|---:|---:|---|
| wisdm_cnn1d_int8 | 58 KB | ~1 KB | **2308** | 451 | 15874 | **N6 6.88× hızlı** ✅ |
| wisdm_mlp_int8   | 193 KB | ~1 KB | **1305** | 76 | 693 | **N6 1.88× yavaş** ⚠ |
| wisdm_lstm_int8  | — | — | — | — | — | SKIP (H7'de fail, atonn dene zaman dışı) |

**Yorum:**
- **CNN1D**: Büyük model (58 KB weight, 1.5M cycles), NPU acceleration belirgin. ~7× hızlanma anlamlı.
- **MLP**: 600-input fully-connected ağ (193 KB weight ama ~11K MACC), H7'de zaten 0.69 ms = ultra hızlı. NPU init+cache+flush overhead inference compute'tan büyük → N6 yavaş çıktı. KWS_BASINC anomaly_mlp ve weather_mlp ile birebir aynı pattern.

### 7.3 Accuracy gözlemi — ATONN class permutation bug {`DEP_RAP §2`}

```
[T0] NPU=[-125,-65,-65,-122,-82,-54] arg=5 (Yazma)    Py=1 (Kosma)    FAIL
[T1] NPU=[-124,-72,-62,-122,-80,-52] arg=5 (Yazma)    Py=1 (Kosma)    FAIL
[T2] NPU=[-122,-26,-102,-121,-53,-87] arg=1 (Kosma)   Py=2 (Merdiven) FAIL
[T3] NPU=[-124,-102,-40,-123,-98,-25] arg=5 (Yazma)   Py=3 (Oturma)   FAIL
[T4] NPU=[-123,-100,-33,-123,-100,-33] arg=2 (Merdiven) Py=3 (Oturma) FAIL
[T5] NPU=[-123,-97,-37,-122,-97,-37] arg=2 (Merdiven) Py=3 (Oturma)   FAIL
[ACC-SUMMARY] pass=0/6
```

- NPU output input-reactive (6 vector farklı input → 6 vector farklı output). STAI scratch fix doğru çalışıyor.
- Magnitude'lar Python ile uyumlu (~saturated `-125..-128` ve `-25..-65` ranges).
- **Argmax slot pozisyonu yanlış** — model class index'leri NPU runtime'da permute edilmiş.
- Pattern hem CNN1D hem MLP'de birebir aynı çıktı (model-bağımsız ATONN bug).

### 7.4 STAI scratch input fix — KWS_DEPLOY için adresler {`DEP_RAP §3`}

`network.c` grep her iki model için identik:
```
.scratch.mem.start_offset        = 0x34270000UL + 0    = 0x34270000UL
.general.input.mem.start_offset  = 0x34270000UL + 528  = 0x34270210UL
.general.output.mem.start_offset = 0x34270000UL + 512  = 0x34270200UL
```

Kod `main.c`'de hardcoded:
```c
#define NPU_REAL_IN_ADDR    0x34270210UL
#define NPU_REAL_OUT_ADDR   0x34270200UL
```

### 7.5 Dual-bus I2C scan — sensör eksik {`DEP_RAP §5`}

```
[I2C-SCAN] I2C1(PH9/PC1) scanning 0x08..0x77...
[I2C-SCAN] I2C1(PH9/PC1) total=0
[I2C-SCAN] I2C2(PB10/PB11) scanning 0x08..0x77...
[I2C-SCAN] I2C2(PB10/PB11) total=0
[I2C-SCAN] MPU6050 not on either bus -- IRL fallback aktif (sahte sample)
```

Her iki bus boş — donanım tarafı bağlı değil. Sensör bağlandığında script
otomatik bus seçecek (0x68/0x69 her iki adres taranıyor, ilk match'in olduğu
bus seçilir). Kod değiştirmek GEREKMEZ.

### 7.6 Önerilen bağlantı şeması (MPU6050 / GY-521 modülü) {`DEP_RAP §7`}

```
MPU6050 pin → NUCLEO-N657X0-Q pin
─────────────────────────────────────────────
VCC          → 3.3V       (NUCLEO header 3V3)
GND          → GND        (NUCLEO header GND)
SCL          → PB10       (I2C2_SCL, AF4) — önerilen
                   ALT  : PH9 (I2C1_SCL, AF4)
SDA          → PB11       (I2C2_SDA, AF4) — önerilen
                   ALT  : PC1 (I2C1_SDA, AF4)
AD0          → GND        (adres 0x68; 3.3V yaparsa 0x69)
INT/XDA/XCL/FSYNC → boş bırak
```

### 7.7 CPU SW Workaround — ATONN Bug Bypass (2026-05-30) {`DEP_RAP §13`, `MEM/stm32n6_atonn_cpu_sw_workaround.md`}

**Tetik:** NPU build accuracy 0/6 PASS sonucu derin teşhis turu sonucu atonn
v1.1.3-262 compile-aşaması bug'ı kesinleşti.

**Çözüm — CPU SW Runtime:** `stedgeai generate` komutundan `--st-neural-art`
flag'i **kaldırıldı** → STEdgeAI 4.0.0 X-CUBE-AI **CPU lite_operators
runtime** üretiyor (NPU kullanılmıyor, weights `.rodata` C array içinde gömülü,
compute Cortex-M55 üzerinde).

```
stedgeai generate -m wisdm_cnn1d_int8.tflite --target stm32n6 --name network \
                  --workspace gen_ws_cpu/wisdm_cnn1d --output gen_out_cpu/wisdm_cnn1d
# YOK: --st-neural-art (NPU mpool config)
# Çıktı: network.c, network.h, network_data.{c,h}, network_details.h
```

**Yeni proje: KWS_DEPLOY_N6_CPU/** değişiklikleri:

| Değişiklik | Detay |
|---|---|
| `npu_weights_blob_axisram5.{c,h}` | **SİLİNDİ** — CPU SW'de weights `.rodata`'da |
| `stai_network.{c,h}` | **SİLİNDİ** — CPU build network.c kendi STAI implementations içeriyor |
| `X-CUBE-AI/App/network.{c,h}` | **DEĞİŞTİRİLDİ** — gen_out_cpu çıktısı (STAI lite_operators) |
| `X-CUBE-AI/App/network_data.{c,h}` | **YENİ** — weights C array |
| `X-CUBE-AI/App/app_x-cube-ai.c` | Stub'landı — NPU peripheral init kodları çıkarıldı |
| `main.c` npu_runtime_init() | **stai_runtime_init() SKIP** (NPU-only call). Sadece `stai_network_init` + `stai_network_set_activations/inputs/outputs` (user-allocated buffer'lar) |
| `main.c` run_inference() | NPU_REAL_IN_ADDR/OUT_ADDR yerine `s_inputs[0]/s_outputs[0]` (CPU compute, scratch bug yok) |
| `main.c` npu_cache_*/mcu_cache_* | Çıkarıldı (CPU compute, cache flush gerek yok) |
| `subdir.mk` | `npu_weights_blob_axisram5.{o,d}` ve `stai_network.{o,d}` çıkarıldı; `network_data.{o,d}` eklendi |
| Compile flags | **`-DHAVE_NETWORK_INFO` EKLENDİ** — yoksa `stai_network_get_info` linker'da undefined |
| `main.c` include sırası | **KRİTİK BUG FİX**: `#define ACTIVE_MODEL` → `#include "wisdm_test_vectors.h"` sıra zorunlu |

**Sonuçlar — CPU SW vs NPU vs H7 CPU:**

| Model | NPU (atonn bug) | **CPU SW (workaround)** | H7 CPU referans |
|---|---:|---:|---:|
| **wisdm_cnn1d_int8** | 2308 µs / **0/6 PASS** ⚠ | **117488 µs / 6/6 PASS** ✅ | 15874 µs / OK |
| **wisdm_mlp_int8** | 1305 µs / **0/6 PASS** ⚠ | **5001 µs / 6/6 PASS** ✅ | 693 µs / OK |

**Accuracy doğrulama:** Her iki model için CPU SW output Python TFlite ile **byte-byte birebir**:
```
[A-T3 CNN1D] NPU=[-128,-128,-128,122,-127,-123] arg=3 Py=3 PASS
[A-T3 MLP]   NPU=[-128,-128,-128, -1,-125,  -1] arg=3 Py=3 PASS
```

**Latency analizi:**
- **CNN1D**: NPU 2.3 ms ↔ CPU SW 117.5 ms → **NPU 51× hızlı**. H7 M7 CPU 15.87 ms vs N6 M55 CPU 117.5 ms → N6 7.4× yavaş.
- **MLP**: NPU 1.31 ms ↔ CPU SW 5.0 ms → NPU sadece 3.8× hızlı. H7 0.69 ms vs N6 CPU 5.0 ms → N6 7.2× yavaş.

**Karar matrisi (hangi build kullanılır?):**

| Senaryo | Önerilen build | Sebep |
|---|---|---|
| Latency-kritik demo | NPU (KWS_DEPLOY_N6_NPU) | 2.3 ms vs 117 ms, kabul edilebilir accuracy bug ile |
| Accuracy-kritik / fonksiyonel | **CPU SW (KWS_DEPLOY_N6_CPU)** | 6/6 PASS Python ile birebir |
| IRL real-time (20 Hz, 50 ms periyod) | Her ikisi yeterli | CPU SW 117 ms > 50 ms periyod → CNN1D için marjinal; MLP CPU SW 5 ms tamamen yeterli |
| Bench rapor | NPU latency + CPU SW accuracy | İkisini birlikte raporla |

### 7.8 Karşılaşılan sorunlar + uygulanan fix'ler {`DEP_RAP §9`}

| Sorun | Sebep | Fix |
|---|---|---|
| `subdir.mk` bme280 referansı | KWS_BASINC'ten klonlama | `bme280.{c,o,d}` → `mpu6050.{c,o,d}` Edit |
| Driver `.mk` KWS_BASINC path | Hard-coded build script | PowerShell recursive replace `KWS_BASINC_N6_NPU` → `KWS_DEPLOY_N6_NPU` (7 dosya) |
| `objects.list` eksik | robocopy `/XF *.list` excluded | KWS_BASINC'ten kopyala + `bme280.o` → `mpu6050.o` |
| `objects.list` AppliSecure `secure_nsclib.o` yok | Build sırası FSBL→S→NS gerek | Pipeline 3-aşamalı build script'te garanti edildi |
| PowerShell em-dash parse fail | Bash UTF-8 yazımı, PS Windows-1252 oku | em-dash → `--` Edit |

### 7.9 Web Research Referansları (ATONN bug doğrulama) {`DEP_RAP §14`}

ST Community forumlardan ilgili thread'ler:
1. [Some problems about using the NPU inference of the STM32N6 series](https://community.st.com/t5/edge-ai/some-problems-about-using-the-npu-inference-of-the-stm32n6/td-p/817378) — "mismatch in calculation results before and after reshape, in the underlying code module of DMA to NPU" (bizim bulgumuza birebir uyumlu).
2. [STM32N6 — ONNX model performs well in Python but degrades on target](https://community.st.com/t5/edge-ai/stm32n6-onnx-model-performs-well-in-python-including-st/td-p/879492) — MiniFASNet. ST resmi yanıt: "upgrade STEdgeAI v3.0+ ve `stedgeai validate --mode target` ile COS metric oku".
3. [STM32N6 ONNX model — two outputs different on target](https://community.st.com/t5/edge-ai/the-result-of-onnx-model-validate-on-target-has-two-different/td-p/826639) — output channel ordering issue.
4. [LL_ATON_Set_User_Input_Buffer/Output_Buffer returns WRONG_INDEX](https://community.st.com/t5/edge-ai/ll-aton-set-user-input-buffer-output-buffer-just-returns-wrong/td-p/842354) — `--no-outputs-allocation` flag gerek.
5. [ST Edge AI Core — Channel layout NHWC default](https://stm32ai-cs.st.com/assets/embedded-docs/how_to_change_io_data_type_format.html) — atonn implicit Transpose insertion mekaniği.
6. [STM32N6 NPU 8-channel vectorization](https://stedgeai-dc.st.com/assets/embedded-docs/stneuralart_programming_model.html) — class count ≠ multiple of 8 olası padding bug kaynağı.

### 7.10 CSV satırları {`CSV_MASTER`}

```
KWS_Deploy_N6,Hareket/IMU,wisdm_cnn1d_int8,WISDM,CNN1D,STM32N657X0,20,2308,0,2307,2308,0,0,YES,PENDING,NPU AXISRAM5 weights (58KB) + Bug-1 STAI scratch fix (NPU_REAL_IN_ADDR=0x34270210). STEdgeAI 4.0.0 atonn v1.1.3-262 n6-noextmem mpool. CPU 600 MHz/NPU 800 MHz (NS-side PLL fix). mean_cy=1384896 std=451. ACCURACY=0/6 NPU vs Python TFlite ref (sentetik 6 vec) -- ATONN CLASS PERMUTATION BUG: NPU output input-reactive (STAI fix gecerli) ama argmax slot pozisyonu yanlis (vec0/1 Yazma->Kosma, vec3/4/5 yine wrong). Magnitude'lar dogru. H7 CPU 15874 us vs N6 NPU 2308 us = N6 6.88x hizli (latency NPU acceleration). IRL test: MPU6050 sensor henuz baglanmadi - dual-bus I2C scan (I2C1 PH9/PC1 + I2C2 PB10/PB11) bos. Sensor baglandiginda USB tak-cikar yeterli (otomatik bus detect + APP_MODE_IRL).
KWS_Deploy_N6,Hareket/IMU,wisdm_mlp_int8,WISDM,MLP,STM32N657X0,20,1305,0,1305,1305,0,0,YES,PENDING,NPU AXISRAM5 weights (193KB) + Bug-1 STAI scratch fix. STEdgeAI 4.0.0 atonn v1.1.3-262 n6-noextmem mpool. CPU 600 MHz/NPU 800 MHz (NS-side PLL fix). mean_cy=783240 std=76. ACCURACY=0/6 NPU vs Python TFlite ref -- ATONN CLASS PERMUTATION BUG (CNN1D ile birebir ayni pattern; magnitude'lar dogru). H7 CPU 693 us vs N6 NPU 1305 us = N6 1.88x YAVAS (tiny MLP NPU init+cache+flush overhead inference compute'tan buyuk, beklenen). NPU avantaji yok bu boyutta. IRL: PENDING ayni sensor durumu.
KWS_Deploy_N6,Hareket/IMU,wisdm_lstm_int8,WISDM,LSTM,STM32N657X0,-,-,-,-,-,-,-,SKIP,-,X-CUBE-AI 10.2 H7'de fail oldu - atonn v1.1.3'te denenmedi (zaman kisiti); WISDM CNN1D+MLP 2 build hedefi tamam.
```

---

## Bölüm 8 — CLI Otomasyon Pipeline (CubeIDE bağımlılığı yok) {`MEM/n6_experimental_test_status.md`, `S29A`, `S29B`}

KWS_N6_TZ_TEST + sonraki 3 KWS proje tek-komut flash + UART capture
sequence'ı keşfedildi. CubeIDE GUI gerekmiyor.

### 8.1 ST-LINK gdbserver `-k` flag keşfi {`MEM/n6_experimental_test_status.md §CLI`}

**Anahtar bulgu:** ST-LINK gdbserver `-k` (--initialize-reset) flag'i kritik
— bu olmadan kod bootrom trap'ine düşüyor. Önceki tüm "error 138" +
"0xCAFEDEAD" mağazasının sebebi tek bu flag eksikliğiydi.

**gdbserver başlatma (PowerShell run_in_background):**
```
ST-LINK_gdbserver.exe -p 61234 -l 1 -v -s -d -k -m 1 -cp <CubeProgrammer-path>
```
Flag açıklamaları:
- `-d` SWD, `-v` verbose, `-s` --verify, `-k` --initialize-reset (KRITIK)
- `-m 1` apID, `-l 1` log level, `-cp` CubeProgrammer path
- `-e` (persistent) opsiyonel ama tavsiye edilir — single GDB session sırasında zaten ayakta

### 8.2 GDB script (sade — run_v5.gdb)

```
set pagination off
set confirm off
target extended-remote localhost:61234
file <AppliNonSecure>.elf
load <FSBL>.elf
load <AppliSecure>.elf
load <AppliNonSecure>.elf
continue
```
- monitor reset/halt YOK — `-k` flag tüm reset'i yapıyor
- set $pc YOK — load otomatik entry point belirliyor
- `continue` ile kod çalışmaya başlıyor

### 8.3 UART logger pattern (PowerShell hidden window)

```powershell
$port = New-Object System.IO.Ports.SerialPort 'COM9',209700,'None',8,'One'
$port.ReadTimeout = 500
$port.Open()
while ($true) {
    try { Add-Content $LogFile -Value $port.ReadLine() }
    catch { Start-Sleep -Milliseconds 50 }
}
```
NUCLEO-N657X0-Q ST-LINK VCP: **COM9 @ 209700 baud** (115200 değil!).

### 8.4 UART logger v2 (paket kaybı önleyici) {`MEM/kws_basinc_n6_4builds_done.md`}

v1 13-14/20 paket yakalıyordu. StreamWriter + ReadExisting() byte-bazlı
pattern ile tüm 20 sample tutarlı yakalanıyor.

### 8.5 Test edilmiş sequence

- KWS_N6_TZ_TEST üzerinde 2026-05-29: 12 inference (6 vector × 2 layout) tam çıkış, SUMMARY satırı dahil, 45 KB UART log dosyaya yazıldı, kayıp yok
- Çıktı CubeIDE GUI debug session'la birebir tutarlı
- Reference: `N6_EXPERIMENTAL_TEST/uart_logger.ps1`, `KWS_N6_TZ_TEST/run_v5.gdb`

### 8.6 PowerShell build_flash_capture.ps1 pattern (KWS_BASINC + KWS_DEPLOY)

```powershell
# 1) UART logger (PowerShell hidden, COM9 209700 baud)
Start-Process powershell -ArgumentList @('-ExecutionPolicy','Bypass','-WindowStyle','Hidden',
  '-File','N6_EXPERIMENTAL_TEST\uart_logger.ps1',
  '-LogFile','<projedir>\uart.log')

# 2) gdbserver (-k -e KRITIK)
& "$gdbserver" -p 61234 -l 1 -v -s -d -k -e -m 1 -cp $cubeProgDir

# 3) GDB flash (run_v5.gdb: 3 ELF load + continue)
& "$gdb" -batch -x run_v5.gdb
```

### 8.7 Model swap script (set_active_model.ps1)

`ACTIVE_MODEL` #define + 6 dosyayı AppliNonSecure altına kopyalar:
- network.c, network.h
- stai_network.c, stai_network.h
- npu_weights_blob_axisram5.c, npu_weights_blob_axisram5.h

Build pipeline sonrası:
- Tüm Debug *.mk dosyalarında path string KWS_<PROJ>_N6_NPU → KWS_<PROJ>_N6_CPU rename (CPU SW workaround için)
- `objects.list`'ten `Core/Src/npu_weights_blob_axisram5.o` ve `X-CUBE-AI/App/stai_network.o` çıkar; `X-CUBE-AI/App/network_data.o` ekle

### 8.8 raw_to_c_blob.py (weight blob conversion)

Her stedgeai generate output'undan AXISRAM3/4/5/6 hedefli C array üretir.
Reusable, KWS_N6_TZ_TEST için ilk yazıldı, sonra KWS_Ses_N6 ve KWS_Basinc_N6
projelerinde aynı yapı kullanıldı.

### 8.9 STAI scratch addr extract (her generate sonrası)

```bash
grep -E "\.(scratch|general\.input|general\.output)\.mem\.start_offset" \
    path/to/network.c | head -3
```
Çıktı formatı:
```c
.general.input.mem.start_offset = ((unsigned char *)(... 0x34270000UL + 528))) /* Equivalent hex address = 0x34270210UL */,
.scratch.mem.start_offset = ((unsigned char *)(... 0x34270000UL + 0))) /* Equivalent hex address = 0x34270000UL */,
.general.output.mem.start_offset = ((unsigned char *)(... 0x34270000UL + 512))) /* Equivalent hex address = 0x34270200UL */,
```
Her stedgeai generate sonrası adres grep + hardcoded define update zorunlu.

### 8.10 STEdgeAI 4.0.0 generate komut kalıpları

**NPU build (atonn compile):**
```
stedgeai generate \
  -m kws_tcresnet_direct_int8.tflite \
  --target stm32n6 \
  --name network \
  --st-neural-art n6-allmems-O3@user_neuralart.json
```

**CPU SW build (workaround):**
```
stedgeai generate \
  -m wisdm_cnn1d_int8.tflite \
  --target stm32n6 \
  --name network \
  --workspace gen_ws_cpu/wisdm_cnn1d \
  --output gen_out_cpu/wisdm_cnn1d
# YOK: --st-neural-art
```

### 8.11 STEdgeAI Toolchain Tespit Edilen Konum {`S29A`}

| Bileşen | Sürüm | Konum |
|---|---|---|
| ✅ STEdgeAI Core | **4.0.0** (atonn v1.1.3-262, STM32CubeAI 12.0.0-RC4) | `C:\ST\New_STEdgeAI\4.0\` |
| ✅ STM32CubeIDE | **2.1.1** (GCC 14.3 + embedded prog 2.2.400) | `C:\ST\STM32CubeIDE_2.1.1\` |
| Eski X-CUBE-AI | **10.2.0** (atonn v1.1.1-14, NetworkRuntime1020_CM55_GCC.a) | `~\STM32Cube\Repository\Packs\STMicroelectronics\X-CUBE-AI\10.2.0\` (KWS_N6_FINAL orijinal stack — korunuyor) |

---

## Bölüm 9 — Karşılaştırma Tabloları (H7 vs N6)

### 9.1 Master benchmark — H7 CPU vs N6 NPU vs N6 CPU SW {`CSV_MASTER`}

**KWS Ses (Speech Commands V2):**

| Model | H7 M7 CPU SW (550 MHz, X-CUBE-AI 7.x) | N6 NPU (PLL aktif: 600/800 MHz) | N6 CPU SW (lite_operators, 600 MHz) | N6/H7 NPU | Accuracy |
|---|---:|---:|---:|---:|---|
| kws_dnn_direct_int8 | 885 µs (preproc 35.4 ms) | 733 µs (n=20, std=0.12, mean_cy=439695) | — | 1.21× hızlı | N/A* |
| kws_tcresnet_direct_int8 | 2730 µs (preproc 35.4 ms) | 1423 µs (n=20, std=0.10, mean_cy=855836) | **20609 µs (6/6 PASS)** | 1.92× hızlı | NPU 1/6 (ATONN); CPU 6/6 |
| kws_dscnn_direct_int8 | 61193 µs | 3078 µs (n=20, std=0.11, mean_cy=1846723, NPU 400 MHz) | — | **19.88× hızlı** | N/A* |

\* Model-specific test vectors pending (TC-ResNet vectors farklı feature space).

**KWS Basinc (BME280 IoT/Weather):**

| Model | H7 M7 CPU SW (550 MHz) | N6 NPU (PLL: 600/800 MHz) | N6/H7 oranı | Accuracy |
|---|---:|---:|---:|---|
| anomaly_cnn_int8 | 134 µs | 712 µs (n=20, mean_cy=427406, std=88) | N6 5.3× **yavaş** | 13/20 (post-STAI-fix, kalan 7 ATONN permute) |
| anomaly_mlp_int8 | 20 µs | 376 µs (n=20, mean_cy=225609, std=83) | N6 19× yavaş | pre-fix `[127,-128]` sabit; post-fix bekliyor |
| weather_cnn_int8 | 481 µs | 1860 µs (n=20, mean_cy=1116290, std=69) | N6 3.9× yavaş | Cloudy match (vec0 co-incident) |
| weather_mlp_int8 | 54 µs | 724 µs (n=20, mean_cy=434646, std=84) | N6 13× yavaş | Cloudy match (aynı co-incidence) |

**KWS Deploy (WISDM IMU):**

| Model | H7 M7 CPU SW (550 MHz) | N6 NPU (PLL: 600/800 MHz) | N6 CPU SW (600 MHz) | N6/H7 NPU | Accuracy |
|---|---:|---:|---:|---:|---|
| wisdm_cnn1d_int8 | 15874 µs | **2308 µs** (n=20, mean_cy=1384896, std=451) | **117488 µs (6/6 PASS)** | N6 6.88× hızlı | NPU 0/6 (ATONN); CPU 6/6 |
| wisdm_mlp_int8 | 693 µs | **1305 µs** (n=20, mean_cy=783240, std=76) | **5001 µs (6/6 PASS)** | N6 1.88× yavaş | NPU 0/6 (ATONN); CPU 6/6 |
| wisdm_lstm_int8 | — (SKIP X-CUBE-AI fail) | — (atonn dene yok) | — | — | SKIP |
| ucihar_cnn1d/mlp/lstm | — (SKIP: 561 pre-computed feature impractical) | — | — | — | SKIP |

### 9.2 NPU vs CPU SW vs H7 — Her model için detaylı

| Senaryo | KWS_Ses_N6 TC-ResNet | KWS_Deploy_N6 CNN1D | KWS_Deploy_N6 MLP |
|---|---:|---:|---:|
| H7 CPU SW (550 MHz, M7 + CMSIS-NN) | 2.73 ms | 15.87 ms | 0.69 ms |
| N6 NPU (NPU 800 MHz / CPU 600 MHz) | 1.42 ms (1.92×) | 2.31 ms (6.88×) | 1.31 ms (1.88× yavaş) |
| N6 CPU SW (M55 lite_operators, 600 MHz) | 20.6 ms (7.55× yavaş) | 117.5 ms (51× yavaş) | 5.0 ms (3.8× yavaş) |
| H7→N6 CPU SW oranı | 7.55× | 7.40× | 7.20× |

**Çıkarım:** N6 M55 lite_operators ARM optimization seviyesi H7 M7 CMSIS-NN'den
~7× daha yavaş (her model için aynı oran, derleyici/ABI fark). NPU acceleration:
- DS-CNN (büyük model, çok activations): 20× hızlı, NPU avantajı belirgin
- CNN1D (orta): 7× hızlı
- DNN/TC-ResNet (orta küçük): 1.2-1.9× hızlı
- MLP (tiny): NPU overhead dominant, H7'den yavaş bile olabilir

### 9.3 Clock domain etkisi (64 vs 600 MHz CPU, NPU 400/800)

**Bench sonuçları (PLL aktif öncesi vs sonrası, KWS_Ses_N6):**

| Model | 64 MHz HSI (PLL yok) | 600/800 MHz PLL aktif | Hız faktörü |
|---|---:|---:|---|
| DNN NPU | 6772 µs (n=20, std=2.4) | 733 µs | 9.2× |
| TC-ResNet NPU | 11008 µs (n=20, std=1.2) | 1423 µs | 7.7× |
| DS-CNN NPU | 27246 µs (n=20, std=4.8, NPU 400 MHz) | 3078 µs | 8.9× |
| TC-ResNet CPU SW | 146881 µs (n=20, std=11.4) | 20609 µs | 7.1× |

PLL aktivasyonu ile ~8× hızlanma her modelde. NPU 800 vs 400 MHz farkı:
TC-ResNet ve DNN için ihmal edilebilir (compute küçük), DS-CNN için 800 MHz hang.

### 9.4 Static model özet (F4 referans) {`BenchmarkOzet/model_statik_ozet_f4.csv`}

| model | params | flash_KiB | ram_KiB | macc |
|---|---:|---:|---:|---:|
| f4_anomaly_cnn_int8 | 6466 | 6.70 | 6.44 | 15136 |
| f4_anomaly_mlp_int8 | 2402 | 2.63 | 0.70 | 2432 |
| f4_kws_dnn_direct_int8 | 261100 | 255.30 | 12.52 | 261280 |
| f4_kws_dscnn_direct_int8 | 22604 | 23.80 | 117.72 | 21,739,776 |
| f4_kws_tcresnet_direct_int8 | 25300 | 25.70 | 10.34 | 1,168,704 |
| f4_ucihar_cnn1d_int8 | 39942 | 39.87 | 33.88 | 5,385,184 |
| f4_ucihar_lstm_int8 | — | — | — | — (FAILED) |
| f4_ucihar_mlp_int8 | 82470 | 81.21 | 3.02 | 82560 |
| f4_weather_cnn_int8 | 25604 | 25.77 | 7.88 | 59840 |
| f4_weather_mlp_int8 | 10980 | 11.39 | 1.39 | 11040 |
| f4_wisdm_cnn1d_int8 | 55302 | 54.96 | 26.38 | 3,963,296 |
| f4_wisdm_lstm_int8 | — | — | — | — (FAILED) |
| f4_wisdm_mlp_int8 | 195398 | 192.15 | 4.51 | 195488 |

---

## Bölüm 10 — Tüm Karşılaşılan Hatalar ve Çözümleri (Kronolojik)

### 10.1 Bring-up faz (S03B, S09A, S09B — 2026-05-03 → 05-09)

| # | Tarih+session | Hata | Tespit yöntemi | Çözüm | Memory'ye yansıma |
|---|---|---|---|---|---|
| B1 | 2026-05-03 / S03A | H7 CSV'lerinde model adı uyumsuzluğu (`_direct` suffix eksik) | python `_kontrol` tool | benchmark_MASTER.csv normalize | — |
| B2 | 2026-05-03 / S03B | DS-CNN N6 X-CUBE-AI 10.2.0 generate fail: `_lower_Conv: Assertion 'hw_ptr != nullptr' failed` | stedgeai generate log | DS-CNN için CPU runtime planı | DSCNN STEdgeAI 4.0.0 ile sonradan başarılı oldu (n6_npu_root_cause_confirmed §Yan bulgu) |
| B3 | 2026-05-09 / S09A | SAI MSP `DMA_SRC_DATAWIDTH_BYTE` 24-bit slot okurken yanlış | DMA hiç çalışmaz veya hatalı veri | `DMA_SRC_DATAWIDTH_WORD` | TUZAK 5 |
| B4 | 2026-05-09 / S09B | X-CUBE-AI sadece network.c üretiyor, middleware boşta — `LL_ATON_RT_*` undefined ref | linker error | 17 adet `mw_*.c` redirector kopyala + .cproject sourceEntries | TUZAK 2, TUZAK 3 |
| B5 | 2026-05-09 / S09B | `.noncacheable` linker'da boşa düşüyor | DMA cache'lenmiş bellek üzerinden çalışıyor | linker ld input pattern eklendi | TUZAK 1 |
| B6 | 2026-05-09 / S09B | `HAL_SAI_Receive_DMA` HAL_OK döner, DMA hiç transfer yapmaz: `CSR=0x00001001 (USEF)` | HPDMA linked-list circular sessiz USEF | Plain DMA + RxCpltCallback ping-pong | TUZAK 6 |
| B7 | 2026-05-09 / S09B | DMA TC asserts, callback'ler tetiklenir AMA buffer hep 0x00000000 (NS context'te) | sentinel pattern (deadbeef/cafebabe) | (silent drop — bkz. B12) | TUZAK 12 (kısmen) |
| B8 | 2026-05-09 / S09B | LL_ATON `__WFE` sonsuz uykuya geçiyor | İlk inference asla dönmez | aktif polling kullan, WFE atla | TUZAK 8 |
| B9 | 2026-05-09 / S09B | `LL_ATON_Get_User_Input_Buffer` NULL döner | inference sessizce atlanır | `LL_ATON_Input_Buffers_Info` + `LL_Buffer_addr_start` | TUZAK 9 |
| B10 | 2026-05-09 / S09B | `HAL_RIF_MODULE_ENABLED` define yorum'da | RIF setup kodu derlemeye girmez | hal_conf.h'de uncomment | TUZAK 10 |
| B11 | 2026-05-09 / S09B | NS PRIMASK set kalıyor → tüm IRQ maskeli | DMA TC tetiklenmiyor ama cb_count=0 | main başında `__set_PRIMASK(0)` + `__enable_irq()` | TUZAK 7 |
| B12 | 2026-05-09 / S09B | HPDMA1 channel default Secure → NS'te SAI'den 0 okur | TUZAK 12 derin tanı | AppliSecure'da `HAL_DMA_ConfigChannelAttributes` ile NSEC+NPRIV+SRC_NSEC+DEST_NSEC | TUZAK 12 |
| B13 | 2026-05-09 / S09B | SAI RX DMA `FIFOTHRESHOLD_EMPTY` toksik | `SAI->SR=0` FIFO hiç dolmuyor | `FIFOTHRESHOLD_HF` override | TUZAK 13 |

### 10.2 KWS_N6_FINAL DMA çıkmazı (S09B aae36c99 — 2026-05-09 → 05-23)

| # | Hata | Tespit | Çözüm/Sonuç |
|---|---|---|---|
| D1 | DMA silent drop NS context'te AXISRAM yazımı | 40+ hipotez (cache, RIF, MPU, port, FSBL port) hepsi fail | Polling fallback. Silicon errata hipotezi en güçlü kalan açıklama |
| D2 | Faz 1A — RAMCFG WriteProtect şüphesi | Register tablosu | RAMCFG'de WP yok, hipotez geçersiz |
| D3 | Faz 1B — LPUART mem-to-peripheral DMA testi | inline string YOK ama CDAR/CBR1 ilerlemiş | Peripheral dest da fail → bus master seviyesi |
| D4 | Faz 2 retry — Secure context mem-to-mem DMA testi | BKPT + GDB Memory View, dst_sec=deadbeef | Secure'da da fail → NS-spesifik değil |
| D5 | Faz 3 — FSBL init port to AppliSecure (PWR_ExtSupply + Clock + ICACHE) | `[FSBL_PORT_TEST]` marker görünüyor ama DMA hala fail | Hipotez tamamen elendi |

### 10.3 KWS_N6_FINAL NPU EP2 fail (S09B → S23 — 2026-05-23 → 05-25)

| # | Hata | Tespit | Çözüm/Sonuç |
|---|---|---|---|
| E1 | NPU input-invariant uniform `[-107]` (Aşama A) | 5 farklı mel pattern → identical output | Bug 1: weight blob hiç yüklenmiyordu (Linker MEMORY yok). `npu_weights_blob.c` + `npu_weights_load()` |
| E2 | Aşama B non-determinism (iki build farklı çıktı) | Cache eviction zamanlamasına bağlı | Bug 2: CPU D-cache fix (mcu_cache_clean_range + mcu_cache_invalidate_range) |
| E3 | Aşama C EP2 fail (I1 PASS, I2-I6 22.8k cycle anında biter) | Tur 8 kapsamlı diagnostic, WDIAG, hex dump | Kök neden ST grafiğinde Conv2D_5 yürütme yolunda izole. NPU yolu kapatıldı, CPU runtime'a karar verildi |

### 10.4 STEdgeAI 4.0.0 + atonn v1.1.3-262 (S29A → S29B → S29C → S30A, 2026-05-29 → 05-30)

| # | Hata | Tespit | Çözüm/Sonuç |
|---|---|---|---|
| N1 | "STEdgeAI numerical bug" (TC-ResNet 2/6 PASS) | KWS_N6_TZ_TEST üzerinde | İki ayrı bug imiş, Bug-A bizim, Bug-B ST |
| N2 | Bug-A: `stai_network_get_inputs()` SCRATCH dönüyor | KWS_Basinc_N6 anomaly_cnn DEEP_TEST 20 sample | Hardcoded `NPU_REAL_IN_ADDR` + volatile pointer (STAI_FIX MD) |
| N3 | Bug-B: ATONN class permutation | Bug-A fix sonrası argmax pozisyonu permute (4 tweak bit-exact aynı) | ST'ye bug raporu (ST_BUG MD). Etkilenen 7+ model. WORKAROUND: CPU SW (--st-neural-art FLAG'siz) |
| N4 | AppliSecure FSBL_PORT_SystemClock_Config guard yanlış tetikleniyor → NS'de CPU 64 MHz HSI | Stopwatch test (1M NOP/78ms = 64 MHz) | NS-side PLL aktivasyon — main.c başında HAL_RCC_OscConfig+ClockConfig idempotent guard'lı |
| N5 | DS-CNN NPU 800 MHz hang | stai_network_run SUMMARY satırı hiç gelmiyor | `IC11Selection.ClockDivider = 6` → NPU 400 MHz |
| N6 | CPU SW runtime compute=0 (250 cycle) | Bench output sıfır | `stai_network_set_activations/inputs/outputs` zorunlu |
| N7 | `stai_network_get_info` linker undefined | CPU SW build | `-DHAVE_NETWORK_INFO` define ekle |
| N8 | KWS_DEPLOY_N6_CPU MLP'de 3/6 yanlış görünüyor | Include sırası bug | `#define ACTIVE_MODEL` → `#include "wisdm_test_vectors.h"` sıra zorunlu |

### 10.5 I2C bring-up bug'ları (S29C aa8f6164)

| # | Hata | Tespit | Çözüm/Sonuç |
|---|---|---|---|
| I1 | I2C1 RIF SECURE default, NS'ten erişim engelli | I2C scan found=0 | AppliSecure RIF NSEC + GPIOH/PIN_9, GPIOC/PIN_1 NSEC|NPRIV |
| I2 | KWS_N6_TZ_TEST'te `stm32n6xx_hal_i2c.c/_ex.c` YOK | undef ref | Parent Drivers'tan kopya + `HAL_I2C_MODULE_ENABLED` açıldı |
| I3 | BME280 I2C1 ve I2C2 bus'larında bulunamadı (found=0) | Dual-bus scan | Donanım sorunu (yazılım tarafı OK); kullanıcı tarafında debug |

### 10.6 Hatalar dağılımı özeti

| Faz | Hata sayısı | Çözüm yöntemi |
|---|---:|---|
| Bring-up (TUZAK 1-14) | 14 | Patch + lessons learned `STM32N6_NS_TUZAKLAR.md` |
| KWS_N6_FINAL DMA çıkmazı | 5 alt-faz (40+ hipotez) | Polling fallback, çözülemedi (silicon errata hipotezi) |
| KWS_N6_FINAL NPU EP2 | 3 aşama (A→B→C) | İki bug fix + NPU yolu kapatma kararı |
| STEdgeAI 4.0.0 transition | 8 alt-hata (STAI scratch, ATONN permute, PLL, DSCNN hang, CPU SW config, include sırası) | Code fix'ler + STOP kararı |
| I2C bring-up | 3 | RIF NSEC + parent driver kopya + dual-bus scan |

---

## Bölüm 11 — Çalışan Kod Kalıpları (Reference)

### 11.1 PLL aktivasyon NS-side kod (tam) {`MEM/stm32n6_ns_side_pll_fix.md`}

Bkz. Bölüm 5.3.

### 11.2 BME280 driver port H7 → N6 farkları {`MEM/stm32n6_i2c_dual_bus_diagnostic.md`}

H7 I2C1 = PB8/PB9. N6'da PB8/PB9 farklı işlevde olabilir — pin map mutlaka
CubeMX'te yeniden bak. Timing register 0x10707DBC (H7 PCLK=120MHz 100kHz
değeri) N6'da yaklaşık aynı hızda çalışır ama doğru değil — BME280
toleranslı.

### 11.3 STAI hardcoded input addr workaround {`STAI_FIX`}

Bkz. Bölüm 6.6.

### 11.4 Cache double flush pattern {`MEM/stm32n6_cpu_dcache_npu_coherency.md`}

CPU yazıp NPU okuyacak (input):
```c
mcu_cache_clean_range(in_ptr, in_len);          // CPU D-cache → RAM
npu_cache_clean_invalidate_range(in_ptr, in_len); // NPU CACHEAXI
```

NPU yazıp CPU okuyacak (output):
```c
npu_cache_invalidate();                          // NPU CACHEAXI invalidate
mcu_cache_invalidate_range(out_ptr, out_len);    // RAM → CPU D-cache
```

Range 32-byte cache line aligned: `end = (end + 31) & ~31`.

### 11.5 6 vector self-test harness {`KWSN6F/kws_npu_selftest`}

KWS_N6_FINAL `main.c::run_inference + kws_npu_selftest` (workspace root'ta da
`kws_npu_test_vectors.h` var, 153 KB). 6-vector cold-restart harness, UART log
formatı portatif.

### 11.6 Cold restart pattern {`INV §14.2`}

```c
==== COLD RESTART ====
[NPU PRE-COLD] CLKCTRL=... AGATES0=... AGATES1=... BGATES=... INTCTRL=...
[NPU POST-NPU-RST] hepsi 0
[NPU POST-ATON-INIT] tekrar enabled state
[HEX] W base 0x342E0000 = ... (network.c metadata ile match)
==== COLD RESTART DONE ====
```

### 11.7 N6 NPU inference pattern — per-call Init+DeInit ZORUNLU (eski API) {`MEM/stm32n6_sai_inmp441_config.md`}

**BOOT'ta:**
```c
npu_cache_init();
npu_cache_enable();
LL_ATON_RT_RuntimeInit();
// Init_Network burada DEĞİL — per-inference yapılıyor
```

**Per inference:**
```c
LL_ATON_RT_Init_Network(&inst);                // 1. ec_network_init + state init
in_info  = LL_ATON_Input_Buffers_Info(&inst);  // 2. buffer info Init SONRASI
in_ptr   = LL_Buffer_addr_start(in_info);
memcpy(in_ptr, mel_buf, copy_len);             // 3. mel yaz
npu_cache_clean_invalidate_range(in_ptr, ...); // 4. cache sync
do { ret = LL_ATON_RT_RunEpochBlock(...); } while (ret != DONE);  // 5. run
npu_cache_invalidate();                        // 6. NPU writes fresh read
out_ptr = LL_Buffer_addr_start(out_info);
argmax(out_ptr, 12);                           // 7. read
LL_ATON_RT_DeInit_Network(&inst);              // 8. clean up
```

**YANLIŞ PATTERN — boot Init + per-inference Reset_Network:** `LL_ATON_RT_Reset_Network`
SADECE state machine pointer reset eder (DeInit + __Init internal),
**ec_network_init ÇAĞIRMAZ**. Reset_Network sonrası RunEpoch hemen DONE döner
compute YAPMADAN. 2. inference'tan itibaren cy=325k civarı (gerçek inference
3-13M cycle). Output stuck 1. inference'ın değerinde.

### 11.8 SAI Philips I2S + INMP441 doğru config {`MEM/stm32n6_sai_inmp441_config.md`}

- `Protocol = SAI_FREE_PROTOCOL`
- `AudioMode = SAI_MODEMASTER_RX`
- `DataSize = SAI_DATASIZE_24`, `FirstBit = MSB`
- `ClockStrobing = SAI_CLOCKSTROBING_FALLINGEDGE`
- `FrameLength = 64`, `ActiveFrameLength = 32`
- **`FSDefinition = SAI_FS_CHANNEL_IDENTIFICATION`** (STARTFRAME değil)
- `FSPolarity = SAI_FS_ACTIVE_LOW`
- **`FSOffset = SAI_FS_BEFOREFIRSTBIT`** (FBOFF=3 register'da)
- `FirstBitOffset = 0`, `SlotSize = SAI_SLOTSIZE_32B`, `SlotNumber = 2`
- `SlotActive = 0x0003` (SLOTEN HIGH 16 bits)
- `FIFOThreshold = SAI_FIFOTHRESHOLD_EMPTY` (CPU polling) ya da `_HF` (DMA)
- `MckOutput = DISABLE` (INMP441 MCLK kullanmaz)

**SAI kernel clock:** PCLK2 (300 MHz) yerine HSI (64 MHz) seç. INMP441 max 3
MHz BCLK destekliyor, MCKDIV ile 2 MHz BCLK üretmek HSI'den daha kolay.

**SLOTR register mask BUG (DİKKAT):** SLOTR.SLOTEN bits[31:16]:
```c
// YANLIŞ — LOW 16 bits'i 0x0003 yapar → FBOFF=3, NBSLOT=0
SLOTR = (SLOTR & 0xFFFF0000U) | 0x0003U;

// DOĞRU — SLOTEN HIGH 16 bits'de
SLOTR = (SLOTR & 0x0000FFFFU) | ((uint32_t)0x0003U << 16);
```

Yanlış mask NBSLOT=0 yapar → frame'de 1 slot only → FREQ rate yarıya iner →
3200 sample 50ms yerine 98ms çekilir.

**Sign-extension:**
```c
int32_t s = (raw << 8) >> 8;   // sign-extend bit 23
```
MSB-aligned yorum (`(raw>>8) ^ 0x800000 - 0x800000`) YANLIŞ — hep pozitif
çıkar çünkü upper byte=0 ile sign bit tetiklenmez.

### 11.9 I2C dual-bus diagnostic pattern {`MEM/stm32n6_i2c_dual_bus_diagnostic.md`}

```c
I2C_HandleTypeDef *buses[2] = { &hi2c1, &hi2c2 };
I2C_HandleTypeDef *g_bme_bus = NULL;
for (int b = 0; b < 2; b++) {
  for (uint8_t a = 0x08; a < 0x78; a++) {
    if (HAL_I2C_IsDeviceReady(buses[b], a << 1, 2, 50) == HAL_OK) {
      /* slave bulundu */
      if (a == 0x76 || a == 0x77) g_bme_bus = buses[b];
    }
  }
}
```

Yorumlama:
- Bus0/Bus1 her ikisinden de cevap yok → **donanım** (power, wiring, dead module)
- Sadece bir bus'ta cevap → kullanıcı oraya wire'lamış
- Bus'ta beklenmedik adres (örn. 0x68=MPU6050) → modül yanlış olabilir
- Scan hang ediyorsa → I2C peripheral kendisi broken, RIF/clock/AF setup'ta hata

### 11.10 AppliSecure I2C RIF setup şablonu

```c
/* Tüm I2C peripheral'lar NSEC|NPRIV */
HAL_RIF_RISC_SetSlaveSecureAttributes(RIF_RISC_PERIPH_INDEX_I2C1, RIF_ATTRIBUTE_NSEC | RIF_ATTRIBUTE_NPRIV);
HAL_RIF_RISC_SetSlaveSecureAttributes(RIF_RISC_PERIPH_INDEX_I2C2, RIF_ATTRIBUTE_NSEC | RIF_ATTRIBUTE_NPRIV);
/* Tüm I2C pin attribute NSEC|NPRIV */
HAL_GPIO_ConfigPinAttributes(GPIOH, GPIO_PIN_9,  GPIO_PIN_NSEC|GPIO_PIN_NPRIV); /* I2C1_SCL */
HAL_GPIO_ConfigPinAttributes(GPIOC, GPIO_PIN_1,  GPIO_PIN_NSEC|GPIO_PIN_NPRIV); /* I2C1_SDA */
HAL_GPIO_ConfigPinAttributes(GPIOB, GPIO_PIN_10, GPIO_PIN_NSEC|GPIO_PIN_NPRIV); /* I2C2_SCL */
HAL_GPIO_ConfigPinAttributes(GPIOB, GPIO_PIN_11, GPIO_PIN_NSEC|GPIO_PIN_NPRIV); /* I2C2_SDA */
```

### 11.11 NS msp.c — HAL_I2C_MspInit

```c
void HAL_I2C_MspInit(I2C_HandleTypeDef *hi2c) {
  GPIO_InitTypeDef g = {0};
  g.Mode = GPIO_MODE_AF_OD; g.Pull = GPIO_PULLUP; g.Speed = GPIO_SPEED_FREQ_LOW;
  if (hi2c->Instance == I2C1) {
    __HAL_RCC_GPIOH_CLK_ENABLE(); __HAL_RCC_GPIOC_CLK_ENABLE();
    g.Alternate = GPIO_AF4_I2C1;
    g.Pin = GPIO_PIN_9;  HAL_GPIO_Init(GPIOH, &g);
    g.Pin = GPIO_PIN_1;  HAL_GPIO_Init(GPIOC, &g);
    __HAL_RCC_I2C1_CLK_ENABLE();
  } else if (hi2c->Instance == I2C2) {
    __HAL_RCC_GPIOB_CLK_ENABLE();
    g.Alternate = GPIO_AF4_I2C2;
    g.Pin = GPIO_PIN_10; HAL_GPIO_Init(GPIOB, &g);
    g.Pin = GPIO_PIN_11; HAL_GPIO_Init(GPIOB, &g);
    __HAL_RCC_I2C2_CLK_ENABLE();
  }
}
```

### 11.12 CSV format örnekleri {`CSV_MASTER`}

Header:
```
proje,sensor_tipi,model,dataset,arch,board,n,infer_mean_us,infer_std_us,infer_min_us,infer_max_us,preproc_mean_us,preproc_std_us,deployed,irl_test,notlar
```

Örnek satır (H7):
```
KWS_Basinc_H7,Basinc/Anomali,anomaly_cnn_int8,IoTTelemetry,CNN,STM32H723ZG,20,134.00,3.91,133,151,0.00,0.00,YES,-,
```

Örnek satır (N6 NPU):
```
KWS_Ses_N6,Ses/KWS,kws_dscnn_direct_int8,SpeechCommandsV2,DS-CNN,STM32N657X0,20,3077.87,0.11,3077.64,3078.04,-,-,YES,-,NPU AXISRAM5 weights ... H7 61193 us vs N6 NPU 3078 us = N6 19.9x hizli (en carpici sonuc).
```

### 11.13 NPU runtime alternatif — eski X-CUBE-AI 10.2.0 LL_ATON pattern

KWS_N6_FINAL'de kullanılan eski runtime pattern (per inference):
```c
do { ret = LL_ATON_RT_RunEpochBlock(&NN_Instance_Default);
     /* if (ret == LL_ATON_RT_WFE) __WFE();  // KULLANMA — sonsuz uyku */
} while (ret != LL_ATON_RT_DONE);
```

19 epoch sırasıyla. STEdgeAI 4.0.0'da bu pattern yerine tek `stai_network_run(s_net, STAI_MODE_SYNC)` çağrısı (yeni runtime 14-epoch internal).

---

## Bölüm 12 — Açık Konular / Sürdürülecekler

### 12.1 Bug raporları (ST'ye)

- **ST'ye ATONN class permutation bug** — STM32N6_ATONN_CLASS_PERMUTATION_BUG.md hazır.
  ST'ye gönderim için tam paket: `N6_EXPERIMENTAL_TEST/KWS_N6_TZ_TEST/` reproducer,
  Python TFlite ref h5_verify_vectors.py, 4 UART log tweak'i, test vectors header.
  WISDM CNN1D+MLP doğrulama da ekle (toplam etkilenen: 7+ model, 2/4/6/12 class).

### 12.2 KWS_N6_FINAL eski stack için bug raporu (opsiyonel)

- X-CUBE-AI 10.2.0 / atonn v1.1.1-14 TC-ResNet 19-epoch parse'ta EP2/Conv2D_5
  fail (I2+). NPU_INVESTIGATION_REPORT.md hazır, §9.1 doğrudan kullanılabilir.

### 12.3 Re-test pending

- **anomaly_mlp / weather_cnn / weather_mlp** için post-STAI-FIX BENCHMARK
  re-run (~10 dk). Pre-fix cycle değişimi ~3% mertebesinde, latency
  tartışmasız ama accuracy yeniden ölçülmeli.
- **KWS_Ses TC-ResNet** için STAI scratch fix sonrası 6/6 PASS umuluyor — denenmedi.

### 12.4 Donanım PENDING

- **KWS_Basinc_N6 BME280 IRL test** — donanım iki I2C bus'ta bulunamadı.
  Kullanıcı tarafında pin/jumper/CSB/SDO/pull-up debug devam ediyor.
- **KWS_Deploy_N6 MPU6050 IRL test** — kullanıcı sensor henüz bağlamadı.
  Sensör bağlandığında USB tak-çıkar yeterli (dual-bus scan otomatik).

### 12.5 Atonn fix beklemede (STOP kararı) {`STOP`}

- **N6 NPU yolu DURDURULDU** (2026-05-30) — atonn v1.1.3-262 ST tarafı
  compile bug bekleniyor.
- Atonn fix sürümü çıkınca yeniden başlama planı: STEdgeAI yeni sürüm release
  notes → tek model (anomaly_cnn) yeniden generate → APP_MODE_TEST 20 vec ×
  Python ref byte-byte → uyum varsa diğer projeler.

### 12.6 Performans iyileştirme adayları

- DSCNN NPU 800 MHz hang root cause araştırılmadı: CACHEAXI/AXIRAM4 timing
  margin? VOS ayarı? NPU clock 600 MHz/700 MHz intermediate dene.
- KWS_Ses_N6 mel preprocess pipeline ayrı ölçülmedi (bench statik vector
  kullanıyor). N6 vs H7 preproc karşılaştırması için MFCC dahil ölçüm gerek.
- M55 Helium SIMD ile kendi CMSIS-NN kernels yazılırsa CPU SW 7× yavaşlık
  azaltılabilir (research).

### 12.7 Demo/rapor için hazır framing

- "Tek satır: N6 NPU latency rakamları H7 CPU'ya göre 1.2-19.9× hızlı, accuracy
  iddiası 'STM32N6 NPU compute path sağlıklı, atonn compiler v1.1.3-262 ATONN
  class permutation bug fix sürümü beklemede; CPU SW workaround mevcut'
  şeklinde çerçevelenir."
- "DS-CNN H7 61.2 ms vs N6 NPU 3.08 ms (20× speedup) NPU avantajının en
  belirgin gösterimi" — dergi vurgusu.

---

## Bölüm 13 — Session Index (Kronolojik)

JSONL parse sonuçları (`_tmp_session_summaries.json` üretildi).

### S03A — `2a1a30fd-0c7c-4e80-9acc-772c7ccfc757.jsonl` (2026-05-03, 0.69 MB, 163 satır)

**İlk user mesajı:** *"Selam kral. stm32 projelerimde kws_basinc_h7 deploy ve
ses olmak üzere 3 sensör için 3 projem var ve hepsinin kendi içinde projeleri
yaptım. hepsinin benchmarkını aldım. hepsini bir yere topla ve isimlerini ona
göre değiştir."*

**Tool counts:** Bash: 8, Read: 22, PowerShell: 3, Edit: 6

**Önemli olaylar:**
- H7 model adı tutarsızlık tespit (`_direct` suffix eksik): *"İki hata buldum. Şimdi `anomaly_mlp_int8` için doğru RAM değerini kaynağından doğruluyorum."*
- `benchmark_basinc_h7_h723zg.csv` + `benchmark_ses_kws_h7_h723zg.csv` + `benchmark_deploy_imu_h723zg.csv` normalize
- Çıktı: `BenchmarkOzet/` klasörü + NOTLAR.txt + benchmark_MASTER.csv (ilk versiyon)

### S03B — `c1094e51-d4ce-4d7d-86ee-da58a188e430.jsonl` (2026-05-03 → 05-09, 5.75 MB, 1729 satır)

**İlk user mesajı:** *"KWS_Basinc_H7 KWS_Deploy KWS_Ses_H7 klasörleri altında
yapmış olduğum 3 tane h7 kartı için projelerim var. her birine ait mdler var.
orada projeyi anlatıyor. projeleri iyice incele ve ne olduğunu iyi öğren."*
(devamında H7 proje analizi + N6 CubeMX setup adımları)

**Tool counts:** Agent: 9, Glob: 11, Read: 47, Bash: 75, PowerShell: 9, Grep: 6, Edit: 57

**Önemli olaylar:**
- H7 vs N6 mimari karşılaştırma tablosu: *"CPU Cortex-M7 550 MHz vs M55 600 MHz + Helium SIMD, NPU Yok vs Neural-ART 600 GOPS, İç Flash 1 MB var vs YOK, SRAM ~1 MB vs 4.2 MB"*
- DS-CNN N6 X-CUBE-AI 10.2.0 generate fail: *"_lower_Conv: Assertion 'hw_ptr != nullptr' failed."* → `hw_ptr = nullptr olması demek → o Conv tipi için NPU'da donanım implementasyonu yok`
- CubeMX SAI1 + INMP441 pin setup adımları (PA3/PG1/PG2 AF6, Audio Frequency 32000 Hz, Number of Slots 2, FIFOThreshold 1/2 Full)
- HPDMA1 channel 0 setup (Circular ✓, SAI1_B ✓, Peripheral To Memory ✓, Source Word ✓, Dest Increment + Word ✓)

### S09A — `caecd6ea-6794-486f-b5bd-7af06e95a023.jsonl` (2026-05-09, 0.15 MB, 106 satır)

**İlk user mesajı:** *"KWS Deploy KWS Basinc h7 ve KWS Ses H7 klasörlerini
tek bir repoda toplayalım gitignorelar varsa onları yap.
https://github.com/muhammetaliseker/stm32mukemmelproje buraya da pushla
hepsini."*

**Tool counts:** Bash: 23, Read: 1, TodoWrite: 4

**Önemli:** stm32mukemmelproje repo'ya 3 H7 projesinin push'u.

### S09B — `aae36c99-0a5f-4d7a-a36c-61974fb4c496.jsonl` (2026-05-09 → 05-23, 20.75 MB, 4748 satır — EN BÜYÜK)

**İlk user mesajı:** *"KWS_Ses_H7 , stm32 h7 kartı ile gayet başarılı bir
projem var. aynısını dergi raporu için n6 için yapıyorum yine aynı modeller.
NonSecuredan kesin çalıştırmak istiyorum. haberleşmek için vs vs birkaç
şeyler hazırladım"*

**Tool counts:** Bash: 241, Read: 163, ToolSearch: 4, TodoWrite: 79, Grep: 74, Edit: 242, Agent: 3, AskUserQuestion: 12, WebSearch: 12, WebFetch: 28

**Önemli olaylar (kronolojik):**
- 2026-05-09 13:36 — MSP DMA SrcDataWidth bug fix
- 2026-05-09 13:43 — *"`network.c` yalnız compile ediliyor ama `ll_aton_runtime.c`, `npu_cache.c` vb. middleware C dosyaları derlemeye girmiyor. Reference projede `X-CUBE-AI/App/` altında bunları include eden 1 satırlık `mw_*` redirector dosyaları vardı."* → TUZAK 2 fix
- 2026-05-09 13:51 — `HAL_Init()` içinde fault → TUZAK 7 (PRIMASK) izine girildi
- 2026-05-09 13:54 — *"sonsuza kadar uyur. İki şeyi aynı anda yapayım: (1) `__WFE`'yi"* → TUZAK 8 fix
- 2026-05-09 14:02 — *"SR=0x00050009 çözümü: bit 0 (OVRUDR=1): SAI overrun — FIFO dolup taşıyor; bit 3 (FREQ=1): FIFO veri istiyor; bits 16/18 (FLVL=5): FIFO neredeyse dolu. Yani mikrofon + SAI çalışıyor, ses geliyor, ama HPDMA1..."*
- 2026-05-09 14:03 — *"Reference projenin `AppliSecure/Core/Inc/stm32n6xx_hal_conf.h`'ında `HAL_RIF_MODULE_ENABLED` AÇIK"* → TUZAK 10
- 2026-05-09 14:05 — TUZAK 12 keşfi: *"USEF = User Setting Error → DMA controller konfigürasyonu reddetti"*
- 2026-05-09 14:14 — Polling fallback denemesi: *"Linked-list'i tamamen bırakıp plain `DMA_NORMAL` mode + `RxCpltCallback`'te yeniden start"* → TUZAK 6 fix
- 2026-05-23 11:36 — Secure-alias adres keşfi: *"adres `0x342e0000`. Bu secure-alias adres (N6'da `0x34xxxxxx` = Secure, `0x24xxxxxx` = NS). NS code'un secure-alias bölgesine memcpy yapması RISAF tarafından bl..."*
- 2026-05-23 11:42 — Reference (n6_ai_project) vs KWS_N6_FINAL karşılaştırma (per-inference Init+DeInit vs Reset_Network)
- 2026-05-23 11:44 — Cache fix planı: *"SCB_EnableICache + SCB_EnableDCache kaldır (memcpy hang ana şüphelisi — DCache 0x342e0000 cache-line fill'inde stall)"*
- 2026-05-23 12:06 — *"ÇOK BÜYÜK BULGU: Build artifact'inde `g_npu_step = ` literal'i sıfır kez geçiyor → STEP() makroları binary'ye girmedi → user'ın patch'lediği `Middlewares/ST/AI/Npu/ll_aton/ll_aton_runtime.c` derlenmiyor! Build başka bir kopya"*

### S23 — `d6312ed4-3d8b-4819-a9c3-e6f0e18d4987.jsonl` (2026-05-23 → 05-29, 12.25 MB, 3959 satır)

**İlk user mesajı:** *"STM32N6 NPU KWS — Fresh Window Continuation Prompt.
Bağlam: Proje: STM32N6 NUCLEO-N657X0-Q üzerinde Cortex-M55 @ 600 MHz, NPU +
INMP441 I2S MEMS mic ile TC-ResNet INT8 Keyword Spotting (yes/no/up/down/left/
right/on/off/stop/go/unknown/silence, 12 sınıf). TrustZone aktif, 3-binary
chain (FSBL + AppliSecure + AppliNonSecure). LRUN mode (kod AXISRAM'de
execute), BOOT0=0/BOOT1=1 (Dev Boot, FSBL bypassed..."*

**Tool counts:** Read: 261, Glob: 82, ToolSearch: 4, TodoWrite: 69, Bash: 93, Grep: 262, AskUserQuestion: 10, Edit: 144, Agent: 2, PowerShell: 7, WebSearch: 11, WebFetch: 16

**Önemli olaylar:**
- KWS_N6_FINAL EP2 fail diagnose (Aşama A → B → C)
- Cache fix (Bug 2: mcu_cache_clean_range + mcu_cache_invalidate_range)
- DURUM_RAPORU.md + NPU_INVESTIGATION_REPORT.md yazımı
- SAI Philips I2S FSOffset=BEFOREFIRSTBIT keşfi (TUZAK §SAI config)
- Karar: NPU yolu kapatıldı, CPU runtime'a geçiş planı

### S29A — `f865ea00-8352-4487-8593-7d84d5b1742a.jsonl` (2026-05-29, 4.06 MB, 1771 satır)

**İlk user mesajı:** *"Bir STM32N6 (NUCLEO-N657X0-Q, Cortex-M55) projesi
üzerinde deneysel bir araştırma yapacağız. Bu yeni bir session, sen ana
konuşmanın context'ini bilmiyorsun. Önce mevcut durumu özetleyeceğim, sonra
görevini. Asıl proje: KWS_N6_FINAL — STM32N6 + INMP441 mic + TC-ResNet INT8
KWS. Bring-up tamamlandı, NPU 19-epoch pipe..."*

**Tool counts:** ToolSearch: 2, TodoWrite: 25, Bash: 93, Read: 47, Grep: 10, AskUserQuestion: 9, PowerShell: 180, Edit: 29, WebSearch: 8, WebFetch: 10

**Önemli olaylar:**
- STEdgeAI 4.0.0 + atonn v1.1.3-262 ile TC-ResNet generate
- 14 epoch vs eski 19 epoch keşfi
- TZ chain mandatory bilgisi pekiştirme (`MEM/stm32n6_tz_mandatory.md`)
- CubeIDE workspace setup (`Temp\n6_tz_test_ws`)
- *"TC-ResNet STEdgeAI 4.0.0 ile generate edildi. Tüm epoch'lar PASS. Sonuçları inceleyeyim — özellikle epoch yapısı KWS_N6_FINAL'deki (atonn v1.1.1-14) 19-epoch yapıyla aynı mı."*
- CLI flash + UART pipeline keşfi (gdbserver `-k -e` flag, COM9 @ 209700 baud)
- Bench harness `kws_npu_bench()` baseline: *"TC-ResNet bench tamam: mean_cy=704519 (11.0ms@64MHz), std=74, accuracy=2/6."*

### S29B — `86050c9a-ed86-415a-b00c-8a2d86baa554.jsonl` (2026-05-29, 3.25 MB, 1533 satır)

**İlk user mesajı:** *"GENEL FELSEFE: Sen otonom çalışacaksın. Hata aldığında
DURMA, ANALIZ ET, DÜZELT, DEVAM ET. Kullanıcı geri dönmek istemiyor."*
(KWS_Ses_N6 4 build otonom hedefi)

**Tool counts:** Read: 68, Glob: 4, Bash: 149, TodoWrite: 21, Grep: 35, PowerShell: 100, Edit: 73

**Önemli olaylar:**
- 4 build hedefi: DNN, TC-ResNet, DS-CNN NPU + TC-ResNet CPU SW
- STEdgeAI generate komut: DNN, DSCNN, TC-ResNet (RAM-only mpool, AXISRAM5/4)
- raw_to_c_blob.py yazılması (weight blob C array converter)
- 4 build sıralı flash + UART capture
- *"DNN bench tamam: mean_cy=433389 (6.77 ms@64MHz), acc=0/6 (test vectors TC-ResNet'e özel — beklenen)."*
- TC-ResNet bench: 11.0 ms @ 64 MHz, accuracy 2/6 (Bug-A öncesi)
- NS-side PLL aktivasyon keşfi sonrası bench tekrar (PLL: 600/800 MHz):
  - DNN 733 µs, TC-ResNet 1423 µs, DS-CNN 3078 µs, CPU SW 20609 µs

### S29C — `aa8f6164-787b-4a3e-9623-d159c57fd90b.jsonl` (2026-05-29, 5.73 MB, 2620 satır)

**İlk user mesajı:** *"GENEL FELSEFE: Sen otonom çalışacaksın. Hata aldığında
DURMA, ANALIZ ET, DÜZELT, DEVAM ET. Sadece 4 build'in TAMAMI hazır olduğunda
+ UART'tan tüm CSV satırları doldurulduğunda + ana session'a hazır raporla."*
(KWS_BASINC_N6 hedefi)

**Tool counts:** Read: 65, Glob: 8, TodoWrite: 23, Bash: 353, WebFetch: 3, Grep: 20, WebSearch: 1, PowerShell: 33, Edit: 88, Monitor: 51, TaskOutput: 6, TaskStop: 16

**Önemli olaylar:**
- KWS_BASINC_N6_NPU robocopy klon (KWS_N6_TZ_TEST template)
- BME280 driver port (bme280.h, bme280.c, sensor_coeffs.h)
- 4 model stedgeai generate (anomaly_cnn/mlp, weather_cnn/mlp)
- I2C1 = PH9/PC1 AF4 keşfi
- TZ RIF I2C1 NSEC fix (AppliSecure)
- 4 model NPU bench: anomaly_cnn 712 µs, anomaly_mlp 376 µs, weather_cnn 1860 µs, weather_mlp 724 µs
- STAI scratch bug keşfi (anomaly_cnn 0/20 PASS, output sabit `[-128,127]`)
- DEEP_TEST script (20 sample × Python TFlite ref)
- STAI scratch FIX uygulandı → anomaly_cnn 13/20 PASS
- BME280 IRL test: I2C1 (PH9/PC1) + I2C2 (PB10/PB11) dual-bus scan → found=0 her ikisi
- STM32N6_STAI_INPUT_BUFFER_FIX.md yazımı

### S30A — `b3eacc5c-9323-4ef3-abf7-3110d86e5fd7.jsonl` (2026-05-29 → 05-30, 2.79 MB, 1057 satır)

**İlk user mesajı:** *"PROMPT_IMU_N6_AUTONOMOUS.md... Otonom 2 build hedefi
WISDM CNN1D + MLP. KWS_BASINC_N6 template'i klonla, MPU6050 driver port,
stedgeai generate, build/flash/bench."*

**Tool counts:** Read: 43, Bash: 70, TodoWrite: 15, Grep: 18, Glob: 3, PowerShell: 61, TaskOutput: 21, Edit: 32, TaskStop: 5, Agent: 3, WebFetch: 2, ScheduleWakeup: 2

**Önemli olaylar:**
- KWS_DEPLOY_N6_NPU robocopy klon (KWS_BASINC_N6_NPU template)
- MPU6050 driver port (mpu6050.h, mpu6050.c)
- sensor_coeffs.h WISDM StandardScaler + IN_SCALE/IN_ZP/OUT_SCALE/OUT_ZP
- 2 model stedgeai generate (wisdm_cnn1d, wisdm_mlp); LSTM SKIP
- STAI scratch fix iki model için identik adresler (input=0x34270210, output=0x34270200)
- verify_wisdm_vectors.py (Python TFlite ref)
- 6 vector × 2 model NPU test: 0/6 PASS (ATONN class permutation pattern doğrulandı)
- KWS_DEPLOY_N6_CPU klon (CPU SW workaround): stedgeai --st-neural-art FLAG'siz generate
- CPU SW build pipeline (`-DHAVE_NETWORK_INFO`, stai_runtime_init skip, network_data.c add)
- WISDM CNN1D 6/6 PASS, MLP 6/6 PASS (byte-byte Python ref birebir)
- CPU SW latency: CNN1D 117.5 ms (NPU 51× hızlı), MLP 5.0 ms (NPU 3.8× hızlı)
- Final rapor (KWS_DEPLOY_N6_NPU_FINAL_RAPOR.md) §13 CPU SW Workaround eklendi
- N6_PROJECT_STOP.md yazımı (atonn fix beklemede)

### c10b90f6 — `c10b90f6-64e9-41eb-937f-f091a6318c12.jsonl` (2026-05-29, 0.83 MB, 140 satır)

**İlk user mesajı:** *"verdiğim döküman h7 değil, genel dergi dökümanı.
sadece h7 yaptığımız için h7 içeriyordu. şimdi de n6 bitti onu eklicez."*
(BU SESSION — N6_BITIRME_RAPORU_HAM.md yazımı)

**Tool counts:** Bash: 7, Read: 38, TodoWrite: 2, Glob: 2

**Önemli olay:** Tüm 9 oturum + memory + workspace MD + CSV materyali bu raporda toplandı.

---

## Bölüm 14 — Ek: CSV Master Tam İçerik {`CSV_MASTER`}

Aşağıdaki, BenchmarkOzet/benchmark_MASTER.csv'nin tam içeriği (header dahil 25 satır):

```csv
proje,sensor_tipi,model,dataset,arch,board,n,infer_mean_us,infer_std_us,infer_min_us,infer_max_us,preproc_mean_us,preproc_std_us,deployed,irl_test,notlar
KWS_Basinc_H7,Basinc/Anomali,anomaly_cnn_int8,IoTTelemetry,CNN,STM32H723ZG,20,134.00,3.91,133,151,0.00,0.00,YES,-,
KWS_Basinc_H7,Basinc/Anomali,anomaly_mlp_int8,IoTTelemetry,MLP,STM32H723ZG,20,20.00,1.34,20,26,0.00,0.00,YES,-,
KWS_Basinc_H7,Hava/Siniflandirma,weather_cnn_int8,WeatherType,CNN,STM32H723ZG,20,481.00,5.67,480,506,0.00,0.00,YES,-,
KWS_Basinc_H7,Hava/Siniflandirma,weather_mlp_int8,WeatherType,MLP,STM32H723ZG,20,54.00,3.14,54,68,0.00,0.00,YES,-,
KWS_Basinc_N6,Basinc/Anomali,anomaly_cnn_int8,IoTTelemetry,CNN,STM32N657X0,20,712,0,712,712,0,0,YES,SYNTH,NPU init overhead dominant - tiny model (7.3KB weights 15K MACC). H7 CPU 134us = N6 5.3x yavas. NS PLL aktif CPU 600/NPU 800 MHz. mean_cy=427406 std=88. ACC YENIDEN: STAI scratch addr FIX sonrasi 13/20 dogru argmax (pre-fix 0/20). Kalan 7/20 ATONN class permutation bug. IKI BUG: (1) STAI scratch FIX edildi; (2) atonn v1.1.3-262 ST gercek bug. IRL=SYNTH: 2dk loop calisti (60 iter 120s) ama BME280 hardware iki ayri bus tarama (I2C1 PH9/PC1 + I2C2 PB10/PB11) found=0.
KWS_Basinc_N6,Basinc/Anomali,anomaly_mlp_int8,IoTTelemetry,MLP,STM32N657X0,20,376,0,375,376,0,0,YES,SYNTH,NPU init overhead dominant - tiny model (3KB weights 11K MACC). H7 CPU 20us = N6 19x yavas. mean_cy=225609 std=83. ACC: pre-fix [127,-128] inverted sabit; post-STAI-fix accuracy yeniden olculmedi. IRL=SYNTH.
KWS_Basinc_N6,Hava/Siniflandirma,weather_cnn_int8,WeatherType,CNN,STM32N657X0,20,1860,0,1860,1860,0,0,YES,SYNTH,NPU init overhead dominant - small model (28KB weights 60K MACC). H7 CPU 481us = N6 3.9x yavas. mean_cy=1116290 std=69. ACC: pre-fix Cloudy match Python (sentetik vec0 icin tesaduf). 4-class model'lerde ATONN permutasyon TC-ResNet/anomaly kadar siddetli gozlenmedi. IRL=SYNTH.
KWS_Basinc_N6,Hava/Siniflandirma,weather_mlp_int8,WeatherType,MLP,STM32N657X0,20,724,0,724,724,0,0,YES,SYNTH,NPU init overhead dominant - tiny model (12KB weights 11K MACC). H7 CPU 54us = N6 13x yavas. mean_cy=434646 std=84. ACC: pre-fix Cloudy match weather_cnn ile ayni co-incidence. IRL=SYNTH.
KWS_Ses_H7,Ses/KWS,kws_dnn_direct_int8,SpeechCommandsV2,DNN,STM32H723ZG,20,885.43,1.72,882,887,35388.92,5.64,YES,-,
KWS_Ses_H7,Ses/KWS,kws_tcresnet_direct_int8,SpeechCommandsV2,TC-ResNet,STM32H723ZG,20,2729.57,4.36,2722,2742,35367.53,8.35,YES,-,
KWS_Ses_H7,Ses/KWS,kws_dscnn_direct_int8,SpeechCommandsV2,DS-CNN,STM32H723ZG,20,61193.28,14.24,61157,61213,35402.02,8.61,YES,-,
KWS_Ses_N6,Ses/KWS,kws_dnn_direct_int8,SpeechCommandsV2,DNN,STM32N657X0,20,732.83,0.12,732.68,733.04,-,-,YES,-,NPU AXISRAM5 weights+AXISRAM4 acts (Bug-1 fix). STEdgeAI 4.0.0 atonn v1.1.3-262 noextmem mpool. CPU 600 MHz/NPU 800 MHz (NS-side PLL aktif). mean_cy=439695 @ 600 MHz. ACCURACY=N/A (model-specific test vectors pending). H7 CPU 885 us vs N6 NPU 733 us = N6 1.21x hizli.
KWS_Ses_N6,Ses/KWS,kws_tcresnet_direct_int8,SpeechCommandsV2,TC-ResNet,STM32N657X0,20,1426.39,0.15,1426.04,1426.68,-,-,YES,-,NPU AXISRAM6 weights+Bug-1 fix. STEdgeAI 4.0.0 atonn v1.1.3-262 allmems-O3. CPU 600 MHz/NPU 800 MHz. mean_cy=855836. ACCURACY=2/6 (T1+T4 sabit pattern denk dustu). Scratch fix denendi: NPU input gerceken gorur+output input-reactive olur AMA class index permutasyonu rastgele -> 1/6 (T0/TRANSPOSE Python ile birebir [127,-128x11], digerleri scrambled). 4 tweak (TRANSPOSE, DSB, wide flush, NPU 400 MHz) hepsi BIT-EXACT ayni -> STEdgeAI 4.0.0 atonn TC-ResNet compile bug KESIN. ST bug raporu: ST_BUG_REPORT_TCRESNET_NPU_PERMUTATION.md. H7 CPU 2730 us vs N6 NPU 1426 us = N6 1.91x hizli (latency tartismasiz, accuracy bug ST tarafinda).
KWS_Ses_N6,Ses/KWS,kws_dscnn_direct_int8,SpeechCommandsV2,DS-CNN,STM32N657X0,20,3077.87,0.11,3077.64,3078.04,-,-,YES,-,NPU AXISRAM5 weights (32KB)+AXISRAM4 acts (319KB Bug-1 fix). STEdgeAI 4.0.0 atonn v1.1.3-262 noextmem mpool. 16 epoch (15HW+1SW Softmax). CPU 600 MHz/NPU 400 MHz (NPU 800 MHz DSCNN'de hang yapti, IC11 div=6 fix). mean_cy=1846723. ACCURACY=N/A. H7 61193 us vs N6 NPU 3078 us = N6 19.9x hizli (en carpici sonuc).
KWS_Ses_N6_CPU,Ses/KWS,kws_tcresnet_direct_int8,SpeechCommandsV2,TC-ResNet,STM32N657X0,20,20609.38,0.46,20608.56,20610.13,-,-,YES,-,CPU SW runtime (STAI 4.0.0 lite_operators no --st-neural-art). 7KB activations + 25.7KB weights .rodata. CPU 600 MHz (NPU 800 MHz acik, kullanilmiyor). mean_cy=12365630. ACCURACY=6/6 PASS (Python TFlite bit-exact). H7 CPU 2730 us vs N6 CPU SW 20609 us = N6 7.55x daha yavas (M55 lite_ops M7'den az optimize). IRL test mode: PuTTY interaktif (mic+inference+UART label).
KWS_Deploy,Hareket/IMU,wisdm_cnn1d_int8,WISDM,CNN1D,STM32H723ZG,10,15873.60,11.58,15859,15891,0.80,0.017,YES,YES,IRL test gercek MPU6050 ile yapildi. Oturma/Ayakta/Yazma sakin siniflar dogru. Hareket varken Yurume/Kosma/Merdiven tetikleniyor.
KWS_Deploy,Hareket/IMU,wisdm_mlp_int8,WISDM,MLP,STM32H723ZG,10,693.06,0.28,692.45,693.37,0.80,0.013,YES,NO,Inference 23x daha hizli CNN1D'ye gore. Std 0.28us = %0.04 jitter (extreme deterministik). OOD davranisi normal.
KWS_Deploy,Hareket/IMU,wisdm_lstm_int8,WISDM,LSTM,STM32H723ZG,-,-,-,-,-,-,-,SKIP,-,X-CUBE-AI ile derleme hatasi - atlanadi
KWS_Deploy,Hareket/IMU,ucihar_cnn1d_int8,UCI-HAR,CNN1D,STM32H723ZG,-,-,-,-,-,-,-,SKIP,-,561 pre-computed feature kullanıyor - firmware'de real-time extraction impractical
KWS_Deploy,Hareket/IMU,ucihar_mlp_int8,UCI-HAR,MLP,STM32H723ZG,-,-,-,-,-,-,-,SKIP,-,561 pre-computed feature kullanıyor - firmware'de real-time extraction impractical
KWS_Deploy,Hareket/IMU,ucihar_lstm_int8,UCI-HAR,LSTM,STM32H723ZG,-,-,-,-,-,-,-,SKIP,-,X-CUBE-AI ile derleme hatasi - atlanadi
KWS_Deploy_N6,Hareket/IMU,wisdm_cnn1d_int8,WISDM,CNN1D,STM32N657X0,20,2308,0,2307,2308,0,0,YES,PENDING,NPU AXISRAM5 weights (58KB) + Bug-1 STAI scratch fix (NPU_REAL_IN_ADDR=0x34270210). STEdgeAI 4.0.0 atonn v1.1.3-262 n6-noextmem mpool. CPU 600 MHz/NPU 800 MHz (NS-side PLL fix). mean_cy=1384896 std=451. ACCURACY=0/6 NPU vs Python TFlite ref (sentetik 6 vec) -- ATONN CLASS PERMUTATION BUG. H7 CPU 15874 us vs N6 NPU 2308 us = N6 6.88x hizli. IRL test: MPU6050 sensor henuz baglanmadi.
KWS_Deploy_N6,Hareket/IMU,wisdm_mlp_int8,WISDM,MLP,STM32N657X0,20,1305,0,1305,1305,0,0,YES,PENDING,NPU AXISRAM5 weights (193KB) + Bug-1 STAI scratch fix. mean_cy=783240 std=76. ACCURACY=0/6 NPU vs Python TFlite ref -- ATONN CLASS PERMUTATION BUG (CNN1D ile birebir ayni pattern). H7 CPU 693 us vs N6 NPU 1305 us = N6 1.88x YAVAS (tiny MLP NPU init+cache+flush overhead inference compute'tan buyuk). IRL: PENDING.
KWS_Deploy_N6,Hareket/IMU,wisdm_lstm_int8,WISDM,LSTM,STM32N657X0,-,-,-,-,-,-,-,SKIP,-,X-CUBE-AI 10.2 H7'de fail oldu - atonn v1.1.3'te denenmedi (zaman kisiti)
```

### 14.1 Bringup ortak H7 referans CSV'leri

**KWS_Basinc_H7/benchmark_basinc_h7_h723zg.csv:**
```csv
model,dataset,arch,board,n,infer_mean_us,infer_std_us,infer_min_us,infer_max_us,preproc_mean_us,preproc_std_us
anomaly_cnn_int8,IoTTelemetry,CNN,STM32H723ZG,20,134.00,3.91,133,151,0.00,0.00
anomaly_mlp_int8,IoTTelemetry,MLP,STM32H723ZG,20,20.00,1.34,20,26,0.00,0.00
weather_cnn_int8,WeatherType,CNN,STM32H723ZG,20,481.00,5.67,480,506,0.00,0.00
weather_mlp_int8,WeatherType,MLP,STM32H723ZG,20,54.00,3.14,54,68,0.00,0.00
```

**KWS_Ses_H7/benchmark_ses_kws_h7_h723zg.csv:**
```csv
model,dataset,arch,board,n,infer_mean_us,infer_std_us,infer_min_us,infer_max_us,preproc_mean_us,preproc_std_us
kws_dnn_direct_int8,SpeechCommandsV2,DNN,STM32H723ZG,20,885.43,1.72,882,887,35388.92,5.64
kws_tcresnet_direct_int8,SpeechCommandsV2,TC-ResNet,STM32H723ZG,20,2729.57,4.36,2722,2742,35367.53,8.35
kws_dscnn_direct_int8,SpeechCommandsV2,DS-CNN,STM32H723ZG,20,61193.28,14.24,61157,61213,35402.02,8.61
```

**KWS_Deploy/benchmark_deploy_imu_h723zg.csv:**
```csv
model,dataset,arch,deployed,inference_n,inference_mean_us,inference_std_us,inference_min_us,inference_max_us,preprocess_mean_us,preprocess_std_us,irl_test_done,best_acc_in_dataset,notes
wisdm_cnn1d_int8,WISDM,CNN1D,YES,10,15873.6,11.58,15859,15891,0.80,0.017,YES,YES,IRL test gercek MPU6050 ile yapildi.
wisdm_mlp_int8,WISDM,MLP,YES,10,693.06,0.28,692.45,693.37,0.80,0.013,NO,NO,Inference 23x daha hizli (CNN1D'ye gore).
wisdm_lstm_int8,WISDM,LSTM,SKIP,,,,,,,,,,EN SONA - LSTM modelleri X-CUBE-AI ile derlemede hata veriyor
ucihar_cnn1d_int8,UCI-HAR,CNN1D,SKIP,,,,,,,,,,UCI-HAR 561 pre-computed feature kullanıyor.
ucihar_mlp_int8,UCI-HAR,MLP,SKIP,,,,,,,,,,UCI-HAR 561 pre-computed feature kullanıyor.
ucihar_lstm_int8,UCI-HAR,LSTM,SKIP,,,,,,,,,,EN SONA - LSTM modelleri X-CUBE-AI ile derlemede hata veriyor
```

### 14.2 BenchmarkOzet NOTLAR.txt tam içerik

```
==============================================================
STM32 TinyML Benchmark Ozeti - BenchmarkOzet Klasoru
Olusturma tarihi: 2026-05-03
Toolchain: ST Edge AI Core v2.2.0 / X-CUBE-AI 10.2.0
==============================================================

3 projenin benchmark verileri normalize edilerek bir araya getirilmistir:
  1. KWS_Basinc_H7   -> Basinc / IoT Anomali / Hava Siniflandirma
  2. KWS_Ses_H7      -> Ses / Keyword Spotting (KWS)
  3. KWS_Deploy      -> Hareket / IMU (MPU6050, WISDM dataset)

Hedef kart: STM32H723ZG (Cortex-M7, 550 MHz)

SKIP SEBEPLERI:
  wisdm_lstm_int8 / ucihar_lstm_int8:
    X-CUBE-AI 10.2.0, LSTM katmanlarini derlerken hata veriyor.

  ucihar_cnn1d_int8 / ucihar_mlp_int8:
    UCI-HAR 561 adet pre-computed feature kullaniyor (FFT, mean, std vs.).
    Bu feature extraction'i firmware'de real-time yapmak impractical.

HIZLI KARSILASTIRMA:
En hizli inference (deployed):
  anomaly_mlp_int8  ->    20 us  (Basinc/IoT)
  wisdm_mlp_int8    ->   693 us  (IMU/Hareket)
  kws_dnn_int8      ->   885 us  (Ses/KWS, preproc haric)

En agir inference (deployed):
  kws_dscnn_int8    -> 61,193 us (Ses/KWS)
  wisdm_cnn1d_int8  -> 15,874 us (IMU/Hareket)

Preproc maliyeti (ses projesinde kritik):
  MFCC ~35.4 ms -> inference'dan 40x daha uzun (DNN icin)
  IMU projesinde preproc ihmal edilebilir (~0.8 us)
```

---

## Rapor Sonu

Bu rapor 14 ana bölümden oluşur; toplam içerik 14 workspace MD + 18 memory
dosyası + 6 CSV + 9 JSONL session parse'ından derlendi.

**Kaynak materyal index (kısaltma ↔ tam yol):**

```
KWSN6F/   = d:/kodlama/Stm32Workplace/KWS_N6_FINAL/
NS_TUZ    = d:/kodlama/Stm32Workplace/STM32N6_NS_TUZAKLAR.md
DMA_DIA   = d:/kodlama/Stm32Workplace/STM32N6_DMA_DIAGNOSE_REPORT.md
PORT      = d:/kodlama/Stm32Workplace/PORT_REPORT.md
STAI_FIX  = d:/kodlama/Stm32Workplace/STM32N6_STAI_INPUT_BUFFER_FIX.md
INV       = d:/kodlama/Stm32Workplace/KWS_N6_FINAL/docs/NPU_INVESTIGATION_REPORT.md
DURUM     = d:/kodlama/Stm32Workplace/KWS_N6_FINAL/DURUM_RAPORU.md
N6EXP/    = d:/kodlama/Stm32Workplace/N6_EXPERIMENTAL_TEST/
SES_RAP   = N6EXP/KWS_SES_N6_FINAL_RAPOR.md
BAS_RAP   = N6EXP/KWS_BASINC_N6_FINAL_RAPOR.md
DEP_RAP   = KWSN6F/KWS_DEPLOY_N6_NPU_FINAL_RAPOR.md
ST_BUG    = N6EXP/ST_BUG_REPORT_TCRESNET_NPU_PERMUTATION.md
STOP      = d:/kodlama/Stm32Workplace/N6_PROJECT_STOP.md
MEM/      = C:/Users/muham/.claude/projects/d--kodlama-Stm32Workplace/memory/
CSV_MASTER= d:/kodlama/Stm32Workplace/BenchmarkOzet/benchmark_MASTER.csv
```

**Session ID ↔ JSONL eşleştirme:**

```
S03A = 2a1a30fd-0c7c-4e80-9acc-772c7ccfc757
S03B = c1094e51-d4ce-4d7d-86ee-da58a188e430
S09A = caecd6ea-6794-486f-b5bd-7af06e95a023
S09B = aae36c99-0a5f-4d7a-a36c-61974fb4c496
S23  = d6312ed4-3d8b-4819-a9c3-e6f0e18d4987
S29A = f865ea00-8352-4487-8593-7d84d5b1742a
S29B = 86050c9a-ed86-415a-b00c-8a2d86baa554
S29C = aa8f6164-787b-4a3e-9623-d159c57fd90b
S30A = b3eacc5c-9323-4ef3-abf7-3110d86e5fd7
this = c10b90f6-64e9-41eb-937f-f091a6318c12 (bu rapor yazıldığı oturum)
```

Tüm JSONL'ler: `C:/Users/muham/.claude/projects/d--kodlama-Stm32Workplace/*.jsonl`


