# STM32N6 NonSecure Bring-up Tuzakları (KWS_OLARTIKSES_N6)

Tarih: 2026-05-09
Bağlam: H7 üzerinde çalışan KWS_Ses_H7 (DS-CNN, ses komutu) projesini N6 (NUCLEO-N657X0-Q) üzerinde **NonSecure context**'ten çalıştırmak. Mic: INMP441 (I2S/SAI master RX), NPU üzerinde TC-ResNet INT8 modeli, X-CUBE-AI 10.2.0 (LL_ATON runtime).

**Bir daha aynı tuzaklara girmemek için sırayla yaşadıklarımız.**

---

## Çalışan nihai mimari

- **FSBL → AppliSecure → AppliNonSecure** (CubeMX SecureNSecure context)
- **AppliSecure**:
  - `SystemInit` → `TZ_SAU_Setup` (NVIC ITNS dahil) → S+NS CPACR'da CP10/CP11 full access
  - `MX_HPDMA1_Init` (clock enable Secure'dan)
  - `SystemIsolation_Config` (RIF: SAI/UART pinleri NSEC|NPRIV)
  - `HAL_SuspendTick` → `NonSecure_Init` → NS'a sıçra
- **AppliNonSecure**:
  - PRIMASK/FAULTMASK/BASEPRI temizle + `__enable_irq()`
  - SCB->CPACR FPU access (yedeklilik)
  - `MX_HPDMA1_Init` (NS clock enable + NVIC enable)
  - `MX_LPUART1_UART_Init`, `MX_SAI1_Init`, `MX_CACHEAXI_Init`
  - NPU runtime init (AXISRAM2-6 + NPU CLK + reset + cache + `LL_ATON_RT_RuntimeInit`)
  - SAI DMA **plain mode + ping-pong** (linked-list **kullanma**)
  - Inference **active polling** (WFE **kullanma**)

---

## TUZAK 1 — `__NON_CACHEABLE` linker'da boşa düşüyor

**Belirti:** `__attribute__((section(".noncacheable")))` ile tanımladığın buffer aslında `.bss`'e düşüyor (linker'da o section toplanmıyor); DMA cache'lenmiş bellek üzerinden çalışmaya çalışıyor.

**Sebep:** CubeMX'in ürettiği `STM32N657X0HXQ_LRUN.ld` script'i sadece `noncacheable_buffer` adındaki INPUT section'ı topluyor, ama `stm32n6xx_hal_def.h`'daki `__NON_CACHEABLE` macro'su `.noncacheable` adına kullanıyor.

**Çözüm:** [STM32N657X0HXQ_LRUN.ld](KWS_OLARTIKSES_N6/AppliNonSecure/STM32N657X0HXQ_LRUN.ld) dosyasında `.noncacheable` çıktı bölümüne ek INPUT pattern ekle:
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

---

## TUZAK 2 — X-CUBE-AI sadece `network.c` üretiyor, middleware boşta

**Belirti:** Build'de `LL_ATON_RT_Init_Network`, `npu_cache_init`, `LL_ATON_RT_RunEpochBlock` vb. **undefined reference** linker hataları.

**Sebep:** CubeMX'te X-CUBE-AI eklerken **"Application: Application Template"** seçilmemişse `app_x-cube-ai.c/h` ve `mw_*.c` redirector dosyaları üretilmiyor. Sadece `network.c` ve `network.h` geliyor.

**Çözüm:** [n6_ai_project/AppliNonSecure/X-CUBE-AI/App/](n6_ai_project/AppliNonSecure/X-CUBE-AI/App/) altındaki 17 adet `mw_*.c` redirector dosyasını kopyala. Her biri tek satırlık `#include "../../../Middlewares/ST/AI/Npu/.../*.c"` içeriyor — middleware C dosyalarını projenin compile listesine sokuyor.

İdeal: CubeMX'te X-CUBE-AI altında **Application Template** seçip regenerate et.

---

## TUZAK 3 — `.cproject` source path'lerinde X-CUBE-AI yok

**Belirti:** `mw_*.c` ve `network.c` dosyaları diskte var ama derlemeye girmiyor; aynı undefined reference hataları.

**Sebep:** CubeMX `.cproject`'in `<sourceEntries>` bloğuna sadece `Core`, `Middlewares`, `Drivers` ekliyor. `X-CUBE-AI` klasörü compile edilmiyor.

**Çözüm:** [.cproject](KWS_OLARTIKSES_N6/AppliNonSecure/.cproject) içindeki **iki** `<sourceEntries>` bloğuna (Debug + Release) ekle:
```xml
<entry flags="VALUE_WORKSPACE_PATH|RESOLVED" kind="sourcePath" name="X-CUBE-AI"/>
```
Sonra **proje Close → Open** (IDE'nin değişikliği okuması için).

---

## TUZAK 4 — HAL'in `DMA_NodeConfTypeDef::SrcSecure/DestSecure` alanları yok

**Belirti:** Build'de `'DMA_NodeConfTypeDef' has no member named 'SrcSecure'`.

**Sebep:** Eski reference projede vardı, güncel STM32N6 HAL'inden kaldırılmış. RIF üzerinden DMA channel security'si konfigüre ediliyor.

**Çözüm:** [stm32n6xx_hal_msp.c](KWS_OLARTIKSES_N6/AppliNonSecure/Core/Src/stm32n6xx_hal_msp.c)'den `NodeConfig.SrcSecure` ve `NodeConfig.DestSecure` satırlarını sil.

---

## TUZAK 5 — SAI MSP'de `DMA_SRC_DATAWIDTH_BYTE` (CubeMX bug)

**Belirti:** SAI 24-bit slot (32-bit kapsayıcı) okurken DMA hiç çalışmaz veya hatalı veri.

**Sebep:** CubeMX `DataSize=SAI_DATASIZE_24` için DMA SrcDataWidth'i `BYTE` üretiyor. SAI DR register'ı 32-bit; 4 ayrı byte fetch hem yanlış hem RXNE flag'iyle uyumsuz.

**Çözüm:** [stm32n6xx_hal_msp.c](KWS_OLARTIKSES_N6/AppliNonSecure/Core/Src/stm32n6xx_hal_msp.c)'de:
```c
NodeConfig.Init.SrcDataWidth = DMA_SRC_DATAWIDTH_WORD;  // BYTE değil!
NodeConfig.Init.DestDataWidth = DMA_DEST_DATAWIDTH_WORD;
```

---

## TUZAK 6 — HPDMA Linked-list circular USEF atıyor (büyük tuzak)

**Belirti:** `HAL_SAI_Receive_DMA` HAL_OK döner; SAI mikrofon verisi alır (FIFO doluyor, `SAI_SR=0x00050009`'da OVRUDR=1); ama DMA hiç transfer yapmaz. `cb=0`, `DMA_CCR.EN=0`, `DMA_CSR=0x00001001` (IDLEF + USEF=User Setting Error).

**Sebep:** N6 HPDMA'nın **linked-list circular** modu (`DMA_LINKEDLIST_CIRCULAR`) bu HAL revizyonunda silently USEF atıyor. CubeMX, plain DMA'da circular desteği olmadığı için linked-list üretiyor — ama linked-list start sırasında channel "user setting error" diyerek başlamıyor.

**Çözüm:** Linked-list'i tamamen bırak, **plain DMA + RxCpltCallback'te restart** (ping-pong) kullan. [stm32n6xx_hal_msp.c](KWS_OLARTIKSES_N6/AppliNonSecure/Core/Src/stm32n6xx_hal_msp.c) içinde tüm `HAL_DMAEx_List_*` çağrılarını sil; yerine:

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
    HAL_SAI_Receive_DMA(hsai, (uint8_t *)other, PCM_HALF_INT32);  // hızla restart
    if (just_filled == pcm_buf_a) buf_a_ready = 1;
    else                          buf_b_ready = 1;
}
```

**Not:** Restart penceresi ~125 µs (SAI FIFO 8×32-bit = 32B / 256KB/s). HAL_SAI_Receive_DMA bu sürede tamamlanır.

---

## TUZAK 7 — NS context'te PRIMASK set kalıyor → tüm IRQ'lar maskeli (en sinsi)

**Belirti:** DMA transfer aslında tamamlanıyor (CSR.TCF=1), NVIC ISER bit set, ISPR bit set (pending), ITNS NS olarak ayarlı — **ama IRQ handler hiç çağrılmıyor**. `cb=0` sürer durur.

**Sebep:** AppliSecure'dan AppliNonSecure'a sıçrarken (`HAL_SuspendTick`, `NonSecure_Init` veya FPU init sırasında) **PRIMASK NS tarafında set kalıyor**. CPU bütün maskelenebilir IRQ'ları görmezden geliyor.

**Çözüm:** [main.c](KWS_OLARTIKSES_N6/AppliNonSecure/Core/Src/main.c)'de `main()`'in en başında — HAL_Init'ten ÖNCE — mask'leri temizle:

```c
SCB->CPACR |= ((3UL << 20U) | (3UL << 22U));  // FPU
__DSB(); __ISB();
__set_PRIMASK(0);
__set_FAULTMASK(0);
__set_BASEPRI(0);
__enable_irq();
```

**Bunu unutmak = ölü kilit**: kod "çalışıyor" görünür (loop dönüyor, UART basıyor) ama hiçbir IRQ-tabanlı işlev (DMA callback, SysTick, peripheral IRQ) tetiklenmez.

**Teşhis ipucu:** `__get_PRIMASK()`/`__get_FAULTMASK()`/`__get_BASEPRI()` değerlerini UART'a bas. Sıfır olmayanlar suçlu.

---

## TUZAK 8 — `LL_ATON_RT_WFE` polling'i sonsuz uykuya geçiyor

**Belirti:** İlk inference'a girer, asla geri dönmez. CPU `__WFE` üzerinde uyur, NPU bitse bile uyanmaz.

**Sebep:** `LL_ATON_RT_MODE=LL_ATON_RT_ASYNC` modu NPU IRQ'ları üzerinden CPU'yu uyandırır. NPU IRQ'ları (NPU0-3, CDNRA vb.) NS NVIC'te enable değilse veya partition'da S olarak işaretliyse `__WFE` cevapsız kalır.

**Çözüm:** Inference'da `__WFE` çağrısını **at**, aktif polling kullan:
```c
do {
    ret = LL_ATON_RT_RunEpochBlock(&NN_Instance_Default);
    /* if (ret == LL_ATON_RT_WFE) __WFE();  // KULLANMA — sonsuz uyku */
} while (ret != LL_ATON_RT_DONE);
```

TC-ResNet gibi küçük modellerde polling overhead minimal. Power optimizasyonu istenirse partition'da NPU IRQ'larını NS'a almak + NVIC enable etmek gerekir (denenmedi).

---

## TUZAK 9 — `LL_ATON_Get_User_Input_Buffer` NULL döner

**Belirti:** Reference n6_ai_project'in main.c'sindeki örnek kullanım `void *in_ptr = LL_ATON_Get_User_Input_Buffer(...); if (!in_ptr) return;` şeklinde. NULL döner ve sessizce inference atlanır.

**Sebep:** ST Edge AI compiler `--user-allocated-i-o` opsiyonuyla generate edilmediğinde network input/output buffer'ları kullanıcıya verilmez. `network.c` içinde `Get_User_Input_Buffer_Default` doğrudan `return NULL` yapar.

**Çözüm:** Network'ün dahili buffer adresini info table'dan al:
```c
const LL_Buffer_InfoTypeDef *in_info  = LL_ATON_Input_Buffers_Info(&NN_Instance_Default);
const LL_Buffer_InfoTypeDef *out_info = LL_ATON_Output_Buffers_Info(&NN_Instance_Default);
uint8_t *in_ptr  = LL_Buffer_addr_start(in_info);   // npuRAM5 içinde, örn. 0x342E0000
uint8_t *out_ptr = LL_Buffer_addr_start(out_info);
memcpy(in_ptr, mel_buf, LL_Buffer_len(in_info));
```

---

## TUZAK 10 — `HAL_RIF_MODULE_ENABLED` AppliSecure conf'unda aktif olmalı

**Belirti:** AppliSecure'da RIF setup kodu var (`HAL_RIF_RISC_SetSlaveSecureAttributes`, vb.) ama derlemeye girmez veya RIF konfigürasyonu işlemez.

**Çözüm:** [AppliSecure/Core/Inc/stm32n6xx_hal_conf.h](KWS_OLARTIKSES_N6/AppliSecure/Core/Inc/stm32n6xx_hal_conf.h) içinde `HAL_RIF_MODULE_ENABLED` define'ını yorumdan çıkar (`/*#define ...*/` → `#define ...`).

FSBL'de gerek yok (FSBL RIF kullanmıyor).

---

## TUZAK 12 — HPDMA1 channel default'ta Secure → NS context'te SAI'den 0 okur

**Belirti:** SAI peripheral kusursuz çalışıyor (BCLK/FS üretiyor, FIFO mic verisiyle doluyor, CPU NS context'inden `SAI->DR` okuyunca gerçek sample değeri geliyor). Ama HPDMA1 başlatıldığında buffer'a hep **0x00000000** yazıyor. Tüm register state'ler doğru görünür (`CCR.EN=1`, `CDAR/CBR1` ilerliyor, `cb_count` artıyor), ama veri sıfır.

**Sebep:** N6 HPDMA channel'larının kendi **SEC/PRIV/CID attribute**'ları var (peripheral içinde `CSECCFGR`/`CPRIVCFGR`/`CCIDCFGR` register'ları). Boot'ta default **Secure**. CubeMX bunu otomatik düzeltmiyor. NS context'te HAL_SAI_Receive_DMA başarılı olur (HAL_OK), DMA çalışır gibi görünür — ama channel'ın bus master attribute'u S olduğu için SAI peripheral'ından (NS-accessible) okuduğu transaction'lar RIF filter tarafından kesilir ve **0** döner.

CPU NS okumayı RIF'in izin verdiği yolla yapıyor (CPU NS attribute), DMA S attribute ile gelince filter atıyor. İki master farklı security attribute'una sahip → asimetrik davranış.

**Teşhis ipucu:** SAI'yi geçici durdurup CPU ile polling oku (`__HAL_SAI_ENABLE` + `SAI->DR` polling). Eğer CPU polling gerçek data alıyor ama DMA buffer'da 0 görüyorsan, **HPDMA channel security**.

**Çözüm:** [AppliSecure/Core/Src/main.c](KWS_OLARTIKSES_N6/AppliSecure/Core/Src/main.c) `MX_HPDMA1_Init` içine, clock enable'dan sonra ekle:

```c
DMA_HandleTypeDef ch0 = {0};
ch0.Instance = HPDMA1_Channel0;
HAL_DMA_ConfigChannelAttributes(&ch0,
    DMA_CHANNEL_NSEC | DMA_CHANNEL_NPRIV |
    DMA_CHANNEL_SRC_NSEC | DMA_CHANNEL_DEST_NSEC);
```

Bu **Secure context'ten** çağrılmalı (TZEN=1 kuralı: NS bu register'lara yazamaz). NS tarafında ise normal HAL DMA init zaten çalışır.

Kullanılan tüm HPDMA channel'lar için tek tek ayrı kayıt gerek. GPDMA için de aynı pattern (`GPDMA1_Channel0` vb.).

---

## TUZAK 13 — SAI RX DMA `FIFOTHRESHOLD_EMPTY` ile sessizce 0 yazar

**Belirti:** SAI peripheral aktif (`CR1.SAIEN=1`, `CR1.DMAEN=1`), DMA yapılandırılmış, transfer-complete callback'leri düzenli tetikleniyor, `CDAR/CBR1` ilerliyor, hata bayrağı yok — ama buffer'da hep `00000000`. `SAI->SR=00000000` (FREQ bayrağı bile yok, FIFO hiç dolmamış görünür).

**Sebep:** CubeMX SAI ayarında default olarak `FIFOThreshold = SAI_FIFOTHRESHOLD_EMPTY` koyuyor. Bu RX modunda toksik: "FIFO boş olduğunda DMA request gönder" demek → DMA SAI FIFO'ya henüz word koyulmadan istek alıp `SAI->DR`'dan boş okur → buffer 0 dolar. RX'te FIFO'nun dolması için en az `HALF_FULL` veya `QUARTER_FULL` threshold gerekir. TX modunda EMPTY mantıklı, RX'te değil — CubeMX bunu ayırt etmiyor.

**Çözüm:** `MX_SAI1_Init` USER CODE 2 bloğunda override:

```c
__HAL_SAI_DISABLE(&hsai_BlockB1);
hsai_BlockB1.Instance->CR2 = (hsai_BlockB1.Instance->CR2 & ~SAI_xCR2_FTH_Msk)
                           | SAI_FIFOTHRESHOLD_HF;
hsai_BlockB1.Init.FIFOThreshold = SAI_FIFOTHRESHOLD_HF;
__HAL_SAI_ENABLE(&hsai_BlockB1);
```

`SR=0x00030008` (FREQ + FLVL alanları) görmeye başlarsan SAI FIFO doluyor demektir; bu durumda hâlâ buffer 0 ise sorun SD pin hattındadır (bkz. PIN PROBE tekniği).

---

## TUZAK 14 — SD pini floating mı yoksa register hatası mı? PIN PROBE tekniği

**Belirti:** SAI ayarları doğru, FIFOThreshold doğru, FREQ bayrağı set oluyor, DMA çekiyor — ama buffer hâlâ sıfır. "Mic mi bağlı değil, yoksa pin alternate function değil mi?" sorusunu osiloskopsuz yanıtlamak.

**Teşhis tekniği:** Bir kerelik startup'ta pin'i geçici GPIO input yap, pull-up ile oku, pull-down ile oku, sonra alternate function'a geri yükle:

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
| 1 | 0 | Floating — hattı sürən yok = kablo kopuk veya mic SD high-Z (L/R floating, VDD yok, mic ölü) |
| 1 | 1 | Always-HIGH — SD hattı sürekli 1, mic ölü veya VDD'ye kısa devre |
| 0 | 0 | Always-LOW — SD hattı sürekli 0, GND'ye kısa veya INMP441 SCK görmüyor |

Sağlam mic + active clock durumunda iki ölçümün **aynı olma ihtimali yüksek** (mic active driver çıkış). "Differ" görürsen kesin hardware/kablolama sorunu — yazılım katmanını boşuna kurcalama.

**Ek hatırlatma:** INMP441 modülünde **L/R (bazı board'larda "SEL") pini floating olmamalı** — GND'ye bağlamazsan mic SD çıkışı high-Z'de kalır ve PIN PROBE floating gösterir, sanki kablo kopukmuş gibi. En sık unutulan bağlantı budur.

---

## TUZAK 11 — Üç projeyi de Run sırasına ekleme

**Belirti:** Sadece NS'i flash'larsan board AppliSecure'a düşer veya boş Secure stub çalıştırır; NS hiç başlamaz, terminale çıktı gelmez.

**Çözüm:** Run/Debug Configuration'ında **FSBL + AppliSecure + AppliNonSecure** üçünü de **External Loader / Multi-binary** sırasına ekle. CubeMX SecureNSecure projesinin .launch dosyası bunu zaten içerir, ama yeni başlatılan debug session manuel oluşturuluyorsa eksik kalabilir.

---

## Debug stratejisi — gelecekte nereden başlamalı

Sıfır çıktı varsa veya beklenmedik davranış:

1. **PRIMASK/FAULTMASK/BASEPRI'yi UART'a bas** — IRQ maskeli mi?
2. **Peripheral SR + DMA CSR/CCR'yi bas** — donanım canlı mı, DMA başladı mı, USEF/TCF gibi flag'ler ne durumda?
3. **NVIC ISER/ISPR'yi bas** — IRQ enable mi, pending mi? (ITNS NS'tan RAZ olduğu için boşuna okuma; pending görünebiliyorsa NS-targeted demek.)
4. **Loop counter ile UART tick** at — kod gerçekten dönüyor mu, yoksa bir yerde takıldı mı?
5. Ana döngüde **HAL_GetTick()'e güvenme** — SysTick S/NS sorunu olabilir, doğrudan loop sayacı kullan.

---

## Hızlı sağlık kontrolü (yeni N6 NS projesinde tekrar etme listesi)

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
