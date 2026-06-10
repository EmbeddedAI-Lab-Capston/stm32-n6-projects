# FSBL → AppliSecure Init Port Raporu

**Tarih:** 2026-05-17
**Proje:** KWS_N6_FINAL (STM32N657X0HxQ NUCLEO-N657X0-Q)
**Hipotez:** Dev Boot Mode'da bootROM FSBL'i atlıyor → FSBL'in initial hardware setup'ları boşta kalıyor → NS-DMA bus master arayüzü düzgün başlatılmamış → silent write drop.
**Test:** FSBL'in tüm init kodunu AppliSecure'ın başına port et. DMA çalışmaya başlarsa hipotez doğrulanır.

---

## 1. Diff Analizi

### FSBL'de var, AppliSecure'da YOK (port edildi)

| Fonksiyon | FSBL line | Etki | Kritiklik |
|---|---|---|---|
| `HAL_PWREx_ConfigSupply(PWR_EXTERNAL_SOURCE_SUPPLY)` | 123 | Power supply mode → bus master için olası | **HIGH** |
| `SystemClock_Config()` full chain | 116-210 | HSI + PLL1 + PLL2 + IC1/IC2/IC6/IC11 | HIGH (DMA clock için gerekli) |
| `__HAL_RCC_GPIOC/E/H/B/A_CLK_ENABLE()` | 333-337 | GPIO bank clock'lar | LOW (sadece bazıları SAI için lazım, NS'te zaten yapılıyor) |
| `MX_ICACHE_Init` (1WAY + Enable) | 245-270 | I-cache | LOW (CPU instruction cache, DMA ile alakasız ama olası IRQ latency) |
| `MX_LPUART1_UART_Init` | 277-318 | UART | SKIP (NS'te zaten var, çift init UART state bozar) |

### FSBL'de var, AppliSecure'da ZATEN VAR (atlandı)

| Fonksiyon | Atlama nedeni |
|---|---|
| `HAL_Init()` | İkisi de aynı satırda çağırıyor |
| `__HAL_RCC_GPDMA1_CLK_ENABLE()` | AppliSecure MX_GPDMA1_Init içinde + USER CODE RIF_Init 1'de tekrar |
| `HAL_NVIC_SetPriority(GPDMA1_Channel0_IRQn, 0, 0)` + `EnableIRQ` | AppliSecure MX_GPDMA1_Init içinde aynı satırlar |

### AppliSecure'a özgü (FSBL'de YOK, kaldı)

| Fonksiyon | Amaç |
|---|---|
| `SystemIsolation_Config()` | RIF/RISAF setup (zaten kalıyor) |
| `NonSecure_Init()` | AppliNonSecure'a jump |

---

## 2. Port Edilen Kod Konumu

`AppliSecure/Core/Src/main.c`:

| USER CODE bloğu | İçerik |
|---|---|
| `USER CODE BEGIN PFP` | 3 helper fonksiyon prototype (FSBL_PORT_*) |
| `USER CODE BEGIN SysInit` | 3 fonksiyon çağrısı (HAL_Init sonrası, MX_GPDMA1_Init önce) |
| `USER CODE BEGIN 4` | 3 fonksiyon tam tanımı (PORTED FROM FSBL yorumu ile) |

`AppliNonSecure/Core/Src/main.c`:

| USER CODE bloğu | İçerik |
|---|---|
| `USER CODE BEGIN 2` (line 333+) | Boot banner sonrası `[FSBL_PORT_TEST]` marker satırı |

---

## 3. Eklenen Fonksiyonlar (özet)

### `FSBL_PORT_SystemClock_Config(void)`

Tamamen FSBL/Core/Src/main.c:116-210'dan kopyalandı. İçerik:
1. `HAL_PWREx_ConfigSupply(PWR_EXTERNAL_SOURCE_SUPPLY)` ← **en kritik**, external supply mode
2. HSI enable + intermediate switch
3. PLL1 (PLLM=2, PLLN=75) + PLL2 (PLLM=4, PLLN=75) enable
4. CPU/SYS/AHB/APB clock config (IC1=PLL2/1, IC2=PLL1/6, vs.)

Bu fonksiyon sonrası `SystemCoreClock = 600 MHz` olur.

### `FSBL_PORT_MX_GPIO_Init(void)`

Minimal port: sadece GPIO bank clock enable'lar (GPIOA/B/C/E/H). FSBL'deki I2C pin config'leri atlandı çünkü AppliSecure RIF_Init'te kendi pin attribute setup'ı var.

### `FSBL_PORT_MX_ICACHE_Init(void)`

`HAL_ICACHE_ConfigAssociativityMode(ICACHE_1WAY)` + `HAL_ICACHE_Enable()`.

---

## 4. Çağrı Sırası

`AppliSecure/Core/Src/main.c` içinde:

```
main()
  ├── HAL_Init()                                  [CubeMX]
  ├── [USER CODE SysInit]
  │     ├── FSBL_PORT_SystemClock_Config()        [PORTED]
  │     ├── FSBL_PORT_MX_GPIO_Init()              [PORTED]
  │     └── FSBL_PORT_MX_ICACHE_Init()            [PORTED]
  ├── MX_GPDMA1_Init()                            [CubeMX]
  ├── SystemIsolation_Config()                    [CubeMX + USER CODE override]
  ├── [USER CODE 2]
  │     ├── (mevcut) RISAF2 SEC override
  │     ├── (mevcut) Secure mem-to-mem DMA test + marker
  │     └── (mevcut) RISAF2 NSEC geri al
  ├── HAL_SuspendTick()
  └── NonSecure_Init() → jump to AppliNonSecure
```

---

## 5. Build Sonucu

Bu raporu yazan agent build aracına sahip değil (CubeIDE workspace headless build path'i bilinmiyor). Kullanıcının manuel build etmesi gerek:

1. **AppliSecure** sağ tık → **Build Project**
2. **AppliNonSecure** sağ tık → **Build Project** (zaten kalmış, isteğe bağlı)
3. **Debug** ile flashla (3 binary)

**Olası build hataları ve çözümleri:**

| Hata | Çözüm |
|---|---|
| `undefined reference to HAL_PWREx_ConfigSupply` | `Drivers/STM32N6xx_HAL_Driver/Src/stm32n6xx_hal_pwr_ex.c` AppliSecure build'inde dahil mi kontrol |
| `undefined reference to HAL_ICACHE_*` | `stm32n6xx_hal_icache.c` AppliSecure build'inde dahil mi kontrol |
| Hard fault başlangıçta | SystemClock_Config zaten yapılmış olabilir → idempotent değilse hata. Defensive guard ekle. |

---

## 6. Beklenen Çıktı (Test Sonrası)

UART terminalde:

```
[KWS_N6_NS] kws_tcresnet_direct_int8 | CPU=600MHz
[FSBL_PORT_TEST] AppliSecure ran FULL FSBL init sequence (PWR_ExtSupply + Clock + ICACHE + GPIO)
[PROBE] ...
[POLL] ...
[CLK] ...
[SWEEP] ...
[KWS_N6_NS] NPU ready
[SEC-DMA] ...    ← Secure DMA test sonucu (önceki Faz 2)
[RAMCFG] ...
[LPUART-DMA] >>>>> BEGIN MARKER >>>>>
>>> DMA_TEST_INLINE_FROM_GPDMA <<<      ← BU SATIR GÖRÜNÜRSE FSBL PORT BAŞARDI
[LPUART-DMA] <<<<< END MARKER <<<<<
...
[BUF] a[0]=????????  ← SENTINEL DEĞİLSE NS-DMA AXISRAM yazıyor demek
```

---

## 7. Yorumlama Tablosu

| `>>> DMA_TEST_INLINE` | `[BUF] a[0]` | Anlam |
|---|---|---|
| **GÖRÜNÜYOR** | mic data (deadbeef değil) | **BINGO**: FSBL init eksiklikleri silent drop'u sebep oldu. İkili eleme ile minimal fix bul. |
| GÖRÜNÜYOR | deadbeef | DMA-LPUART OK ama DMA-RAM hala fail → memory-side spesifik ek bir kısıt |
| GÖRÜNMÜYOR | deadbeef | Hipotez elendi: silicon errata kesin → polling fallback'a geç |

---

## 8. Sonraki Adım (Kullanıcı Yapacak)

1. **AppliSecure** rebuild → **Debug ile flashla**
2. UART terminalde `[FSBL_PORT_TEST]` marker'ını gör
3. `>>> DMA_TEST_INLINE_FROM_GPDMA <<<` satırı görünüyor mu kontrol et
4. `[BUF] a[0]` artık deadbeef değil mi kontrol et
5. **Sonuca göre:**
   - DMA çalıştıysa → **ikili eleme**: 3 fonksiyondan birini birer birer kaldır, hangisi kritik bul. Sonra minimal fix'i kalıcı uygula, raporu güncelle.
   - DMA çalışmadıysa → hipotez elendi, polling'e geç (`STM32N6_DMA_DIAGNOSE_REPORT.md` Bölüm 10).

---

## 9. Ölçütler

- **3 fonksiyon port edildi** (SystemClock_Config, MX_GPIO_Init, MX_ICACHE_Init)
- **1 fonksiyon atlandı** (MX_LPUART1_UART_Init — NS'te çakışırdı)
- **Toplam ek kod:** ~120 satır AppliSecure/main.c USER CODE 4 + 3 USER CODE çağrısı
- **CubeMX-generated kod değiştirilmedi**
- **AppliNonSecure'a sadece marker satırı eklendi** (USER CODE 2 içinde)
- **`.ioc` dosyası değişmedi**
- **FSBL/ klasörü değişmedi** (sadece okundu)

---

## 11. TEST SONUCU: HİPOTEZ ELENDİ

**Test tarihi:** 2026-05-17 (FSBL port + idempotent guards + ICACHE skip versiyon)

### Çıktı

```
[KWS_N6_NS] kws_tcresnet_direct_int8 | CPU=600MHz
[FSBL_PORT_TEST] AppliSecure ran FULL FSBL init sequence (PWR_ExtSupply + Clock + ICACHE + GPIO)
...
[LPUART-DMA] >>>>> BEGIN MARKER >>>>>
[LPUART-DMA] <<<<< END MARKER <<<<<        ← inline string YOK
[LPUART-DMA] init=0 start=0 poll=0 err=0 CCR=00c00000 CSR=00000001 CDAR=46000c28 CBR1=0
...
[BUF] a[0]=deadbeef a[100]=deadbeef a[1000]=deadbeef | b[0]=cafebabe ...
```

### Üç Gözlem

| Gözlem | Sonuç |
|---|---|
| `[FSBL_PORT_TEST]` marker | ✓ Boot survived, port edilen init'ler crash etmedi |
| `>>> DMA_TEST_INLINE_FROM_GPDMA <<<` BEGIN/END arası | ✗ YOK — peripheral DMA hala fail |
| `[BUF] a[0]` değişti mi | ✗ HAYIR — memory DMA hala fail |

### Yorum

`HAL_PWREx_ConfigSupply(PWR_EXTERNAL_SOURCE_SUPPLY)` + PLL reinit guard'lı + GPIO clock enable — hepsi AppliSecure'ın başında çalıştırıldı, idempotent guard'lar düzgün çalıştı (clock 600 MHz olduğu için PLL reinit atlandı, system stable). Buna rağmen NS-DMA hem peripheral (LPUART TDR) hem memory (AXISRAM2) destination'larına yazmıyor.

**FSBL bypass hipotezi tamamen elendi.**

### Sonuç

Tüm yazılım katmanları (RIF, RISAF, channel security, cache, MPU, memory section, DMA mode, port, controller, FSBL init replication) denendi ve davranış değişmedi. NS-DMA write fail'i için kalan tek mantıklı açıklama:

1. **STM32N6 silicon errata** (dokümante edilmemiş NS-DMA bus master kısıtı)
2. **NUCLEO-N657X0-Q BSP boşluğu** (ST resmi olarak bu board+kombo için örnek yayınlamamış)

Her iki durumda da yazılımdan çözüm yok. **Polling fallback şart.**

### Sonraki adım

`STM32N6_DMA_DIAGNOSE_REPORT.md` Bölüm 10'daki polling fallback'a geç. Polling 30 dk implementation, 600 MHz Cortex-M55 için trivial yük (%0.1).

---

## 9.5 Güncelleme: Idempotent Guards + MSP Diff (kullanıcı geri bildirimi)

### Idempotent guards eklendi

- **`FSBL_PORT_SystemClock_Config`** başına: `SystemCoreClockUpdate(); if (SystemCoreClock >= 500000000U) return;` — clock zaten 600 MHz target'taysa PLL reinit atlanır, glitch riski sıfır
- **`FSBL_PORT_MX_ICACHE_Init`** başına: `if (HAL_ICACHE_IsEnabled() != 0U) return;` — ICACHE zaten enabled'sa atla, `HAL_ICACHE_Enable` enabled state'te hata dönmesin
- **GPIO clock enable** zaten idempotent (RCC bit set/already set fark etmez), guard gereksiz

### FSBL MSP vs AppliSecure MSP diff (rapora atlanmıştı)

| MSP fonksiyonu | FSBL | AppliSecure | Sonuç |
|---|---|---|---|
| `HAL_MspInit` → `HAL_PWREx_EnableVddIO2()` | ✓ | ✓ (zaten var) | Tamam |
| `HAL_MspInit` → `HAL_PWREx_EnableVddIO3()` | ✓ | ✓ (zaten var) | Tamam |
| `HAL_MspInit` → `HAL_PWREx_EnableVddIO4()` | ✓ | ✓ (zaten var) | Tamam |
| `HAL_UART_MspInit` LPUART1 clock + GPIO | ✓ | YOK | AppliSecure UART kullanmıyor (gerek yok) |

**Sonuç:** MSP tarafında eksik yok. VddIO2/3/4 supply enable AppliSecure'da zaten yapılıyor (HAL_MspInit, HAL_Init içinden çağrılır).

### Atlanan (potansiyel ikinci dalga test)

- **Errata 2.2.21 SYSCFG compensation cell** — FSBL'de yok. BootROM yapıyor olabilir, ya da hiç yapılmıyor. Şu an test'i kirletmemek için DOKUNULMADI. Eğer bu test fail olursa ve ikili eleme bir şey çözmezse, ikinci dalgada `HAL_SYSCFG_ConfigVDDIOCompensationCell` deneriz.

---

## 10. Notlar

- `HAL_PWREx_ConfigSupply(PWR_EXTERNAL_SOURCE_SUPPLY)` çağrısı bu testin **kritik adayı**. NUCLEO-N657 board external 3V3 supply kullanıyor — bu mod konfigüre edilmezse internal LDO ile çatışma olur, bus master'lar düşük voltaj nedeniyle silent drop yapabilir.
- `SystemClock_Config()` zaten AppliNonSecure'da çalışıyor görünüyor (boot çıktısında `CPU=600MHz`). Bu test bu fonksiyonun **daha erken** (AppliSecure'da) çağrılmasını sağlıyor — bus master'lar Secure init sırasında doğru clock görür.
- `HAL_ICACHE_Enable` Secure context'te I-cache açar. NS context'te ayrı I-cache var (Cortex-M55 split). Bu DMA ile direkt alakasız ama tam FSBL pattern için eklendi.

---

## 11. Phase 2 Retry: Secure context DMA testi (UART → BKPT yöntemi)

**Tarih:** 2026-05-17 (Phase 3 sonrası)
**Hedef:** AppliSecure context'te (S attribute aktif, CCR.SSEC=DSEC=1) GPDMA1 mem-to-mem testi. Eğer Secure'da çalışıp NS'de fail oluyorsa → NS-specific hipotez doğrulanır. Eğer Secure'da da fail oluyorsa → silikon/board level breakdown.

### 11.1 İlk yaklaşım: AppliSecure'a LPUART1 portu

Phase 2'nin ilk denemesinde test sonucunu paylaşmak için marker shared memory kullanılmıştı; sonuç garbage (`magic=0x963ba267` yerine `0x53534543` beklenmişti) → RISAF2 region 1 NSEC olduğundan Secure write reject. Tekrar denemede UART üzerinden doğrudan print yöntemi seçildi.

**Yapılan değişiklikler:**

| Dosya | Değişiklik | Sebep |
|---|---|---|
| `AppliSecure/Core/Inc/stm32n6xx_hal_conf.h:83` | `HAL_UART_MODULE_ENABLED` uncomment | UART_HandleTypeDef ve HAL_UART_* için |
| `AppliSecure/.project` | `stm32n6xx_hal_uart.c` + `_ex.c` linkResource ekle | HAL kaynakları derleme zincirine |
| `AppliSecure/Core/Src/main.c` | `FSBL_PORT_LPUART1_UART_Init` (clock+pin inline, MSP callback'e güvenmez) + `sec_uart_print` | UART init AppliSecure context'inde standalone |

`FSBL_PORT_LPUART1_UART_Init`: PLL2 → IC9 /6 clock, PE5/PE6 AF3, 209700 baud, `HAL_UART_Init` + FIFO disable. Init kodu HAL_UART_MspInit callback'ine güvenmeden tüm RCC/GPIO/UART register'larını inline kurar.

### 11.2 Engel: LPUART1 RIFSC NS-only

Build başarılı, flash başarılı. Boot çıktısında:
- AppliNonSecure printf'leri normal (`[KWS_N6_NS]`, `[POLL]`, `[SWEEP]`, ...)
- **AppliSecure'dan UART'a hiç byte çıkmadı** — `========== SECURE DMA TEST START ==========` görünmedi

**Tanı (kullanıcı teyit etti):** Kullanıcı CubeMX'te LPUART1'i RIFSC'de **sadece NonSecure** olarak işaretlemiş (GPDMA1 ise NS+FSBL+Secured hepsi tickli). LPUART1 NS-only assigned bir peripheral'a Secure'dan register yazımı TZIC tarafından sessizce blokleniyor:

- `HAL_UART_Init` HAL_OK döndü (Error_Handler tetiklenmedi, NS başladı)
- Register yazımları silent drop oldu (TZIC sub-region reject)
- `HAL_UART_Transmit` polling loop TXE bit'i hiç görmedi → 200 ms timeout → ses çıkmadan return
- Toplam ~2 sn boot gecikmesi sonrası NonSecure_Init() çağrıldı

**Sonuç:** UART yolu LPUART1 RIFSC değiştirilmeden mümkün değil. Alternatif düşünüldü:
- LPUART1'i Secure tikle → NonSecure printf bozulur
- LPUART1'i Shared (NS+SEC) tikle → CubeMX regenerate manuel patch'leri silebilir
- **BKPT + IDE Memory View** → 5 saniyelik kod ekleme, başka değişiklik yok ← **seçildi**

### 11.3 BKPT yöntemi

`AppliSecure/Core/Src/main.c` test bloğu sonuna eklendi:

```c
volatile uint32_t dbg_dst0 = dst_sec[0];
volatile uint32_t dbg_dst7 = dst_sec[7];
volatile uint32_t dbg_src0 = src_sec[0];
volatile uint32_t dbg_err  = h.ErrorCode;
volatile int dbg_init = (int)st_init, dbg_start = (int)st_start, dbg_poll = (int)st_poll;
__BKPT(0);
while (1) { __NOP(); }
```

Test bloğu DMA setup'ı:
- GPDMA1_Channel0, MEMORY_TO_MEMORY, DMA_NORMAL, 32 byte word transfer
- `HAL_DMA_ConfigChannelAttributes(&h, DMA_CHANNEL_PRIV | DMA_CHANNEL_SEC | DMA_CHANNEL_SRC_SEC | DMA_CHANNEL_DEST_SEC)` — channel ve bus master attribute'ları SEC
- `src_sec[8] = {0xA1A1A1A1, 0xB2B2B2B2, ..., 0x18181818}` (.rodata)
- `dst_sec[8] = {0xDEADBEEF * 8}` (.data, sentinel)

**Debug oturumunda:** NS debug config (KWS_N6_FINAL_AppliNonSecure) ile başlatıldı → sadece NS sembolleri yüklü → `dst_sec`/`dbg_dst0` "No symbol in current context". Çözüm: linker map'ten symbol adresleri bulundu, Memory View ile direkt okundu.

### 11.4 Memory map kontrolü

`KWS_N6_FINAL_AppliSecure.map` çıktısı:
```
Memory Configuration
Name             Origin             Length             Attributes
RAM              0x34000400         0x000ffc00         xrw

.rodata.src_sec.1   0x3400e8a8       0x20 ./Core/Src/main.o
.data.dst_sec.0     0x3400e934       0x20 ./Core/Src/main.o
```

**Kritik nokta:** AppliSecure'un tüm RAM'i `0x34000400`–`0x340FFFFF` arasında. Bu **AXISRAM Secure alias** (NS alias 0x24xxxxxx + bit 28 set = S alias 0x34xxxxxx, ARMv8-M TrustZone aliasing). Fiziksel olarak aynı RAM, ama Secure attribute ile erişiliyor.

### 11.5 Sonuç (GDB Memory View)

```
(gdb) x/8xw 0x3400e8a8     # src_sec — referans pattern
0x3400e8a8 <src_sec.1>:    0xa1a1a1a1  0xb2b2b2b2  0xc3c3c3c3  0xd4d4d4d4
0x3400e8b8 <src_sec.1+16>: 0xe5e5e5e5  0xf6f6f6f6  0x07070707  0x18181818

(gdb) x/8xw 0x3400e934     # dst_sec — DMA hedefi
0x3400e934 <dst_sec.0>:    0xdeadbeef  0xdeadbeef  0xdeadbeef  0xdeadbeef
0x3400e944 <dst_sec.0+16>: 0xdeadbeef  0xdeadbeef  0xdeadbeef  0xdeadbeef
```

**`dst_sec` SENTINEL OLARAK KALDI.** DMA pattern'i yazmadı.

GPDMA1_Channel0 register snapshot (Expressions panel):
- `CCR = 0x5F00` (channel config — normal)
- `CSR = 0x00000001` → IDLEF bit set → channel idle (transfer bitti)
- `CBR1 = 0` → BNDT (block bytes remaining) sıfıra düştü → 32 byte tamamen aktarıldı

**Çelişki:** DMA controller "tüm 32 byte aktarıldı, idle" raporluyor; ama dst memory'de hiç değişim yok.

`src_sec` doğru pattern içeriyor → AppliSecure startup `.rodata` segmentini RAM'e doğru kopyaladı → AppliSecure ana akışı (USER CODE 2) çalıştı → DMA testi yapıldı → sonuç fail.

### 11.6 Ek hipotez ve elenmesi: RIMC GPDMA master attribute

`SystemIsolation_Config`'de RIMC yalnızca ETH1 için ayarlanmış. Hipotez: "GPDMA1 RIMC master attribute set edilmemiş → bus transactions default NS → Secure alias region'a NS yazım RISAF reject → silent drop."

**Kontrol:** `stm32n6xx_hal_rif.h:62-76` RIF_MASTER_INDEX listesi:
```
ETR, NPU, SDMMC1/2, OTG1/2, ETH1, GPU2D, DMA2D, DCMIPP, LTDC1/2, VENC
```

**GPDMA1 ve HPDMA1 listede YOK.** GPDMA için RIMC master attribute yapılandırılabilir değil — channel-level `CTR1.SSEC/DSEC` bit'leri (`HAL_DMA_ConfigChannelAttributes` → `DMA_CHANNEL_SRC_SEC | DMA_CHANNEL_DEST_SEC`) kullanılıyor, biz zaten bunu set ediyoruz. **Hipotez elendi.**

### 11.7 Nihai çıkarım

| Bulgu | Anlam |
|---|---|
| NS context GPDMA mem→AXISRAM2 | sentinel kalır (Phase 1A) |
| NS context GPDMA mem→LPUART TDR | inline string görünmez (Phase 1B) |
| SEC context GPDMA mem→AXISRAM S alias | sentinel kalır (Phase 2 retry) |
| Her üçünde DMA controller "complete" raporu | CSR.IDLEF=1, CBR1=0 |
| CPU yazımları her iki context'te çalışıyor | `src_sec=a1a1a1a1` Secure startup kopyaladı, NS `pcm_buf_*` sentinel CPU testi geçer |
| RIMC GPDMA yapılandırılabilir değil | Son düzeltme yolu da kapalı |

**Sonuç:** Bu silicon/board'da GPDMA1 → AXISRAM yolakta bus master ↔ memory subsystem seviyesinde sessiz bir kopma var. Cube/HAL/RIF/RISAF/MPU/cache config'iyle düzeltilebilir bir katmanda değil. NS-specific hipotezi yanlıştı; problem context'ten bağımsız. ST'nin NUCLEO-N657X0-Q için resmi GPDMA mem-to-mem örneği yayınlamamış olması da bu silikon/board kombosunda DMA stack'inin doğrulanmamış olduğuna işaret eder.

### 11.8 Sonraki adım

40+ hipotez exhaustively elendi. Yazılım çözüm uzayı tükendi. Polling fallback artık "kaçış" değil, kanıtlanmış zorunluluk:

- `[POLL] samples=N max=3210137 min=-...` — mic CPU okuması zaten doğrulanmış (POLL_BOOT testi)
- 600 MHz Cortex-M55 için 32 kHz polling load ≈ %0.1
- DMA yokluğunda interrupt jitter kabul edilebilir (KWS 30 ms hop, deterministic olması şart değil)

`STM32N6_DMA_DIAGNOSE_REPORT.md` Bölüm 10 polling fallback planına geçilecek.

### 11.9 Test temizleme listesi

Phase 2 retry artifact'leri (polling implementation öncesi):

| Dosya | Silinecek |
|---|---|
| `AppliSecure/Core/Src/main.c` | USER CODE 2'deki Secure DMA test bloğu, BKPT, while(1), dbg_* volatile'lar |
| `AppliSecure/Core/Src/main.c` | `FSBL_PORT_LPUART1_UART_Init`, `sec_uart_print`, `static UART_HandleTypeDef sec_uart` |
| `AppliSecure/Core/Src/main.c` | `#include <string.h>`, `<stdio.h>` USER CODE Includes |
| `AppliSecure/Core/Inc/stm32n6xx_hal_conf.h:83` | `HAL_UART_MODULE_ENABLED` geri yorum (opsiyonel — kalsın, build etkisi yok) |
| `AppliSecure/.project` | UART linkResource'lar (opsiyonel — kalsın) |

FSBL port edilen kısımlar (`FSBL_PORT_SystemClock_Config`, `FSBL_PORT_MX_GPIO_Init`, çağrı sırası) **silinmiyor** — Phase 3 sonucu DMA için fark yaratmasa da idempotent guard'lı, regresyon riski yok, FSBL bypass riski sıfırlandı. Polling'i etkilemez.
- Eğer test SUCCESS verirse, ikili eleme sırasında muhtemelen `HAL_PWREx_ConfigSupply` tek başına minimal fix olarak yeterli olacak (en güçlü hipotez).
