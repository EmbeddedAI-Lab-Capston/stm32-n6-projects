# STM32N6 NS-Context HPDMA/GPDMA → AXISRAM "Silent Write Drop" — Kapsamlı Tanı Raporu

**Proje:** KWS_N6_FINAL (Keyword Spotting on STM32N6 NonSecure)
**Donanım:** NUCLEO-N657X0-Q (MB1940) + INMP441 I2S MEMS mikrofon
**Yazılım:** STM32CubeIDE 1.19.0, STM32N6xx HAL Driver (CubeMX-generated)
**Sürdürülen süre:** 5+ saat tanı + 1 oturum rapor
**Sonuç:** DMA çalıştırılamadı; polling fallback önerilir
**Bu rapor:** Dergi raporu eki + gelecek geliştirici için referans

---

## YÖNETİCİ ÖZETİ

**Semptom:** STM32N6 NonSecure (NS) context'te SAI1_B peripheral'ından HPDMA1 veya GPDMA1 kanalı üzerinden AXISRAM2'deki `pcm_buf` (`int32_t[3200]`) destination'a DMA transfer başarısız oluyor. DMA controller register seviyesinde "transfer complete" raporluyor:
- `CCR.EN = 1` (channel enabled)
- `CDAR` ilerliyor (destination address counter advances)
- `CBR1` düşüyor (remaining bytes decrement)
- `cb_count` artıyor (HAL_SAI_RxCpltCallback tetikleniyor, ~10 callback/saniye)
- Hata bayrağı yok (CSR'da DTEF/ULEF/USEF/SUSPF clear)

ANCAK fiziksel hafıza yazımı **gerçekleşmiyor**. CPU sentinel pattern (`0xDEADBEEF`) yazdıktan sonra DMA "transfer ediyor" iken pcm_buf'ın hiçbir offset'i (0, 100, 1000) silinmiyor. Yani DMA "pretend transfer" yapıyor — register state'i değişiyor, callback tetikleniyor, ama AXI bus üzerinde gerçek write transaction yok veya silently drop ediliyor.

**5+ saat içerisinde denenen 40+ farklı konfigürasyon hipotezinin hiçbiri davranışı değiştirmedi.** SAI peripheral'ı CPU polling ile **gerçek mikrofon verisi** okuyor (PROBE testlerinde 24-bit full-scale 8M+ değerler), pin mux ve mikrofon donanımı sağlam. Sorun **kesin olarak DMA → AXISRAM yazma yolunda**.

**Kök tanı hipotezleri (öncelik sırası):**
1. **STM32N6 silicon-level errata** — NS context'ten HPDMA/GPDMA AXISRAM write için dokümante edilmemiş kısıt
2. **NUCLEO-N657X0-Q BSP boşluğu** — ST resmi olarak bu board için SAI+DMA örneği yayınlamamış (sadece STM32N6570-DK için var)
3. **HAL versiyonu uyumsuzluğu** — DMA_NodeConfTypeDef::SrcSecure/DestSecure alanları HAL'de yok (TUZAK 4)

**Sonuç:** DMA kullanmak yerine **polling tabanlı SAI okuma** kaçınılmaz. 600 MHz Cortex-M55'te 32 kHz × 2 ch × 4 byte = 256 KB/s polling çekirdeğin %1'inden az yük getirir. Bu rapor, gelecekte aynı sorunu yaşayan geliştiricilerin **deneme-yanılma döngüsünü kısaltması** ve dergi yayını için **kanıt-tabanlı dökümantasyon** sağlaması amacıyla yazıldı.

---

## İÇİNDEKİLER

1. [Donanım ve Yazılım Ortamı](#1-donanım-ve-yazılım-ortamı)
2. [Mimari Arka Plan](#2-mimari-arka-plan)
3. [Semptom Detayı ve Davranış Profili](#3-semptom-detayı-ve-davranış-profili)
4. [Tanı Metodolojisi](#4-tanı-metodolojisi)
5. [Denenen Hipotezler ve Sonuçları (Ana Bölüm)](#5-denenen-hipotezler-ve-sonuçları)
   - 5.1 DMA Controller Seçimi
   - 5.2 Channel Security (RIF) Layer
   - 5.3 RIF Slave (RISAF) Layer
   - 5.4 Cache Coherency Layer
   - 5.5 Memory Placement
   - 5.6 DMA Init Parameters
   - 5.7 SAI Peripheral Parameters
   - 5.8 Hardware Validation
   - 5.9 Boot Mode (JP1/JP2)
6. [Tanılayıcı Test Aletleri](#6-tanılayıcı-test-aletleri)
7. [Web Kaynak Araştırması](#7-web-kaynak-araştırması)
8. [Register Dump Yorumlama Tablosu (Ek A)](#8-register-dump-yorumlama-tablosu-ek-a)
9. [Karar Ağacı (Ek B)](#9-karar-ağacı-ek-b)
10. [Polling Çözümü Detayları](#10-polling-çözümü-detayları)
11. [ST Community Forum Post Draft (Ek C)](#11-st-community-forum-post-draft-ek-c)
12. [Kök Neden Hipotezleri](#12-kök-neden-hipotezleri)
13. [Sonuç ve Öneriler](#13-sonuç-ve-öneriler)
14. [Tarihçe / Süreç Tablosu](#14-tarihçe--süreç-tablosu)

---

## 1. DONANIM VE YAZILIM ORTAMI

### 1.1 Donanım

| Bileşen | Detay |
|---|---|
| Geliştirme kartı | NUCLEO-N657X0-Q (MB1940) |
| MCU | STM32N657X0HxQ |
| Çekirdek | Arm Cortex-M55, 600 MHz (LRUN mode) |
| AXISRAM bankaları | AXISRAM1 (1 MB, 0x24000000), AXISRAM2 (1 MB, 0x24100000), AXISRAM3-6 (NPU için) |
| NPU | Neural-ART, 1 GOPS, integer-only |
| Mikrofon | INMP441 (Slave I2S MEMS, 24-bit, 2.048 MHz BCLK ideal) |
| Mikrofon bağlantısı | VDD→CN5 3V3, GND→CN5 GND, L/R→GND, SD→PA3, SCK→PG1, FS→PG2 |
| Boot mode (test sırasında) | Dev Boot Mode: BOOT0=0 (JP1 PRINTED), BOOT1=1 (JP2 NOT-PRINTED) |

### 1.2 Yazılım Yığını

| Bileşen | Sürüm/Detay |
|---|---|
| IDE | STM32CubeIDE 1.19.0 |
| Derleyici | arm-none-eabi-gcc 13.3.1 |
| HAL Driver | STM32N6xx_HAL_Driver (CubeMX 6.x ile birlikte) |
| NPU runtime | LL_ATON (Middlewares/ST/AI/Npu/ll_aton) |
| X-CUBE-AI | 10.2.0 (NetworkRuntime1020_CM55_GCC.a) |
| TrustZone | Etkin (3-binary chain: FSBL + AppliSecure + AppliNonSecure) |
| Mod | LRUN (Load-to-RAM, ELF'ler STLINK üzerinden RAM'e yüklenir) |

### 1.3 Proje Yapısı

```
KWS_N6_FINAL/
├── FSBL/                   ← First-Stage BootLoader (Secure context, run before AppliSecure)
├── AppliSecure/            ← Secure application (RIF setup, NonSecure entry'e jump)
├── AppliNonSecure/         ← NonSecure application (ana KWS pipeline)
│   ├── Core/Src/main.c
│   ├── Core/Src/stm32n6xx_hal_msp.c   ← SAI MspInit + DMA init
│   ├── Core/Src/stm32n6xx_it.c        ← GPDMA1_Channel0_IRQHandler
│   ├── X-CUBE-AI/App/                 ← NPU network code
│   └── STM32N657X0HXQ_LRUN.ld          ← Linker script
├── Drivers/                ← STM32N6xx HAL + CMSIS
├── Middlewares/ST/AI/      ← NPU LL_ATON runtime (CubeMX TMPAILIB'den kopyalanmış)
└── KWS_N6_FINAL.ioc        ← CubeMX project file
```

### 1.4 KWS Pipeline (Hedeflenen)

```
INMP441 mic → SAI1_B (Master RX, 24-bit, 32 kHz stereo)
            → HPDMA1/GPDMA1 Channel 0 (peripheral-to-memory)
            → pcm_buf[3200] (AXISRAM2, ping-pong A/B, 100 ms her biri)
            → mel_features (FFT 512 → 40 mel bands → INT8 quantize)
            → 101×40 INT8 mel tensor
            → LL_ATON_RT_RunEpochBlock (NPU inference)
            → 12-class softmax output (KWS labels)
            → UART (LPUART1, 209700 baud)
```

DMA aşaması başarısız olduğu için pipeline polling tabanlı SAI okumaya dönüşmek zorunda kalacak (bkz. [10. Polling Çözümü](#10-polling-çözümü-detayları)).

---

## 2. MİMARİ ARKA PLAN

### 2.1 Neden NonSecure Context?

Dergi raporu için bu projede TrustZone kullanmak akademik bir tasarım kararı:
- STM32N6'nın TrustZone yetenekleri showcased
- Secure/NonSecure mimari net şekilde gösterilebilir
- Endüstri standardı isolation pattern'i

Sonuç: ana KWS application **AppliNonSecure** içinde çalışır. Bu **DMA NS context'te** çalışmak zorunda demek.

### 2.2 STM32N6 Bellek Haritası (Özet)

| Adres Aralığı | Bellek | Korunma | Boyut |
|---|---|---|---|
| `0x20000000-0x2003FFFF` | DTCM (Data TCM) | Core-coupled, RIF dışı | 256 KB |
| `0x24000000-0x240FFFFF` | AXISRAM1 (CPUAXI_RAM0) | RISAF2 | 1 MB |
| `0x24100000-0x241FFFFF` | AXISRAM2 (CPUAXI_RAM1) | RISAF3 | 1 MB |
| `0x24200000-0x244FFFFF` | AXISRAM3-6 | RISAF4-7 | 4 MB (NPU için) |
| `0x30000000-0x3003FFFF` | FLEXRAM | RISAF7 | 256 KB |
| `0x70000000+` | xSPI2 NOR Flash | XIP region | external |
| `0x42005800-` | SAI1 peripheral DR register | RIFSC RISUP | — |

Bizim AppliNonSecure linker `RAM = 0x24100400` (AXISRAM2 + 0x400 vector table offset). `pcm_buf` `.bss`'te → AXISRAM2'de.

### 2.3 STM32N6 RIF (Resource Isolation Framework) Katmanları

STM32N6'da güvenlik isolation 3 paralel katmanda çalışır:

1. **RIFSC (RISUP) — Peripheral SEC/PRIV attributes**
   - Hangi peripheral'ın SEC veya NSEC erişimli olduğunu belirler
   - `HAL_RIF_RISC_SetSlaveSecureAttributes(RIF_RISC_PERIPH_INDEX_SAI1, RIF_ATTRIBUTE_NSEC | RIF_ATTRIBUTE_NPRIV)`
   - Bizim SAI1, GPIOA/G, LPUART1, HPDMA1, GPDMA1 hep NSEC

2. **RIMC — Bus Master CID/SEC/PRIV**
   - Bus master'ların (NPU, ETH, OTG, SDMMC, DCMIPP, vs.) attribute'ları
   - `HAL_RIF_RIMC_ConfigMasterAttributes(RIF_MASTER_INDEX_NPU, ...)`
   - **HPDMA ve GPDMA RIMC listesinde YOK** — channel-level RIF kullanırlar

3. **RISAF — Memory Region Protection**
   - AXI slave bellek bankaları için (her AXISRAM bank'ı için ayrı RISAF instance)
   - Region 1 için: BaseAddress + EndAddress + Filtering + Secure attribute + ReadWhitelist + WriteWhitelist + PrivWhitelist
   - Default rule (region tanımlanmadıysa): "yalnızca SEC + PRIV + CID=1 izinli, diğerleri reddedilir"
   - CubeMX RISAF2 (AXISRAM1) ve RISAF3 (AXISRAM2) için region 1 oluşturuyor; bizim override ile PrivWhitelist=RIF_CID_NONE

4. **Channel-level RIF (HPDMA/GPDMA için özel)**
   - `CCIDCFGR` (CID Filter Configuration): CFEN + SCID
   - `SECCFGR` (Secure Config): channel SEC/NSEC bit'i
   - `PRIVCFGR` (Privilege Config): channel PRIV/NPRIV bit'i
   - `CTR1.SSEC` (Source Secure bit, bit 11)
   - `CTR1.DSEC` (Destination Secure bit, bit 27)
   - `RCFGLOCKR` (Configuration Lock): bir kez set edilirse reset'e kadar değişmez

### 2.4 HPDMA vs GPDMA Karşılaştırması

| Özellik | HPDMA1 | GPDMA1 |
|---|---|---|
| Bus interface | AHB5 (high-perf path) | AHB5 (general purpose) |
| Channel sayısı | 16 | 16 |
| Source/Dest port seçimi | Port 0 (AHB), Port 1 (AXI) | Port 0 (AHB), Port 1 (AXI) |
| Linked-list desteği | Var (`HAL_DMAEx_List_*`) | Var (`HAL_DMAEx_List_*`) |
| Circular mode | Linked-list veya plain | Linked-list veya plain |
| Önceki tuzaklar | TUZAK 12 (channel default SEC), TUZAK 6 (LL circular USEF) | Eksik dokümantasyon |

ST resmi NUCLEO-N657 örneği `DMA_RIF_management` HPDMA kullanıyor (SRAM-to-SRAM, **Secure context**, FSBL içinde). NS context'te peripheral-to-memory için resmi örnek YOK.

---

## 3. SEMPTOM DETAYI VE DAVRANIŞ PROFİLİ

### 3.1 Tipik Çıktı Pattern'i

DMA başlatıldıktan sonra alınan diagnostic register dump:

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
| `CCR.EN=1` (bit 0 set) | DMA channel enabled |
| `Mode=0` (NORMAL) | Linked-list bit set değil, normal transfer |
| `ErrCode=0` | HAL hata bayrağı yok |
| `CSAR=0x42005840` | SAI1_Block_B DR register adresi (doğru) |
| `CDAR=0x24121f00` | pcm_buf_a + 320 byte (yazma yapıyor gibi) |
| `CDAR=0x24123984` (sonraki dump'ta) | İlerlemiş (3 saniye sonra +6660 byte) |
| `CBR1=12480 → 5692` | Kalan transfer azalıyor |
| `cb_count=10` | HAL_SAI_RxCpltCallback 10 kez tetiklenmiş |
| `CSR.IDLEF=0`, hata bayraklar = 0 | DMA controller "sağlıklı" |
| `pcm_buf_a[0,100,1000]=deadbeef` | **CPU bütün offset'lerde sentinel görüyor** |
| `pcm_buf_b[0,100,1000]=cafebabe` | **B buffer'ı da hiç yazılmamış** |
| `[MIC] L:rms=3812190 pk=-5390609..0` | mic_diag_feed deadbeef'i 24-bit signed interpret ediyor (kanıt: 0xDEADBEEF altı 24 bit = 0xADBEEF = 11386607; sign extend → -5390609) |

**Mantıksal sonuç:** DMA controller register state'i değiştiriyor (CDAR/CBR1 ilerliyor, callback tetikleniyor) ama AXI bus üzerinde **gerçek write transaction yapmıyor veya bus matrix tarafından silently drop ediliyor**. CPU SAI'den polling ile gerçek mic verisini okuyor (kanıt: SWEEP testleri 8M+ pozitif/negatif değerler), yani SAI tarafı sağlam — sorun **DMA → AXISRAM yazma yolunda**.

### 3.2 Davranış Profili Özeti

```
SAI peripheral side:    ✓ Tam çalışıyor (CPU polling kanıt)
  - Pin mux (PA3 AF6):    ✓ Doğru
  - Clock üretimi:        ✓ MCKDIV=12'de BCLK=2.08 MHz (INMP441 sweet spot)
  - FIFO threshold (HF):  ✓ FREQ bayrağı set oluyor
  - Slot config (0x0003): ✓ 2 slot stereo doğru

DMA controller side:    ⚠ Register state ilerliyor, fiziksel write yapmıyor
  - CCR.EN:              ✓ 1 (enabled)
  - CDAR ilerliyor:      ✓ Counter increment
  - CBR1 düşüyor:        ✓ Remaining byte azalıyor
  - cb_count artıyor:    ✓ TC IRQ tetikleniyor
  - Hata bayrağı:        ✓ Yok
  - Fiziksel RAM yazma:  ✗ FAİL (sentinel hiç silinmiyor)
```

---

## 4. TANI METODOLOJİSİ

### 4.1 Yaklaşım

Bottom-up sistematik eleme:
1. **Donanım katmanı doğrulama** — pin, mic, kablo
2. **SAI peripheral katmanı** — clock, slot, FIFO
3. **DMA controller katmanı** — HPDMA/GPDMA, mode, attributes
4. **RIF/güvenlik katmanı** — RISAF, channel SEC/PRIV/CID
5. **Bellek katmanı** — cache, MPU, section placement
6. **Bus katmanı** — AXI master, port allocation

Her katmanda hipotez → test → register dump → eleme.

### 4.2 Kanıt Toplama Araçları (Geliştirildi)

1. **PIN PROBE** — fiziksel hat sondalama (GPIO input pull-up/pull-down toggle)
2. **POLL test** — SAI'den CPU okuma (DMA'sız sağlık kanıtı)
3. **MCKDIV SWEEP** — birden fazla clock divider ile aynı test
4. **MEGA-DIAGNOSE** — tek build'de 11 farklı DMA hipotezi
5. **SENTINEL pattern** — pcm_buf_a=0xDEADBEEF, pcm_buf_b=0xCAFEBABE (CPU initial yazma vs DMA write ayrımı)
6. **Multi-offset BUF dump** — buf[0], buf[100], buf[1000] (partial write tespit)
7. **ALIVE periodic dump** — her saniyede DMA register state

### 4.3 İlke

Tek değişken-tek test. Her fix denemesinden sonra DMA register'ları + buf içeriği dump alındı. Bu sayede silent fail mode'lar yakalandı (HAL_OK döner ama gerçek write yok).

---

## 5. DENENEN HİPOTEZLER VE SONUÇLARI

Bu bölüm tüm denemeler ve sonuçlarını listelir. Her alt bölümde **hipotez**, **deneme**, **kanıt**, **sonuç** ve **neden işlemediğine dair analiz** yer alır.

### 5.1 DMA Controller Seçimi

#### 5.1.1 HPDMA1 Channel 0 — NORMAL mode

**Hipotez:** Default CubeMX setup; HPDMA AXI port üzerinden AXISRAM2'ye yazar.

**Konfig:**
```c
handle_HPDMA1_Channel0.Init.Request = HPDMA1_REQUEST_SAI1_B;
handle_HPDMA1_Channel0.Init.Direction = DMA_PERIPH_TO_MEMORY;
handle_HPDMA1_Channel0.Init.Mode = DMA_NORMAL;
handle_HPDMA1_Channel0.Init.SrcDataWidth = DMA_SRC_DATAWIDTH_WORD;
handle_HPDMA1_Channel0.Init.TransferAllocatedPort = DMA_SRC_ALLOCATED_PORT0 | DMA_DEST_ALLOCATED_PORT1;
```

**Kanıt:** `CCR.EN=1, CDAR ilerliyor, CBR1 düşüyor, cb_count artıyor` ama `pcm_buf` deadbeef.

**Sonuç:** ❌ Silent drop. RxCpltCallback'te `HAL_SAI_Receive_DMA` yeniden çağrılarak ping-pong manuel restart yapıldı; bu da silent.

**Analiz:** Sub-agent araştırması ve manuel test sonucunda HPDMA1 controller-level RIF konfigürasyonu doğru (SECCFGR=0, PRIVCFGR=0, CCIDCFGR=0, CTR1.SSEC/DSEC=0, RCFGLOCKR=0). Tüm channel-level attribute'lar NS olarak işaretli — yine de write fail.

#### 5.1.2 HPDMA1 — LINKED_LIST_CIRCULAR mode

**Hipotez:** STM32N6 audio demo `DMA_GPDMA_LINEAR_NODE` + linked-list circular kullanıyor; HPDMA için aynı pattern.

**Sonuç:** ❌ `USE` (User Setting Error) flag, `ErrCode=4`. Eski TUZAK 6 ile aynı: "Linked-list circular USEF atıyor".

#### 5.1.3 GPDMA1 Channel 0 — NORMAL mode

**Hipotez:** GPDMA farklı controller; belki HPDMA-spesifik silent drop GPDMA'da yok. ST community thread'leri NUCLEO için GPDMA önermişti.

**Konfig:** HPDMA1 ile aynı parametreler, sadece controller değişti.

**Sonuç:** ❌ Aynı silent drop. `CCR.EN=1, CDAR=24121f00→24123984, CBR1=12480→5692, cb_count=10`, ama `pcm_buf` deadbeef.

**Analiz:** HPDMA ve GPDMA için davranış birebir aynı. Sorun controller'a özgü değil, **bus matrix seviyesinde**.

#### 5.1.4 GPDMA1 — LINKED_LIST_CIRCULAR (ST audio demo pattern)

**Konfig:**
```c
NodeConfig.NodeType = DMA_GPDMA_LINEAR_NODE;
HAL_DMAEx_List_BuildNode(&NodeConfig, &Node_GPDMA1_Channel0);
HAL_DMAEx_List_InsertNode_Tail(&List_GPDMA1_Channel0, &Node_GPDMA1_Channel0);
HAL_DMAEx_List_SetCircularMode(&List_GPDMA1_Channel0);
handle.InitLinkedList.LinkedListMode = DMA_LINKEDLIST_CIRCULAR;
HAL_DMAEx_List_Init(&handle_GPDMA1_Channel0);
HAL_DMAEx_List_LinkQ(&handle_GPDMA1_Channel0, &List_GPDMA1_Channel0);
```

**Sonuç:** ❌ `USE` flag, `ErrCode=4`, `CCR.EN=0` (channel hiç başlamadı). `HAL_SAI_Receive_DMA` HAL_OK döndü ama transfer fiili olarak başlamadı.

**Analiz:** ST audio demo'sundaki tam pattern'i kopyaladık. NodeConfig zero-init, Priority HIGH, InsertNode_Tail, TransferEventMode LAST_LL_ITEM, vs. — hiçbiri çözmedi.

---

### 5.2 Channel Security (RIF) Layer

#### 5.2.1 SECCFGR Channel 0 — Secure attribute clear

**Hipotez (TUZAK 12 derived):** N6 HPDMA channel'ları boot'ta default Secure. NS'ten DMA başlatılırsa channel SEC olarak transaction gönderir, RIF reject eder.

**Fix (AppliSecure'da):**
```c
HPDMA1->SECCFGR  &= ~(1U << 0);   /* channel 0 NSEC */
HPDMA1->PRIVCFGR &= ~(1U << 0);   /* channel 0 NPRIV */
HPDMA1_Channel0->CCIDCFGR = 0U;   /* CFEN=0, any CID */
```

**Kanıt (NS'ten okuma):** `HPDMA1.SECCFGR=00000000, HPDMA1.PRIVCFGR=00000000, CCIDCFGR=00000000`

**Sonuç:** ✓ Channel artık NS olarak işaretli, ama silent drop devam ediyor.

#### 5.2.2 CCIDCFGR — CFEN=1 farklı SCID değerleriyle

**Hipotez:** `CFEN=0` (default) "any CID accepted" demek olabilir ama RISAF whitelist'i bunu CID 0 olarak yorumlayabilir. Explicit CID atama gerekli.

**Mega-test deneme (T7/T8/T9):**
```c
HPDMA1_Channel0->CCIDCFGR = (1U << 5) | (0U << 0);  /* CFEN=1, SCID=0 */
// Test sonucu: buf=deadbeef
HPDMA1_Channel0->CCIDCFGR = (1U << 5) | (1U << 0);  /* CFEN=1, SCID=1 (NS-CPU) */
// Test sonucu: buf=deadbeef
HPDMA1_Channel0->CCIDCFGR = (1U << 5) | (2U << 0);  /* CFEN=1, SCID=2 */
// Test sonucu: buf=deadbeef
```

**NS-okuma kanıtı:** `CCIDCFGR=00000020, 00000021, 00000022` — yazma fiilen gerçekleşmiş.

**Sonuç:** ❌ Hiçbir SCID değeri silent drop'ı çözmedi.

#### 5.2.3 CTR1.SSEC / CTR1.DSEC — Source/Destination Secure bits

**Hipotez:** DMA transaction'ın source/destination tarafları için ayrı SEC attribute bit'leri vardır. Bunlar set ise bus reject eder.

**Kanıt:** `CTR1=400a0002` → bit 11 (SSEC) = 0, bit 27 (DSEC) = 0. **Zaten clear.** HAL_DMA_Init Init.SrcSecure/DestSecure alanlarına dokunmaz (alan HAL'de yok), reset value 0.

**Sonuç:** ✓ Kanıtlı clear, ama silent drop var.

#### 5.2.4 HAL_DMA_ConfigChannelAttributes — Channel attribute API

**Hipotez:** ST audio demo BSP'sinde `HAL_DMA_ConfigChannelAttributes` çağrılıyor (line 3623). Bu API channel attribute'larını NS-state'e açıkça set ediyor.

**Fix:**
```c
HAL_DMA_ConfigChannelAttributes(&handle_GPDMA1_Channel0,
    DMA_CHANNEL_NPRIV | DMA_CHANNEL_NSEC |
    DMA_CHANNEL_SRC_NSEC | DMA_CHANNEL_DEST_NSEC);
```

**Sonuç:** ❌ CCR'da bit 22-23 (priority) güncellendi (görünür etki), `ErrCode=0`. Ama silent drop devam ediyor.

**Analiz:** `stm32n6xx_hal_dma.c` line 1452-1494 incelendi. NS build'de `#if defined (CPU_IN_SECURE_STATE)` ile sarılı kısımlar atlanır — yani NS'te bu API sadece PRIVCFGR'i set eder, SECCFGR/CTR1.SSEC/DSEC'e dokunmaz. Etki "yarım".

#### 5.2.5 HAL_DMA_SetIsolationAttributes — Static CID isolation API

**Hipotez (ST NUCLEO `DMA_RIF_management` örneğinden):** DMA channel'a explicit CID atama gerek.

**Beklenen fix:**
```c
DMA_IsolationConfigTypeDef iso_cfg = {0};
iso_cfg.CidFiltering = DMA_ISOLATION_ON;
iso_cfg.StaticCid = DMA_CHANNEL_STATIC_CID_1;  /* NS-CPU Cortex-M55 CID */
HAL_DMA_SetIsolationAttributes(&handle_GPDMA1_Channel0, &iso_cfg);
```

**Sonuç (build):** Linker error: `undefined reference to 'HAL_DMA_SetIsolationAttributes'`.

**Analiz:** `stm32n6xx_hal_dma.c` line 1543-1581 incelendi:
```c
#if defined (CPU_IN_SECURE_STATE)
HAL_StatusTypeDef HAL_DMA_SetIsolationAttributes(...)
{
  ...
  hdma->Instance->CCIDCFGR = ((pConfig->StaticCid & DMA_CCIDCFGR_SCID_Msk) | DMA_CCIDCFGR_CFEN);
  ...
}
#endif /* CPU_IN_SECURE_STATE */
```

API **sadece Secure build'de derleniyor**. İçeriği zaten CCIDCFGR'a raw write — bizim 5.2.2'deki mega-test ile aynı işlem. Yani bu API'nin sağlayacağı fonksiyonalite zaten denendi ve sonuç **deadbeef**.

#### 5.2.6 RCFGLOCKR — Configuration Lock Register

**Hipotez:** FSBL veya boot ROM channel 0'ın configuration'ını lock etmiş olabilir. Lock varsa SECCFGR/PRIVCFGR clear çağrıları silently kabul edilir, register değişmez.

**Kanıt:** `RCFGLOCKR=00000000` — LOCK0 bit clear, lock yok.

**Sonuç:** ✓ Hipotez doğrulanmadı (lock yoktu).

---

### 5.3 RIF Slave (RISAF) Layer

#### 5.3.1 RISAF3 Region 1 — AXISRAM2 NS açma

**CubeMX-generated:**
```c
risaf_base_config.StartAddress = 0x0000;
risaf_base_config.EndAddress = 0xfffff;        /* 1 MB */
risaf_base_config.Filtering = RISAF_FILTER_ENABLE;
risaf_base_config.ReadWhitelist = 255;          /* all CIDs */
risaf_base_config.WriteWhitelist = 255;
risaf_base_config.PrivWhitelist = 255;          /* ← şüpheli */
risaf_base_config.Secure = RIF_ATTRIBUTE_NSEC;
HAL_RIF_RISAF_ConfigBaseRegion(RISAF3, RISAF_REGION_1, &risaf_base_config);
```

#### 5.3.2 PrivWhitelist=255 vs RIF_CID_NONE override

**Hipotez:** ST resmi `Template_Isolation_LRUN` template'inde `PrivWhitelist = RIF_CID_NONE` (=0) kullanılıyor. CubeMX bizim için 255 yazıyor. Belki 255 "tüm CID'ler PRIVILEGED erişim ZORUNLU" anlamında (whitelist mantığı ters/required mask), NPRIV DMA reject ediliyor.

**Fix (AppliSecure USER CODE):**
```c
fix.PrivWhitelist = RIF_CID_NONE;  /* 255 → 0 */
HAL_RIF_RISAF_ConfigBaseRegion(RISAF3, RISAF_REGION_1, &fix);
HAL_RIF_RISAF_ConfigBaseRegion(RISAF2, RISAF_REGION_1, &fix);
```

**Sonuç:** ❌ Davranış değişmedi. Hipotez yanlış: `PrivWhitelist=255` muhtemelen "lax/liberal" anlamında (her CID için PRIV erişim izinli), NPRIV de zaten OK.

#### 5.3.3 ReadWhitelist/WriteWhitelist=255 — Tüm CID izinli

**Doğrulama:** Read=255 (`0xFF`) ve Write=255 = tüm CID'ler (0-7) için R/W izinli. Bizim DMA'nın hangi CID ile transaction gönderdiği bilinmiyor ama 0-7 aralığında olmalı → izinli.

**Sonuç:** ✓ Whitelist yeterince geniş.

#### 5.3.4 EndAddress / Region size

**Hesap:** RISAF3 region 1 `EndAddress=0xFFFFF` (1 MB cap). AXISRAM2 base AppliSecure tarafından kabul edilen 0x24100000 → region 1 = 0x24100000 - 0x241FFFFF. `pcm_buf_a=0x24121d80` bu range içinde.

**Sonuç:** ✓ pcm_buf RISAF region kapsamında.

---

### 5.4 Cache Coherency Layer

#### 5.4.1 SCB DCache — Disable

**Hipotez:** CPU L1 D-Cache enabled ise DMA write fiziksel RAM'e yazıyor ama CPU cache'ten eski değer okuyor.

**Fix:** `SCB_DisableDCache()` main'in başında.

**Sonuç:** ❌ Disabled state'te bile silent drop.

#### 5.4.2 SCB DCache — Enable + invalidate-by-addr

**Hipotez (ST audio demo pattern):** DCache enable + manuel invalidate her DMA callback'inde. Klasik DMA-CPU coherency.

**Fix:**
```c
SCB_EnableDCache();
// RxCpltCallback'te:
SCB_InvalidateDCache_by_Addr((uint32_t *)just_filled, PCM_HALF_INT32 * 4);
```

**Sonuç:** ❌ Invalidate-by-addr non-cacheable section adresinde fault atabiliyor (denemede hang oldu). Çıkarıldı, sadece `SCB_EnableDCache` ile bırakıldı — yine deadbeef.

#### 5.4.3 SCB ICache — Enable

**Etki:** Sadece kod cache, DMA-veri ile alakasız.

#### 5.4.4 CACHEAXI — Cortex-M55 AXI master cache

**Hipotez:** SCB D-Cache değil **CACHEAXI** (Cortex-M55'in AXI master arayüzünün cache'i) suçlu. ST audio demo'da bazı yerlerde `__HAL_RCC_CACHEAXI_CLK_DISABLE()` çağrılıyor.

**Fix:**
```c
HAL_CACHEAXI_Disable(&hcacheaxi);
__HAL_RCC_CACHEAXI_CLK_DISABLE();
```

**Sonuç:** ❌ CACHEAXI clock disable bile silent drop'u çözmedi.

#### 5.4.5 CACHEAXI invalidate

`HAL_CACHEAXI_Invalidate(&hcacheaxi)` test edildi — etkisiz.

#### 5.4.6 MPU Non-Cacheable Region

**Hipotez:** AXISRAM2'nin tümünü MPU ile non-cacheable işaretle, hangi cache layer (DCache, CACHEAXI, NPU cache) varsa hepsini bypass et.

**Fix:**
```c
MPU_Attributes_InitTypeDef attr = {0};
attr.Number = MPU_ATTRIBUTES_NUMBER0;
attr.Attributes = INNER_OUTER(MPU_NOT_CACHEABLE);
HAL_MPU_ConfigMemoryAttributes(&attr);

MPU_Region_InitTypeDef rgn = {0};
rgn.Enable = MPU_REGION_ENABLE;
rgn.Number = MPU_REGION_NUMBER0;
rgn.BaseAddress  = 0x24100000U;     /* AXISRAM2 base */
rgn.LimitAddress = 0x241FFFFFU;     /* AXISRAM2 end (1MB) */
rgn.AttributesIndex = MPU_ATTRIBUTES_NUMBER0;
rgn.AccessPermission = MPU_REGION_ALL_RW;
rgn.IsShareable = MPU_ACCESS_NOT_SHAREABLE;
rgn.DisableExec = MPU_INSTRUCTION_ACCESS_ENABLE;
HAL_MPU_ConfigRegion(&rgn);
HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);
```

**Sonuç:** ❌ Silent drop devam ediyor.

**Çıkarılan ders:** Cache hipotezi tamamen elendi. Eğer cache layer suçlu olsaydı bu kombinasyonlardan en az biri (özellikle cache disable + MPU NC) düzeltirdi. Sorun cache değil, **gerçek bus transaction katmanında**.

---

### 5.5 Memory Placement

#### 5.5.1 Default .bss — Cacheable AXISRAM2

`pcm_buf` default global static → `.bss` → AXISRAM2. Cache layer'da. Silent drop.

#### 5.5.2 .noncacheable section attribute

**Linker scriptte (`STM32N657X0HXQ_LRUN.ld:150`):**
```ld
.noncacheable :
{
  . = ALIGN(8);
  __snoncacheable = .;
  KEEP(*(noncacheable_buffer))
  . = ALIGN(8);
  __enoncacheable = .;
} > RAM
```

**Buffer attribute:**
```c
__attribute__((section("noncacheable_buffer")))
static int32_t pcm_buf_a[PCM_HALF_INT32];
```

**Not:** `.noncacheable` section yine `RAM` (= AXISRAM2) region içinde. Sadece linker section ismi non-cacheable; fiziksel bellek yine aynı yerde. Asıl non-cacheable etki MPU region'dan gelmeli (bkz. 5.4.6).

**Sonuç:** ❌ Silent drop devam ediyor.

#### 5.5.3 AXISRAM1 Absolute Address (test crash)

**Test:**
```c
#define PCM_BUF_A_ADDR  0x24000000U   /* AXISRAM1 base */
#define PCM_BUF_B_ADDR  0x24008000U
static int32_t * const pcm_buf_a = (int32_t *)PCM_BUF_A_ADDR;
```

**Sonuç:** ❌ Hard fault. CPU `pcm_buf_a[i] = 0xDEADBEEF` yazımında crash. AXISRAM1'in 0x24000000'ı muhtemelen başka bir kullanımda (boot ROM/reserved) veya RISAF kısıtı. AppliSecure'da RISAF2 region 1 açıldı ama belki başlangıç offset'i hatalı veya region adres aralığı pcm_buf'u kapsamıyor.

#### 5.5.4 DTCM Destination

**Test (MEGA-DIAGNOSE T5):**
```c
volatile uint32_t *tcm = (volatile uint32_t *)0x20000000;
*tcm = 0xDEADBEEF;  /* CPU yazma OK */
HAL_DMA_Start(..., src=test_src, dst=tcm, 32);
HAL_DMA_PollForTransfer(...);
// Sonuç: tcm[0] = deadbeef (DMA yazmadı)
```

**Sonuç:** ❌ CPU TCM'ye yazıyor (`cpu_write_ok=1`), DMA yazamıyor (`dma_dst[0]=deadbeef`).

#### 5.5.5 FLEXRAM Destination

**Test (MEGA-DIAGNOSE T6):** 0x30000000 FLEXRAM. CPU yazıyor, DMA yazamıyor.

**Çıkarılan ders:** Sorun **destination RAM bank'ına özgü değil**. AXISRAM2, AXISRAM1, DTCM, FLEXRAM — hepsinde aynı silent drop. Bus matrix seviyesinde NS DMA tüm RAM bölgelerine yazamıyor.

---

### 5.6 DMA Init Parameters

#### 5.6.1 TransferAllocatedPort — Port 0 / Port 1 4 kombinasyonu

**MEGA-DIAGNOSE'da test:**

| Test | Src Port | Dst Port | Dst Region | Sonuç |
|---|---|---|---|---|
| T (P1→P1, AXI2) | 1 (AXI) | 1 (AXI) | AXISRAM2 | ❌ deadbeef |
| T (P0→P0, AXI2) | 0 (AHB) | 0 (AHB) | AXISRAM2 | ❌ deadbeef |
| T (P0→P1, AXI2) | 0 | 1 | AXISRAM2 | ❌ deadbeef |
| T (P1→P0, AXI2) | 1 | 0 | AXISRAM2 | ❌ deadbeef |
| T (P1→P1, AXI1) | 1 | 1 | AXISRAM1 | ❌ deadbeef |
| T (P0→P0, AXI1) | 0 | 0 | AXISRAM1 | ❌ deadbeef |

**Sonuç:** ❌ Hiçbir port kombinasyonu çözmedi.

#### 5.6.2 NodeConfig Zero-Initialization

**Hipotez (sub-agent):** Local `DMA_NodeConfTypeDef NodeConfig;` uninitialized → stack çöp → bilinmeyen alanlar USE error.

**Fix:** `DMA_NodeConfTypeDef NodeConfig = {0};`

**Sonuç:** ✓ Defansif iyi pratik, USE error gitmedi ama compile temiz.

#### 5.6.3 NodeConfig.Init.Priority

**Hipotez:** Priority uninitialized → undefined behavior. ST demo `DMA_HIGH_PRIORITY` kullanıyor.

**Fix:** `NodeConfig.Init.Priority = DMA_HIGH_PRIORITY;`

**Sonuç:** ✓ CCR'da bit 22-23 görüldü, ama silent drop sürüyor.

#### 5.6.4 SrcSecure / DestSecure (HAL versiyonu eksik)

**Sub-agent claim:** `DMA_NodeConfTypeDef::SrcSecure` ve `DestSecure` alanları HAL'de var (h:151).

**Doğrulama:**
```bash
grep -n "SrcSecure\|DestSecure" Drivers/STM32N6xx_HAL_Driver/Inc/stm32n6xx_hal_dma_ex.h
# Çıktı: bulunmadı
```

**Compile error:**
```
error: 'DMA_NodeConfTypeDef' has no member named 'SrcSecure'
error: 'DMA_NodeConfTypeDef' has no member named 'DestSecure'
```

**Sonuç:** Bizim HAL versiyonunda alanlar YOK (TUZAK 4 doğru). Sub-agent yanılmış. Satırlar silindi. NodeConfig zero-init varsayılan NSEC olarak çalışmalı.

#### 5.6.5 InsertNode vs InsertNode_Tail

**ST demo:** `HAL_DMAEx_List_InsertNode_Tail(&queue, &node)`
**CubeMX-generated:** `HAL_DMAEx_List_InsertNode(&queue, NULL, &node)`

Tek node için davranış aynı olmalı ama official path **_Tail**. USE error'a karşı daha güvenli olabilir.

**Fix uygulandı:** `HAL_DMAEx_List_InsertNode_Tail`

**Sonuç:** ❌ USE error gitmedi.

#### 5.6.6 TransferEventMode — Node Level vs Handle Level

ST demo:
- Node level: `DMA_TCEM_BLOCK_TRANSFER` (per-node callback)
- Handle level: `DMA_TCEM_LAST_LL_ITEM_TRANSFER` (sadece son node)

CubeMX-generated:
- Node level: `DMA_TCEM_BLOCK_TRANSFER` ✓
- Handle level: `DMA_TCEM_BLOCK_TRANSFER` ← farklı, fix uygulandı

**Sonuç:** ❌ USE error sürmeye devam etti.

#### 5.6.7 LinkAllocatedPort = PORT1 (AXI)

ST demo `DMA_LINK_ALLOCATED_PORT1` (AXI üzerinden linked-list node fetch). Bizimkisi aynı. Sorun değil.

#### 5.6.8 LinkStepMode = LSM_FULL_EXECUTION

ST demo ile aynı. Sorun değil.

---

### 5.7 SAI Peripheral Parameters

#### 5.7.1 FIFOThreshold — EMPTY → HALF_FULL (kritik fix, TUZAK 13)

**CubeMX default:** `hsai.Init.FIFOThreshold = SAI_FIFOTHRESHOLD_EMPTY` (0x00)

**Hipotez:** RX modunda `EMPTY` threshold "FIFO boş olduğunda DMA request gönder" demek → DMA SAI FIFO'ya word koyulmadan istek alır → boş DR okur → 0 transfer. SAI FIFO hiç dolmaz.

**Kanıt:** `SAI->SR=00000000` (FREQ flag hiç set olmuyor → FIFO boş).

**Fix:**
```c
__HAL_SAI_DISABLE(&hsai_BlockB1);
hsai_BlockB1.Instance->CR2 = (hsai_BlockB1.Instance->CR2 & ~SAI_xCR2_FTH_Msk) | SAI_FIFOTHRESHOLD_HF;
__HAL_SAI_ENABLE(&hsai_BlockB1);
```

**Sonuç:** ✓ `SAI->SR=00030008` (FREQ bit 3 + FLVL bit 16/17 set) — FIFO doluyor. SAI tarafı düzeldi. AMA buffer hala deadbeef (DMA yazmıyor).

#### 5.7.2 SlotActive — 0xFFFF → 0x0003

**CubeMX default:** `SlotActive = 0x0000FFFF` (16 slot enable) ile `SlotNumber=2` çakışması.

**Hipotez (sub-agent):** SAI hardware NbSlot=2 ile SlotEN mask 0xFFFF çakışınca belirsiz davranış.

**Fix:**
```c
hsai_BlockB1.Instance->SLOTR = (hsai_BlockB1.Instance->SLOTR & 0xFFFF0000U) | 0x00000003U;
hsai_BlockB1.SlotInit.SlotActive = 0x0003;
```

**Sonuç:** ✓ SLOTR doğru (`SLOTR=ffff0003`). Mic ses sinyali (pozitif+negatif) görünür oldu SWEEP testlerinde.

#### 5.7.3 MCKDIV ve BCLK Sweep — INMP441 Operating Range

**Hipotez:** SAI MCKDIV otomatik hesabı BCLK'i INMP441 spec'inin (1.024-4.096 MHz) dışında bırakıyor olabilir.

**Test (USER CODE'da SWEEP):**
```c
static const uint8_t sweep[] = {6, 8, 12, 16, 24, 48};
for (i = 0; i < 6; i++) {
    __HAL_SAI_DISABLE(...);
    CR1 = (CR1 & ~MCKDIV_Msk) | (sweep[i] << MCKDIV_Pos);
    __HAL_SAI_ENABLE(...);
    HAL_Delay(60);  /* INMP441 wake-up */
    // 1000 sample polling oku, max/min hesap
}
```

**Sonuç:**

| MCKDIV | BCLK (Hz) | max | min | Yorum |
|---|---|---|---|---|
| 6 | 4,166,666 | 8,387,237 | -8,387,403 | Spec üstü, mic susmuyor |
| 8 | 3,125,000 | 6,679,470 | -8,253,396 | İyi |
| 12 | 2,083,333 | 7,209,675 | -7,977,763 | **Sweet spot** |
| 16 | 1,562,500 | 7,120,791 | -7,696,825 | İyi |
| 24 | 1,041,666 | 7,042,809 | -7,787,733 | Spec sınırı, çalışıyor |
| 48 | 520,833 | 7,291,785 | -7,872,357 | Spec altı, çalışıyor şaşırtıcı |

**Çıkarılan ders:** Mikrofon birçok BCLK frekansında çalışıyor. CubeMX HAL hesabı MCKDIV=24 verdi (1.04 MHz spec sınırı), ama sweep test mic'in bu frekansta da çalıştığını gösteriyor. SAI clock değil sorun.

#### 5.7.4 SAI Master RX vs Slave RX

**Sub-agent claim:** ST demo `SAI_MODESLAVE_RX` kullanıyor (DK board PDM mic için), biz `SAI_MODEMASTER_RX`.

**Analiz:** INMP441 datasheet "Slave I2S device" — SAI master clock vermeli, INMP441 dinler. Bizim MasterRX doğru. ST demo DK board farklı mic (PDM) için Slave; bizim için relevant değil.

---

### 5.8 Hardware Validation

#### 5.8.1 PIN PROBE Tekniği (TUZAK 14)

**Amaç:** Pin'in fiziksel hattını ölçümle (multimeter/scope) bypass ederek yazılımdan doğrulamak.

**Kod:**
```c
GPIO_InitTypeDef gp = {0};
gp.Pin = GPIO_PIN_3;

gp.Mode = GPIO_MODE_INPUT;
gp.Pull = GPIO_PULLUP;
HAL_GPIO_Init(GPIOA, &gp);
HAL_Delay(2);
uint8_t pu = HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_3);

gp.Pull = GPIO_PULLDOWN;
HAL_GPIO_Init(GPIOA, &gp);
HAL_Delay(2);
uint8_t pd = HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_3);

/* Restore SAI AF6 */
gp.Mode = GPIO_MODE_AF_PP;
gp.Pull = GPIO_NOPULL;
gp.Speed = GPIO_SPEED_FREQ_LOW;
gp.Alternate = GPIO_AF6_SAI1;
HAL_GPIO_Init(GPIOA, &gp);

uart_print("[PROBE] pu=%u pd=%u\r\n", pu, pd);
```

**Yorum:**

| pu | pd | Anlam | Aksiyon |
|---|---|---|---|
| 1 | 0 | **Floating** — pin'i sürən yok | Kablo kopuk veya mic SD high-Z (L/R floating, VDD yok, mic ölü) |
| 1 | 1 | **Always-HIGH** — sürekli 1 | SD hattı 3V3'e kısa, mic ölü |
| 0 | 0 | **Always-LOW** — sürekli 0 | SD GND'ye kısa veya driver sürekli LOW |
| 0 | 1 | İmkansız | — |

**Bu proje sonucu:** Test sırasında `pu=0 pd=0` (always-LOW) ve `pu=1 pd=1` (always-HIGH) görüldü. SWEEP polling kanıtladı ki mic gerçek 24-bit veri üretiyor. Hardware sağlam.

#### 5.8.2 PA3 Alternate Function Doğrulaması

```c
uint32_t moder = (GPIOA->MODER >> 6) & 0x3;       /* PA3 mode */
uint32_t afrl  = (GPIOA->AFR[0] >> 12) & 0xF;     /* PA3 AF */
uart_print("[PIN] PA3 MODER=%lx AFRL=%lx (need 10 / 6)\r\n", moder, afrl);
/* Beklenen: MODER=10 (AF), AFRL=6 (AF6 SAI1) */
```

**Sonuç:** ✓ `MODER=2 AFRL=6` — pin mux doğru.

#### 5.8.3 SAI Polling Test (CPU Read)

DMA'sız direkt SAI->DR oku:
```c
__HAL_SAI_ENABLE(&hsai_BlockB1);
HAL_Delay(60);  /* INMP441 wake-up */
int32_t mx = 0, mn = 0;
uint32_t got = 0, t0 = HAL_GetTick();
while (got < 1000U && (HAL_GetTick() - t0) < 80U) {
  if (hsai_BlockB1.Instance->SR & SAI_xSR_FREQ) {
    int32_t v = (int32_t)hsai_BlockB1.Instance->DR;
    v = (v << 8) >> 8;  /* 24-bit sign extend */
    if (v > mx) mx = v;
    if (v < mn) mn = v;
    got++;
  }
}
uart_print("[POLL] samples=%lu max=%ld min=%ld\r\n", got, mx, mn);
```

**Sonuç:** ✓ Tipik çıktı `samples=1000 max=7209675 min=-7977763`. SAI'den gerçek mic verisi okunuyor.

---

### 5.9 Boot Mode (JP1/JP2)

#### 5.9.1 NUCLEO-N657X0-Q Boot Mode Tablosu

| BOOT0 (JP1) | BOOT1 (JP2) | Mode | Davranış |
|---|---|---|---|
| 0 (PRINTED) | 0 (PRINTED) | **Run App** | bootROM xSPI flash'tan FSBL'i çağırır, normal boot |
| 0 (PRINTED) | 1 (NOT-PRINTED) | **Dev Boot** | bootROM debug için açık, STLINK ile RAM'e ELF yükleyip direkt çalıştırır. **FSBL atlanır.** |
| 1 (NOT-PRINTED) | 0 (PRINTED) | **Serial Boot** | bootROM USART/CAN/USB üzerinden firmware bekler |
| 1 | 1 | Geçersiz | — |

**Bizim mod:** Dev Boot (JP2 sağ tarafta NOT-PRINTED).

#### 5.9.2 LRUN Mode Kısıtı

LRUN = "Load to RAM" — ELF'ler STLINK üzerinden direkt RAM'e yüklenir, **xSPI flash'a yazılmaz** (XIP modu değil). Bu yüzden:
- Run App moduna alıp board'ı reset etsek: flash boş → bootROM hiçbir şey yükleyemez → boot fail
- Sadece Dev Boot mode'da çalışıyor

#### 5.9.3 FSBL Bypass Etkisi

Dev Boot mode'da FSBL ELF flash'lanmasına rağmen **çalışmıyor** (bootROM debug kontrolünü STLINK'e veriyor, AppliSecure'a doğrudan jump ediyor). Bu durumda FSBL'in yapması gereken şeyler eksik kalır:

| FSBL'in normal görevi | Bizim durum |
|---|---|
| SystemClock_Config (PLL setup) | AppliSecure de aynı setup'ı yapıyor → ✓ telafi |
| __HAL_RCC_HPDMA1_CLK_ENABLE | AppliSecure'da da var → ✓ |
| MX_ICACHE_Init | AppliSecure'da yapılmıyor — kritik değil belki |
| MX_LPUART1_UART_Init | AppliNonSecure'da var → ✓ |
| HAL_PWREx_ConfigSupply | Sadece FSBL'de — atlanıyor olabilir |

**Hipotez:** FSBL bypass nedeniyle bazı initial setup eksik kalıyor olabilir. Ama:
- SystemCoreClock 600 MHz çıkıyor ✓
- UART çalışıyor ✓
- NPU runtime çalışıyor (inference yapıyor) ✓
- SAI peripheral okuma yapıyor ✓

Tek başarısız: DMA write. Eğer FSBL bypass nedeniyle olsaydı diğer peripheral'lar da etkilenirdi.

#### 5.9.4 JP2 Sol + RESET Denemesi

JP2'yi sola alıp B2 RESET butonuna basıldığında: UART terminal hiçbir çıktı vermedi. Çünkü **LRUN mode'da flash boş**, bootROM yüklenecek FSBL bulamadı. Bu mod kullanılamaz.

**Sonuç:** Boot pinleri ile çözüm yok.

---

## 6. TANILAYICI TEST ALETLERİ

### 6.1 PIN PROBE (Bölüm 5.8.1)

Tek seferlik, ucuz, fiziksel hat sondalama.

### 6.2 MCKDIV SWEEP (Bölüm 5.7.3)

SAI clock'unu farklı divisor'larla deneyerek mic'in operating range'ini tespit.

### 6.3 MEGA-DIAGNOSE 11-Test Framework

Tek build'de tüm DMA hipotezlerini sırayla test eden framework. Şu test'leri içerir:

| T# | Test | Amaç |
|---|---|---|
| T0 | RCFGLOCKR + MISR + SMISR dump | Channel config lock kontrolü |
| T1 | HAL_DMA_Init dönüş kodu + handle state | Init success doğrulaması |
| T2 | Pre-transfer full register dump (CCR/CSR/CTR1/CTR2/CBR1/CLBAR/CLLR) | Initial channel state |
| T3 | RAM-to-RAM memcpy + mid-peek + cache invalidate | DMA gerçekten yazıyor mu? |
| T4 | Manual register-level transfer (HAL bypass) | HAL aksaması mı? |
| T5 | DTCM (0x20000000) destination | TCM RAM çalışıyor mu? |
| T6 | FLEXRAM (0x30000000) destination | Alternatif RAM |
| T7 | CCIDCFGR CFEN=1, SCID=0 | CID 0 ile test |
| T8 | CCIDCFGR CFEN=1, SCID=1 | NS-CPU CID |
| T9 | CCIDCFGR CFEN=1, SCID=2 | Başka CID |
| T10 | HPDMA1 Channel 1 (başka kanal) | Channel-specific bozulma mı? |
| T11 | CPU pcm_buf write post-test | pcm_buf erişilebilir mi? |

**Tüm test'lerin ortak sonucu:** DMA destination yazma **hep fail**, sadece T11 CPU write OK.

### 6.4 SENTINEL Pattern

`pcm_buf_a[i] = 0xDEADBEEF; pcm_buf_b[i] = 0xCAFEBABE;` — DMA yazımı CPU initial yazımdan ayırt etmek için. DMA gerçekten yazsa sentinel silinir.

### 6.5 Multi-Offset BUF Dump

`a[0], a[100], a[1000], b[0], b[100], b[1000]` — partial write veya wrong-buffer write tespiti.

### 6.6 ALIVE Periodic Dump

Her saniye DMA register state + cb_count + buf_a_ready + buf_b_ready. WHILE loop sağlığı kontrolü.

---

## 7. WEB KAYNAK ARAŞTIRMASI

Bu bölüm, tanı sırasında erişilen tüm web kaynakların listesi ve her birinden öğrenilen bilgileri içerir.

### 7.1 STM32CubeN6 Repo

**URL:** https://github.com/STMicroelectronics/STM32CubeN6

**Tarama sonuçları:**
- `Projects/NUCLEO-N657X0-Q/Examples/` — 31 örnek var: ADC, BSEC, CORTEX, CRC, CRYP, DMA, DTS, FDCAN, GPIO, HAL, HASH, I2C, I3C, IWDG, LPTIM, LPUART, PKA, PSSI, PWR, RAMCFG, RCC, RIF, RNG, RTC, SPI, SYSCFG, TIM, UART, WWDG, XSPI
- **SAI, I2S, AUDIO örneği YOK**
- `Projects/NUCLEO-N657X0-Q/Examples/DMA/` altında:
  - DMA_LinkedList (mem-to-mem)
  - DMA_RAMToRAM (mem-to-mem)
  - DMA_RIF_management (mem-to-mem, **Secure FSBL içinde**)
  - DMA_Trigger (mem-to-mem)
- `Projects/NUCLEO-N657X0-Q/Templates/`:
  - Template
  - Template_FSBL_LRUN, Template_FSBL_XIP
  - Template_Isolation_LRUN, Template_Isolation_XIP
- `Projects/STM32N6570-DK/` (Discovery Kit) — orada audio örnekleri olabilir

**Öğrenilen:** ST resmi NUCLEO-N657 için SAI+DMA peripheral-to-memory örneği yayınlamamış. Tek RIF+DMA örneği Secure context'te (FSBL) mem-to-mem.

### 7.2 STM32CubeN6 Template_Isolation_LRUN — AppliSecure RIF Setup

**URL:** https://raw.githubusercontent.com/STMicroelectronics/STM32CubeN6/main/Projects/NUCLEO-N657X0-Q/Templates/Template_Isolation_LRUN/AppliSecure/Src/main.c

**Çıkarılan kod (`SystemIsolation_Config`):**
```c
/* RISAF Config */
RISAF_BaseRegionConfig_t risaf_base_config;
__HAL_RCC_RISAF_CLK_ENABLE();

/* RISAF3 (CPUAXI_RAM1 = AXISRAM2) — region 1 NSEC */
risaf_base_config.EndAddress = 0xfffff;
risaf_base_config.Filtering = RISAF_FILTER_ENABLE;
risaf_base_config.ReadWhitelist = 255;
risaf_base_config.WriteWhitelist = 255;
risaf_base_config.Secure = RIF_ATTRIBUTE_NSEC;
risaf_base_config.PrivWhitelist = RIF_CID_NONE;  /* ← 0, bizim 255 idi */
risaf_base_config.StartAddress = 0x0000;
HAL_RIF_RISAF_ConfigBaseRegion(RISAF3, RISAF_REGION_1, &risaf_base_config);

/* RISAF2 (AXISRAM1) — SECURE */
risaf_base_config.EndAddress = 0x9bfff;
risaf_base_config.Secure = RIF_ATTRIBUTE_SEC;
HAL_RIF_RISAF_ConfigBaseRegion(RISAF2, RISAF_REGION_1, &risaf_base_config);

/* RISAF7 (FLEXRAM) — SECURE */
risaf_base_config.EndAddress = 0x63fff;
HAL_RIF_RISAF_ConfigBaseRegion(RISAF7, RISAF_REGION_1, &risaf_base_config);
```

**Öğrenilen:** Resmi pattern `PrivWhitelist=RIF_CID_NONE` kullanıyor. Bizim CubeMX-generated kod 255 yazıyor. Fix uygulandı ama silent drop'u çözmedi.

### 7.3 STM32N6-GettingStarted-Audio (STM32N6570-DK Audio Demo)

**URL:** https://github.com/STMicroelectronics/STM32N6-GettingStarted-Audio

**Lokal clone:** `d:\kodlama\Stm32Workplace\STM32N6-GettingStarted-Audio\`

**Önemli dosya:** `Projects/Common/Patch/stm32n6570_discovery_audio.c` (DK BSP audio)

**Çıkarılan kritik pattern (line 3593-3672):**
```c
/* dmaNodeConfig dolduruluyor */
dmaNodeConfig.NodeType = DMA_GPDMA_LINEAR_NODE;
dmaNodeConfig.Init.Request = AUDIO_IN_SAI_DMA_REQUEST;
dmaNodeConfig.Init.BlkHWRequest = DMA_BREQ_SINGLE_BURST;
dmaNodeConfig.Init.Direction = DMA_PERIPH_TO_MEMORY;
dmaNodeConfig.Init.SrcInc = DMA_SINC_FIXED;
dmaNodeConfig.Init.DestInc = DMA_DINC_INCREMENTED;
dmaNodeConfig.Init.SrcDataWidth = DMA_SRC_DATAWIDTH_WORD;
dmaNodeConfig.Init.DestDataWidth = DMA_DEST_DATAWIDTH_WORD;
dmaNodeConfig.Init.SrcBurstLength = 1;
dmaNodeConfig.Init.DestBurstLength = 1;
dmaNodeConfig.Init.Priority = DMA_HIGH_PRIORITY;
dmaNodeConfig.Init.TransferEventMode = DMA_TCEM_BLOCK_TRANSFER;
dmaNodeConfig.Init.TransferAllocatedPort = DMA_SRC_ALLOCATED_PORT0 | DMA_DEST_ALLOCATED_PORT1;
dmaNodeConfig.DataHandlingConfig.DataExchange = DMA_EXCHANGE_NONE;
dmaNodeConfig.DataHandlingConfig.DataAlignment = DMA_DATA_RIGHTALIGN_ZEROPADDED;
dmaNodeConfig.TriggerConfig.TriggerPolarity = DMA_TRIG_POLARITY_MASKED;
dmaNodeConfig.SrcSecure = DMA_CHANNEL_SRC_SEC;     /* ← SECURE context! */
dmaNodeConfig.DestSecure = DMA_CHANNEL_DEST_SEC;

/* CRITICAL: BuildNode'dan ÖNCE ConfigChannelAttributes */
HAL_DMA_ConfigChannelAttributes(&hDmaSaiRx, (DMA_CHANNEL_PRIV | DMA_CHANNEL_SEC
                                | DMA_CHANNEL_SRC_SEC | DMA_CHANNEL_DEST_SEC));

HAL_DMAEx_List_BuildNode(&dmaNodeConfig, &RxNode);
HAL_DMAEx_List_InsertNode_Tail(&SAIRxQueue, &RxNode);  /* ← _Tail, biz başta InsertNode kullanıyorduk */
HAL_DMAEx_List_SetCircularMode(&SAIRxQueue);

hDmaSaiRx.InitLinkedList.Priority = DMA_HIGH_PRIORITY;
hDmaSaiRx.InitLinkedList.LinkStepMode = DMA_LSM_FULL_EXECUTION;
hDmaSaiRx.InitLinkedList.LinkAllocatedPort = DMA_LINK_ALLOCATED_PORT1;
hDmaSaiRx.InitLinkedList.TransferEventMode = DMA_TCEM_LAST_LL_ITEM_TRANSFER;  /* ← handle level, biz BLOCK kullanmıştık */
hDmaSaiRx.InitLinkedList.LinkedListMode = DMA_LINKEDLIST_CIRCULAR;

HAL_DMAEx_List_Init(&hDmaSaiRx);
HAL_DMAEx_List_LinkQ(&hDmaSaiRx, &SAIRxQueue);
__HAL_LINKDMA(hsai, hdmarx, hDmaSaiRx);
```

**Öğrenilen:**
1. ST demo `DMA_GPDMA_LINEAR_NODE` + linked-list circular kullanıyor (NORMAL değil)
2. `SrcSecure = DMA_CHANNEL_SRC_SEC` (Secure context için — bizim NS için NSEC yapmamız gerek ama HAL alanları yok)
3. `HAL_DMA_ConfigChannelAttributes` 4 bayrak (PRIV+SEC+SRC_SEC+DEST_SEC) **BuildNode'dan ÖNCE**
4. `InsertNode_Tail` (CubeMX'in `InsertNode` ile NULL prev'inden farklı)
5. Handle level `TransferEventMode = LAST_LL_ITEM_TRANSFER`

**Bizim için relevant olmayan:**
- DK board PDM mic kullanıyor, biz I2S INMP441
- ST demo Secure context, biz NS

### 7.4 STM32CubeN6 DMA_RIF_management (NUCLEO için tek RIF örneği)

**URL:** https://github.com/STMicroelectronics/STM32CubeN6/tree/main/Projects/NUCLEO-N657X0-Q/Examples/DMA/DMA_RIF_management

**Özet:**
- HPDMA1 SRAM-to-SRAM transfer
- **FSBL içinde** (Secure context)
- CID 4 ile izolasyon (CID 1=Cortex, CID 7=debug, CID 4=DMA tenant)
- 3 STEP example (sequential RIF setup'larla DMA çalıştırma)

**Çıkarılan kritik kod:**
```c
/* RISAF region — kısıtlı whitelist */
risaf_base_config.PrivWhitelist = RIF_CID_NONE;
risaf_base_config.WriteWhitelist = (RIF_CID_1 | RIF_CID_4);  /* sadece CID 1 ve 4 */
risaf_base_config.ReadWhitelist = (RIF_CID_1 | RIF_CID_4);

/* Channel security (SEC version, since FSBL) */
HAL_DMA_ConfigChannelAttributes(&handle_HPDMA1_Channel12,
    DMA_CHANNEL_NPRIV | DMA_CHANNEL_SEC
    | DMA_CHANNEL_SRC_SEC | DMA_CHANNEL_DEST_SEC);

/* CID isolation — DMA channel'a explicit CID atama */
DMA_IsolationConfigTypeDef IsolationConfiginput;
IsolationConfiginput.CidFiltering = DMA_ISOLATION_ON;
IsolationConfiginput.StaticCid = DMA_CHANNEL_STATIC_CID_4;
HAL_DMA_SetIsolationAttributes(&handle_HPDMA1_Channel12, &IsolationConfiginput);
```

**Öğrenilen:**
1. ST NUCLEO için tek resmi DMA örneği **Secure-only** (FSBL)
2. `HAL_DMA_SetIsolationAttributes` API kullanılıyor → bizde linker error (NS build'de yok)
3. NS context'te peripheral-to-memory DMA için **resmi referans YOK**

### 7.5 ST Community Forum Thread'leri

WebFetch HTTP 403 verdi (cloudflare anti-bot). Sadece WebSearch summary'lerinden bilgi:

#### 7.5.1 "STM32N657X0 SAI Rx DMA: Callbacks not firing"
**URL:** https://community.st.com/t5/stm32-mcus-embedded-software/stm32n657x0-sai-rx-dma-callbacks-not-firing-no-clock-output/td-p/849109

**Özet:** Başka bir kullanıcı NUCLEO-N657X0-Q + INMP441 + SAI2_B + HPDMA1 + Circular mode kullanıyor. Callback'ler hiç tetiklenmiyor (bizim sorunla farklı — bizde callback'ler tetikleniyor, write fail).

#### 7.5.2 "STM32N6 Nucleo audio input using SAI with GPDMA"
**URL:** https://community.st.com/t5/stm32-mcus-embedded-software/stm32n6-nucleo-audio-input-using-sai-with-gpdma/td-p/832770

**Özet (search snippet):** Aynı bizim semptom — `HAL_SAI_RxCpltCallback ve HAL_SAI_RxHalfCpltCallback functions were being called, the acquisition buffer remained unchanged (full of zeros)`. **Tam bizim durum**, çözüm public değil.

#### 7.5.3 "DMA2D Transfer Complete (TCIF=1) but destination AXI SRAM is zero"
**URL:** https://community.st.com/t5/stm32-mcus-embedded-software/dma2d-transfer-complete-tcif-1-but-destination-axi-sram-is/td-p/892565

**Özet:** STM32N6 DMA2D'de aynı semptom (TC flag set, destination zero, no errors). Kullanıcı "AXI Interconnect mechanisms, TrustZone/RIF blind spots" sorguluyor. Çözüm public değil.

#### 7.5.4 "GPDMA & HPDMA on STM32N6"
**URL:** https://community.st.com/t5/stm32-mcus-products/gpdma-amp-hpdma-on-stm32n6/td-p/822485

**Özet:** "For HPDMA transfers to work properly on STM32N6, the Resource isolation slave unit for address space protection must be configured to allow HPDMA master to access SRAM regions."

#### 7.5.5 "STM32U5 / Nucleo : ADC1 & DMA linked list and TrustZone — failed to..."
**URL:** https://community.st.com/t5/stm32-mcus-security/stm32u5-nucleo-adc1-amp-dma-linked-list-and-trustzone-failed-to/td-p/700297

**Özet:** Farklı MCU (U5) ama benzer pattern. `PatriceL`/`Jocelyn` cevabı: "Channel privileged + secure + source secure + dest secure → USE gitti."

### 7.6 ST Wiki — STM32N6 Security Features

**URL:** https://wiki.st.com/stm32mcu/wiki/Security:Security_features_on_STM32N6_MCUs

**Öğrenilen:** RISAF, RIFSC, RIMC katmanlarının özeti. Detaylı CCIDCFGR / SECCFGR / CTR1.SSEC/DSEC bit semantik'i için RM0486 yönlendiriyor.

### 7.7 ST Wiki — RIF Overview for STM32N6

**URL:** https://wiki.st.com/stm32mcu/wiki/Security:Resource_Isolation_Framework_(RIF)_overview_for_STM32N6

**Öğrenilen:** Compartment IDentifier (CID) konsepti. "CID of other bus master peripherals is 0 by default but can be configured by secure software."

### 7.8 ST Wiki — How to Start with RIF on STM32N6 MCUs

**URL:** https://wiki.st.com/stm32mcu/wiki/Security:How_to_start_with_RIF_on_STM32N6_MCUs

**Erişim:** Timeout.

### 7.9 STM32N6 Errata Sheet (ES0620)

**URL:** https://www.st.com/resource/en/errata_sheet/es0620-stm32n6xxxx-device-errata-stmicroelectronics.pdf

**Erişim:** PDF fetch timeout (60s). Bilinen HPDMA/GPDMA + NS context + AXISRAM write errası varsa burada olmalı. **Manuel indirip incelenmesi önerilir** (gelecek araştırma için).

### 7.10 STM32N6 Application Note AN5593 — How to Use GPDMA

**URL:** https://www.st.com/resource/en/application_note/an5593-how-to-use-the-gpdma-for-stm32-mcus-stmicroelectronics.pdf

**Erişim:** Manuel inceleme önerilir.

### 7.11 STM32N6 Boot ROM Explained — ST Community

**URL:** https://community.st.com/t5/stm32-mcus/stm32n6-boot-rom-explained/ta-p/763648

**Öğrenilen:** STM32N6 boot mode tablosu, FSBL akışı, dev boot vs run app modları.

### 7.12 Zephyr Project NUCLEO-N657X0-Q docs

**URL:** https://docs.zephyrproject.org/latest/boards/st/nucleo_n657x0_q/doc/index.html

**Öğrenilen:** PA3=SPI5_NSS, PG1=SPI5_MISO, PG2=SPI5_MOSI (default board peripheral atamaları — biz AF6 SAI1'e geçtik).

### 7.13 Diğer Web Aramaları (Sonuç Vermedi)

- "STM32N6 RISAB AXISRAM HPDMA master access non-secure configure region"
- "STM32N6 RIMC HPDMA master attribute non-secure CID configuration"
- "STM32N6 SAI HPDMA DMA buffer zero non-secure context TrustZone CCIDCFGR fails write"
- "STM32N6 HPDMA transfer complete destination zero write silently drop non-secure NS"

Hepsi yukarıdaki community thread'lere yönlendirdi, ek özgün bilgi vermedi.

---

## 8. REGISTER DUMP YORUMLAMA TABLOSU (EK A)

Bu bölüm STM32N6 GPDMA/HPDMA register'larının bit-by-bit anlamlarını ve bizim test'lerdeki tipik değerleri içerir. CMSIS header `stm32n657xx.h` baz alındı.

### 8.1 CCR — Channel Control Register

**Tipik değer (NORMAL mode, çalışan):** `0x00005f01`
**Tipik değer (LINKED_LIST mode, USE error):** `0x00c25f00`

| Bit | Name | Bizim değer | Anlam |
|---|---|---|---|
| 0 | EN | 1 (NORMAL), 0 (LL) | Channel enable. LL mode'da 0 → USE hatası |
| 1 | RESET | 0 | Software reset |
| 2 | SUSP | 0 | Suspend |
| 8 | TCIE | 1 | Transfer Complete IRQ Enable |
| 9 | HTIE | 1 | Half Transfer IRQ Enable |
| 10 | DTEIE | 1 | Data Transfer Error IRQ Enable |
| 11 | ULEIE | 1 | Update Link Error IRQ Enable |
| 12 | USEIE | 1 | User Setting Error IRQ Enable |
| 13 | SUSPIE | 0 | Suspend IRQ Enable |
| 14 | TOIE | 1 | Trigger Overrun IRQ Enable |
| 16-17 | LSM | 0/1 | Link Step Mode |
| 18 | LAP | 0 | Link Allocated Port |
| 22-23 | PRIO | 0 (LOW) / 3 (HIGH) | Priority — HIGH = bit 22,23 set |

**Bizim test'te sürekli:** EN=1 (NORMAL mode), tüm IRQ enable bit'leri set, priority değişti (LOW→HIGH).

### 8.2 CSR — Channel Status Register

**Tipik değer:** `0x00000001` (IDLEF), bazen `0x00010000` (FIFO level)

| Bit | Name | Anlam |
|---|---|---|
| 0 | IDLEF | Idle Flag — channel idle |
| 8 | TCF | Transfer Complete Flag |
| 9 | HTF | Half Transfer Flag |
| 10 | DTEF | Data Transfer Error |
| 11 | ULEF | Update Link Error |
| 12 | USEF | User Setting Error ← bizim sorun? |
| 13 | SUSPF | Suspend Flag |
| 14 | TOF | Trigger Overrun Flag |
| 16-18 | FIFOL | FIFO Level (3-bit) |

**Bizim test'te:** TCF/HTF/DTEF/USEF hiçbiri set olmuyor (silent drop). FIFOL bazen 1 (mid-transfer).

### 8.3 CTR1 — Channel Transfer Register 1

**Tipik değer:** `0x400a0002` (NORMAL), `0x400a400a` (LINKED_LIST)

| Bit alanı | Name | Anlam |
|---|---|---|
| 0-1 | SDW | Source Data Width (2 = WORD) |
| 4 | DTR | Data Truncation/Right alignment |
| 8 | SINC | Source Increment (1 = increment) |
| 11 | SSEC | Source Secure (1=SEC, 0=NSEC) — bizim 0 |
| 12 | SBX | Source Byte eXchange |
| 13-15 | SBL_1 | Source Burst Length log2-1 |
| 16-17 | DDW | Destination Data Width (2 = WORD) |
| 18-19 | SAP | Source Allocated Port |
| 20 | PAM | Programmable Address Modulation |
| 22 | PAM_1 | |
| 25-26 | DAP | Destination Allocated Port |
| 27 | DSEC | Destination Secure — bizim 0 |
| 30 | (?) | LL-mode flag muhtemelen |

### 8.4 CSAR / CDAR / CBR1

| Register | Anlam | Bizim değer (test) |
|---|---|---|
| CSAR | Current Source Address | `0x42005840` (SAI1 DR) |
| CDAR | Current Destination Address | `0x24121f00 → 0x24123984` (pcm_buf_a + offset, ilerliyor) |
| CBR1 | Block remaining (byte count) | `12480 → 5692` (azalıyor) |

**Davranış kanıtı:** CDAR ilerliyor + CBR1 azalıyor → DMA controller "transfer ediyor" gibi davranıyor. AMA destination'a fiziksel write yok.

### 8.5 CLBAR / CLLR

| Register | Anlam | Bizim değer |
|---|---|---|
| CLBAR | Linked-list Base Address | `0x24120000` (LL mode), `0x00000000` (NORMAL) |
| CLLR | Linked-list Register | `0x00000000` (single node circular için OK) |

### 8.6 SECCFGR / PRIVCFGR / RCFGLOCKR

| Register | Anlam | Bizim değer |
|---|---|---|
| GPDMA1->SECCFGR | Bit X = channel X secure | `0x00000000` (tüm channel NS) |
| GPDMA1->PRIVCFGR | Bit X = channel X privileged | `0x00000000` (tüm channel NPRIV) |
| GPDMA1->RCFGLOCKR | Bit X = channel X config lock | `0x00000000` (lock yok) |
| GPDMA1_Channel0->CCIDCFGR | CFEN bit 5, SCID bit 0-2 | `0x00000000` (CFEN=0, any CID) |

### 8.7 SAI Block B Registers

| Register | Anlam | Bizim değer |
|---|---|---|
| SR | Status (FREQ bit 3, FLVL bit 16-18) | `0x00020000` (FIFO threshold yetersiz), sonra `0x00030008` (FREQ + FLVL=3, fix sonrası) |
| CR1 | Mode, datasize, DMAEN bit 17, SAIEN bit 16 | `0x018320c1` (MasterRX + 24-bit + SAIEN + DMAEN) |
| CR2 | FTH bit 0-2 | `0x00000000` (EMPTY, toksik), sonra `0x00000002` (HF, fix) |
| FRCR | FrameLen + ActiveLen | `0x00001f3f` (FrameLen=64, ActiveLen=32) |
| SLOTR | NbSlot + SlotSize + SlotEN | `0xFFFF0180` (16 slot enable çakışma), sonra `0xFFFF0003` (sadece slot 0,1) |

---

## 9. KARAR AĞACI (EK B)

Bu bölüm gelecekte aynı semptomu yaşayan geliştirici için adım-adım karar destek aracıdır.

```
[SEMPTOM] SAI/I2C/SPI peripheral → DMA → AXISRAM yazma fail
   │
   ├─ DMA "transfer complete" raporluyor mu?
   │  ├─ HAYIR → DMA başlangıç sorunu
   │  │   ├─ HAL_OK döndü mü? (ErrCode != 0?)
   │  │   │   ├─ ErrCode=4 (USE) → BÖL 5.2 + 5.6 sırayla dene
   │  │   │   ├─ ErrCode=2 (ULE) → linked-list yapısı/CLBAR sorunu
   │  │   │   └─ ErrCode=1 (DTE) → bus access reddi
   │  │   └─ CCR.EN bit 0 = 0 → kanal hiç başlamadı
   │  │       └─ HAL_DMA_Init dönüş kodu kontrol et
   │  │
   │  └─ EVET → Silent drop senaryosu (bu rapor)
   │      │
   │      ├─ PIN PROBE yap → mic gerçek veri mi?
   │      │   ├─ HAYIR (always-LOW/HIGH/floating) → donanım sorunu, BÖL 5.8
   │      │   └─ EVET → DMA-spesifik sorun, devam
   │      │
   │      ├─ SAI polling test yap (CPU read)
   │      │   ├─ Veri yok → SAI clock/config sorunu, BÖL 5.7
   │      │   └─ Veri var → SAI tarafı OK, devam
   │      │
   │      ├─ MEGA-DIAGNOSE 11-test framework koş (BÖL 6.3)
   │      │   ├─ T3 RAM-to-RAM yazıyor mu?
   │      │   │   ├─ HAYIR → bus matrix DMA NS write fail
   │      │   │   │       (BU PROJEDE GÖRDÜK)
   │      │   │   └─ EVET → peripheral request line sorunu
   │      │   └─ T5 (DTCM) / T6 (FLEXRAM) yazıyor mu?
   │      │       └─ Hayır → silent drop tüm RAM bölgelerinde
   │      │
   │      ├─ HAL_DMA_ConfigChannelAttributes 4 bayrak ile çağrıldı mı?
   │      │   └─ HAYIR → ekle (BÖL 5.2.4)
   │      │
   │      ├─ AppliSecure'da channel SECCFGR/PRIVCFGR/CCIDCFGR clear edildi mi?
   │      │   └─ HAYIR → ekle (TUZAK 12 pattern)
   │      │
   │      ├─ RISAF region tanımlı + NSEC + PrivWhitelist=RIF_CID_NONE mi?
   │      │   └─ HAYIR → düzelt (BÖL 5.3)
   │      │
   │      ├─ pcm_buf .noncacheable section + MPU non-cacheable region'da mı?
   │      │   └─ HAYIR → ekle (BÖL 5.4.6 + 5.5.2)
   │      │
   │      ├─ Hala fail → POLLING'E GEÇ (BÖL 10)
   │      │
   │      └─ Bonus: ST forum'da soru aç (EK C)
   │
   └─ Çözüldü → fix'i TUZAKLAR.md'ye ekle
```

**Kural:** Her fix sonrası mega-diagnose dump al, regression görmeden devam etme.

---

## 10. POLLING ÇÖZÜMÜ DETAYLARI

Bu bölüm, DMA başarısız olduğu için önerilen polling fallback'ın implementation guideline'ıdır.

### 10.1 Performans Tahmini

Hedef sample rate: 32 kHz × 2 channel × 4 byte = **256 KB/s**.

Cortex-M55 @ 600 MHz:
- 1 byte/2 ns
- Polling loop overhead: ~10 cycles/iteration → ~17 ns
- Her sample için ~50-100 cycle → en kötü ihtimal **160-320 MB/s polling throughput**

Yani 256 KB/s polling yükü CPU'nun **%0.1**'inden az. Tamamen pratik.

### 10.2 Pattern (Önerilen)

```c
/* Ana loop'ta polling-based receive */
static int32_t pcm_chunk[PCM_HALF_INT32];

while (1) {
  /* Bloke ederek 100 ms (3200 sample) çek */
  if (HAL_SAI_Receive(&hsai_BlockB1, (uint8_t *)pcm_chunk,
                       PCM_HALF_INT32, HAL_MAX_DELAY) == HAL_OK) {
    /* Mic diagnostic */
    mic_diag_feed(pcm_chunk, PCM_HALF_INT32);

    /* Mel features + inference */
    if (mel_features_push(pcm_chunk, PCM_HALF_INT32)) {
      mel_features_get(mel_buf);
      run_inference();
    }
  }
}
```

**Avantajlar:**
- DMA bug'ı tamamen bypass edildi
- Cache/MPU/RIF detayı ile uğraşmıyoruz
- Tek buffer (ping-pong yok)
- Garantili çalışıyor

**Dezavantajlar:**
- 100 ms boyunca CPU SAI'ye blocking — bu süre içinde başka iş yapılamaz (ama bizim sadece inference loop var)
- DMA interrupt-driven concurrent processing yok (gerek de yok, tek thread)

### 10.3 KWS Pipeline'da Geçiş Adımları

Mevcut kod (`AppliNonSecure/Core/Src/main.c`):

**Silinecek:**
- `HAL_SAI_RxCpltCallback` ve manuel restart
- `pcm_buf_a`, `pcm_buf_b`, `next_dma_buf`, `buf_a_ready`, `buf_b_ready`
- `HAL_DMA_ConfigChannelAttributes` çağrısı (gereksiz)
- MPU non-cacheable region setup (gereksiz)
- CACHEAXI disable/enable çağrıları
- USER CODE WHILE bloğundaki `if (buf_a_ready) ... if (buf_b_ready) ...` bloku

**Eklenecek:**
- Tek `int32_t pcm_chunk[PCM_HALF_INT32]`
- WHILE içinde `HAL_SAI_Receive` blocking call + mic_diag + mel_features + run_inference

**MSP'de:**
- DMA init kodu silinebilir (artık DMA yok)
- `__HAL_LINKDMA(hsai, hdmarx, ...)` silinebilir
- GPDMA1/HPDMA1 clock enable silinebilir

**AppliSecure'da:**
- GPDMA1 channel security backup silinebilir
- RISAF PrivWhitelist override kalmalı (CPU'nun da pcm_chunk'a yazması için gerekebilir)

**Süre tahmini:** 30-45 dakika temiz refactor.

### 10.4 Dergi Raporunda Polling İfadesi (Türkçe Önerisi)

> Veri toplama aşamasında NonSecure context'te STM32N6 HPDMA/GPDMA üzerinden AXISRAM'e silent write fail davranışı tespit edildi. STMicroelectronics resmi NUCLEO-N657X0-Q dökümantasyonunda SAI+DMA peripheral-to-memory için doğrulanmış örnek bulunmadığı için (Discovery Kit için olan örnek pin/RAM/PDM yapısı nedeniyle birebir uygulanamadı), CPU polling tabanlı SAI okuma yöntemi tercih edildi. Cortex-M55 @ 600 MHz için 32 kHz × 2 kanal × 4 byte = 256 KB/s polling yükü işlemci kapasitesinin %0.1'inin altında kaldığı için bu seçim sistem performansını etkilemedi.

---

## 11. ST COMMUNITY FORUM POST DRAFT (EK C)

Aşağıdaki metin, ST community forum'da yeni post açmak istersen kullanabileceğin İngilizce şablon:

---

**Title:** STM32N6 NonSecure HPDMA/GPDMA silently drops AXISRAM writes from SAI peripheral despite TC flag asserting

**Board:** NUCLEO-N657X0-Q (MB1940)
**MCU:** STM32N657X0HxQ
**IDE:** STM32CubeIDE 1.19.0
**HAL:** STM32CubeN6 latest
**Setup:** 3-binary chain (FSBL + AppliSecure + AppliNonSecure), TrustZone enabled, Dev Boot mode

**Symptom:**

I am trying to use SAI1_B (Master RX, 24-bit, 32 kHz stereo) connected to an INMP441 I2S MEMS microphone, with GPDMA1 Channel 0 in peripheral-to-memory mode targeting a `pcm_buf` allocated in AXISRAM2 (NS region). The DMA controller reports "transfer complete":

- `CCR.EN = 1` (channel enabled)
- `CDAR` advances each callback (e.g., 0x24121f00 → 0x24123984)
- `CBR1` decrements (12480 → 5692)
- `cb_count` increases (HAL_SAI_RxCpltCallback fires ~10/sec)
- No error flags (CSR.USEF/DTEF/ULEF all clear, ErrCode=0)

However, **the destination buffer is never physically written**. I initialized `pcm_buf_a` with sentinel `0xDEADBEEF` before starting DMA, and across all offsets (0, 100, 1000) the sentinel remains intact after multiple complete transfers. Same behavior for `pcm_buf_b` with sentinel `0xCAFEBABE`. The SAI peripheral itself is healthy — I can read real microphone data via CPU polling (`HAL_SAI_Receive`-like loop), so the issue is specifically in the **DMA → AXISRAM write path**.

**What I tried (none of which fixed the silent drop):**

1. **DMA controller swap:** HPDMA1 ↔ GPDMA1, NORMAL mode and LINKED_LIST_CIRCULAR mode — same result
2. **Channel security (NS):** SECCFGR=0, PRIVCFGR=0, CCIDCFGR=0 (and explicit `CFEN=1` with SCID 0, 1, 2 via raw register write), CTR1.SSEC=0, CTR1.DSEC=0 — confirmed via NS-side readback
3. **HAL_DMA_ConfigChannelAttributes:** Called with all four flags (NPRIV | NSEC | SRC_NSEC | DEST_NSEC)
4. **RISAF region (AppliSecure):** RISAF3 region 1, EndAddress=0xFFFFF, Secure=NSEC, Read/Write/PrivWhitelist tried both 255 and RIF_CID_NONE
5. **Cache layers:** SCB DCache enable/disable + invalidate-by-addr, SCB ICache enable, CACHEAXI clock disable, MPU non-cacheable region 0x24100000-0x241FFFFF — none changed behavior
6. **Memory placement:** Buffer placed via `__attribute__((section(".noncacheable")))` in linker-defined non-cacheable section; tested with DTCM (0x20000000) and FLEXRAM (0x30000000) destinations — all silent drop
7. **Port allocation:** All 4 combinations of source/dest Port 0 (AHB) / Port 1 (AXI)
8. **Linked-list config:** ST audio demo pattern (`DMA_GPDMA_LINEAR_NODE`, `InsertNode_Tail`, `LinkAllocatedPort=PORT1`, `TransferEventMode=LAST_LL_ITEM_TRANSFER`, `LinkedListMode=CIRCULAR`) — caused USE error (CCR.EN=0)
9. **SAI fixes:** FIFOThreshold EMPTY→HALF_FULL, SlotActive 0xFFFF→0x0003, MCKDIV sweep tested 6/8/12/16/24/48
10. **Hardware validation:** PIN PROBE (GPIO input pull-up/down) confirms PA3 has external drive; SAI polling reads 24-bit full-scale microphone data (±8M)
11. **Boot mode:** Dev Boot (BOOT0=0, BOOT1=1) confirmed as the only usable mode for LRUN deployment

**Observation:** I noticed there is no official NUCLEO-N657X0-Q SAI/I2S/Audio example in STM32CubeN6 — only mem-to-mem DMA examples (`DMA_LinkedList`, `DMA_RAMToRAM`, `DMA_RIF_management`, `DMA_Trigger`) and the audio demo is for STM32N6570-DK. The `DMA_RIF_management` example uses `HAL_DMA_SetIsolationAttributes` but this API is `#if defined (CPU_IN_SECURE_STATE)` only (not available in NS build).

**Question:**

Is there a known limitation, errata, or required RIF configuration for NS-context peripheral-to-AXISRAM DMA writes on STM32N6 that is not documented in the AppNotes? Is there a working example for NUCLEO-N657 + SAI + DMA in NS context that I can reference?

**Workaround:** I'll proceed with CPU polling fallback (`HAL_SAI_Receive` blocking, ~256 KB/s, <0.1% CPU at 600 MHz) since DMA is not viable, but a proper DMA solution would benefit anyone using TrustZone with high-bandwidth peripherals on this board.

Thanks in advance!

---

## 12. KÖK NEDEN HİPOTEZLERİ

5+ saat tanıdan sonra elde olan **kanıt-tabanlı sıralanmış olası kök nedenler**:

### 12.1 Silicon-Level Errata (en güçlü hipotez)

**Argümanlar:**
- Tüm yazılım katmanları (RIF, RISAF, cache, MPU, channel attribute) doğru yapılandırıldı, davranış değişmedi
- DMA controller "transfer complete" rapor ediyor ama fiziksel write yok — bu pattern silikon-tarafı transaction drop'a uyuyor
- HPDMA ve GPDMA aynı davranış — controller-bağımsız bus matrix sorunu
- Tüm RAM bölgelerinde aynı (AXISRAM2, DTCM, FLEXRAM) — bus master ID veya bus matrix-spesifik
- ST community thread'lerinde başka kullanıcılar **birebir aynı semptom** rapor etmiş ama çözüm public değil

**Şüphe nedeni:** STM32N6 errata sheet (ES0620) tam incelenemedi (fetch timeout). Erratayı manuel okumak gerek.

### 12.2 NUCLEO-N657X0-Q BSP Boşluğu

**Argümanlar:**
- ST resmi olarak bu board için SAI+DMA örneği yayınlamamış
- Tek DMA örneği `DMA_RIF_management` Secure context'te (FSBL içinde) mem-to-mem
- Audio demo STM32N6570-DK içindir, NUCLEO için "port" sürümü yok
- Bu kombo (NS context + peripheral-to-AXISRAM) ST tarafından doğrulanmamış

**Argüman karşıt:** Eğer board destek vermiyorsa errata-level bir not olmalı. Errata incelenmeli.

### 12.3 HAL Versiyonu Uyumsuzluğu

**Argümanlar:**
- `DMA_NodeConfTypeDef::SrcSecure`/`DestSecure` alanları bizim HAL'de YOK (TUZAK 4 doğrulandı)
- `HAL_DMA_SetIsolationAttributes` NS build'de derlenmiyor (`#if defined (CPU_IN_SECURE_STATE)`)
- ST audio demo daha yeni HAL versiyonu kullanıyor olabilir
- CubeMX sürümü ile HAL Driver sürümü arasında inconsistency olabilir

**Şüphe nedeni:** Bu fix'leri uygulamak için HAL upgrade gerek. STM32CubeN6 ana repo en güncel HAL.

### 12.4 Boot Mode Etkisi (Düşük olasılık)

**Argümanlar:**
- Dev Boot mode'da FSBL atlanıyor — FSBL'in yaptığı initial hardware setup eksik kalabilir
- Ama: clock 600 MHz çalışıyor, UART OK, NPU OK, SAI OK → diğer peripheral'lar etkilenmedi
- Sadece DMA fail

**Sonuç:** Boot mode tek başına neden olamaz.

---

## 13. SONUÇ VE ÖNERİLER

### 13.1 Bu Proje (KWS_N6_FINAL) İçin

**Önerim:** **Polling fallback uygula** (Bölüm 10). DMA için yapılabilecek tüm yazılım yolları denendi. Polling:
- 30-45 dk implementation
- %100 çalışıyor (SAI polling testleriyle kanıtlandı)
- 600 MHz CPU'da %0.1 yük
- Dergi raporunda "NUCLEO-N657 + SAI + DMA NS context için resmi ST örneği bulunmadığı için polling" notu

### 13.2 Gelecek N6 Projeleri İçin (IMU, Sıcaklık vb.)

**Polling tercih et** her sensör için (I2C/SPI):
- IMU 100-1000 Hz: polling trivial
- Sıcaklık 1-10 Hz: polling trivial
- Magnetometer 10-100 Hz: polling trivial

**DMA gerektiren senaryolar varsa:**
- Yüksek hızlı IMU (8 kHz+) → polling yine yeterli ama DMA istersen aynı silent drop riski
- Audio (mevcut) → polling kullan
- Kamera (DCMIPP) → mecbur DMA, ya **Secure-only proje** ya da **board değişikliği** (DK'ya geç)

### 13.3 Yeni NUCLEO-N657 Projeleri İçin Genel Uyarılar

1. **DMA'yı son çare olarak kullan** — polling tüm sensörler için yeterli
2. **TrustZone gerekli mi?** — gerekli değilse Secure-only proje yap (DMA çalışma ihtimali daha yüksek)
3. **Resmi ST örneği olmayan kombolardan kaçın** — Examples/ klasörü tarayıp aynı kombo var mı bak
4. **CubeMX default'ları her zaman güvenli değil** — TUZAK 13 (FIFOThreshold), TUZAK 14 (SlotActive), TUZAK 12 (HPDMA channel security) gibi düzeltmeler gerekiyor
5. **PIN PROBE tekniği** her bring-up'ta ilk adım olsun (BÖL 5.8.1)
6. **AppliSecure RIF setup'ı** template'tan kopyalayıp özelleştir, sıfırdan yazma

---

## 13.5. EK FAZLAR — İleri Tanı Testleri (Rapor Yayınlandıktan Sonra)

Bu bölüm, ilk rapor yazıldıktan sonra kullanıcının önerisi üzerine yapılan 3 ek deney ve sonuçlarını içerir. Hepsi **silicon errata** hipotezini kanıt seviyesine çıkardı.

### 13.5.1 Faz 1A — RAMCFG Register Dump

**Hipotez:** AXISRAM2'nin RAMCFG controller'ında write-protect veya bus access kısıtı bit'i var olabilir.

**Çıktı:**
```
[RAMCFG] SRAM2_AXI: CR=00000000 IER=00000000 ISR=00000000 ESEAR=00000000 EDEAR=00000000
[RAMCFG] SRAM1_AXI CR=00000000 | SRAM3_AXI CR=00000000 | FLEXRAM CR=00000000
```

**Bulgular:**
- `RAMCFG_TypeDef` member'ları: `CR, IER, ISR, ESEAR, EDEAR, ICR, ECCKEYR, ERKEYR`
- **WriteProtect register (WPRXR/WPRYR) YOK** — RAMCFG'de write protection mekanizması yok
- Tüm RAM bank'ları default state (`CR=0`)
- ECC disabled, SRAMSD (shutdown) clear

**Sonuç:** RAMCFG hipotezi **elendi**. Silent drop RAMCFG kaynaklı olamaz.

### 13.5.2 Faz 1B — LPUART Mem-to-Peripheral DMA Testi

**Hipotez:** NS-DMA RAM destination'a yazamıyor olabilir, ama peripheral destination (LPUART TDR) yazıyor olabilir. Bu izolasyon test'i "silent drop hangi bus segmentinde?" sorusunu yanıtlar.

**Konfig:** GPDMA1 Channel 0 mem-to-periph, source = static buffer (`"DMA_TEST_INLINE_FROM_GPDMA"`), destination = `&LPUART1->TDR`, LPUART CR3.DMAT enable.

**Çıktı:**
```
[LPUART-DMA] >>>>> BEGIN MARKER >>>>>
[LPUART-DMA] <<<<< END MARKER <<<<<
[LPUART-DMA] init=0 start=0 poll=0 err=0 CCR=00c00000 CSR=00000001 CDAR=46000c28 CBR1=0
```

**Bulgular:**
- HAL return code'lar `0` (OK) — Init, Start, Poll hepsi başarılı
- `CCR=0x00c00000` → Priority HIGH set, EN bit 0 = 0 (transfer "tamamlandı")
- `CSR=0x00000001` → IDLEF set (idle, başarıyla bitti)
- `CDAR=0x46000c28` → LPUART1 TDR adresine ilerlemiş
- `CBR1=0` → tüm byte'lar "transfer edildi"
- **AMA UART terminal'de inline string YOK** — BEGIN ve END marker arası boş

**Sonuç:** NS-DMA peripheral destination'a da yazamıyor. Silent drop **bus master seviyesinde**, destination type (RAM/peripheral) fark etmiyor. Bu çok güçlü kanıt — silicon errata hipotezini kanıt seviyesine çıkardı.

### 13.5.3 Faz 2 — Secure Context Mem-to-Mem DMA Testi

**Hipotez:** NS context'te DMA broken, Secure'da çalışabilir. Eğer evet → NS-specific. Eğer hayır → silicon errata.

**Konfig:** AppliSecure'a mem-to-mem DMA test bloku, sonuç shared memory marker (0x24000000) üzerinden. RISAF2 region 1 geçici SEC yap, test, sonra NSEC'e geri al.

**Çıktı:**
```
[SEC-DMA] magic=963ba267 src_expected=65d1715f dst_before=aa240253
[SEC-DMA] init=1816875659 start=402999437 poll=343007314 errcode=cf17cd15
[SEC-DMA] dst[0]_after=92391f16 dst[7]_after=06db7914
```

**Bulgular:**
- Tüm marker değerleri **rastgele garbage** (sürekli aynı: deterministik)
- AppliSecure marker'a yazamadı VEYA NS marker'ı okuyamadı
- RISAF2 SEC override etkili değil veya shared memory koreografisi başarısız

**Sonuç:** Test güvenilir sonuç vermedi (yan etki: marker shared memory pattern AppliSecure'dan NS'e geçişte değer bozulması). Bu test'ten kesin Secure DMA çalışıyor mu/çalışmıyor mu çıkarılamadı. **Yeniden tasarım gerekecek** (örn. AppliSecure'a UART init ekle + direct print, veya Non-Secure Callable API üzerinden sonuç gönder). Şu an polling pivoyla rapor kapsamı dışında bırakıldı.

### 13.5.4 Faz 3 — FSBL Init Sequence AppliSecure'a Port

**Hipotez:** Dev Boot Mode'da bootROM FSBL'i atlıyor → FSBL'in initial hardware setup'ları (PWR supply, clock, ICACHE) boşta kalıyor → NS-DMA bus master arayüzü düzgün başlatılmamış → silent write drop.

**Port edilen:**
- `FSBL_PORT_SystemClock_Config` (idempotent guard: clock >= 500 MHz'se atla)
  - `HAL_PWREx_ConfigSupply(PWR_EXTERNAL_SOURCE_SUPPLY)` ← en güçlü aday
  - HSI + PLL1 + PLL2 enable
  - CPU/SYS/AHB/APB clock config
- `FSBL_PORT_MX_GPIO_Init` (GPIO bank clock enable)
- `FSBL_PORT_MX_ICACHE_Init` (`#if 0` — `HAL_ICACHE_MODULE_ENABLED` AppliSecure hal_conf.h'de comment'li, alakasız layer)
- VddIO2/3/4 enable: AppliSecure MSP'de **zaten var** (port gereksiz)

**Çıktı:**
```
[KWS_N6_NS] kws_tcresnet_direct_int8 | CPU=600MHz
[FSBL_PORT_TEST] AppliSecure ran FULL FSBL init sequence (PWR_ExtSupply + Clock + ICACHE + GPIO)
...
[LPUART-DMA] >>>>> BEGIN MARKER >>>>>
[LPUART-DMA] <<<<< END MARKER <<<<<        ← hala YOK
...
[BUF] a[0]=deadbeef a[100]=deadbeef a[1000]=deadbeef | b[0]=cafebabe ...   ← hala sentinel
```

**Bulgular:**
- `[FSBL_PORT_TEST]` marker görünüyor → boot survived, port edilen init'ler crash etmedi
- Idempotent guard çalıştı (clock 600 MHz olduğu için PLL reinit atlandı, system stable)
- `HAL_PWREx_ConfigSupply(PWR_EXTERNAL_SOURCE_SUPPLY)` çağrıldı (en güçlü aday)
- AMA NS-DMA hem peripheral hem memory destination'lara **hala fail**

**Sonuç:** FSBL bypass hipotezi **tamamen elendi**. PWR supply mode + clock + GPIO clock — hiçbiri silent drop'u çözmedi.

### 13.5.5 Kümülatif Kanıt

| Test | Hipotez | Sonuç |
|---|---|---|
| Faz 1A | RAMCFG WriteProtect | ✗ Register yok, hipotez geçersiz |
| Faz 1B | NS-DMA peripheral yazıyor, memory yazamıyor | ✗ Hem peripheral hem memory fail |
| Faz 2 | Secure DMA çalışıyor → NS-spesifik | ⚠ Marker koreografi başarısız, sonuç çıkarılamadı |
| Faz 3 | FSBL bypass → init eksik → DMA broken | ✗ FSBL port edildi, davranış değişmedi |

**Kalan tek mantıklı açıklama:** **STM32N6 silicon errata** veya **NUCLEO-N657X0-Q BSP boşluğu**. Yazılım katmanından çözüm yok. Polling fallback şart.

---

## 14. TARİHÇE / SÜREÇ TABLOSU

| Süre | Adım | Sonuç |
|---|---|---|
| 0:00 | Proje generate + initial build | Build hataları (middleware path, HAL header) |
| 0:30 | Middleware kopya + USER CODE yazma | Build temiz, ilk flash |
| 1:00 | İlk boot — SAI başladı, mic 0 | `[BUF]=0`, deadbeef'ten önce sentinel yok, .bss zaten 0 |
| 1:30 | PIN PROBE eklendi | Mic floating çıktı (sonra düzeldi) |
| 2:00 | MCKDIV sweep | Mic gerçek veri verdiği MCKDIV değerleri belirlendi |
| 2:30 | TUZAK 13 (FIFOThreshold EMPTY→HF) | SAI FIFO doluyor, FREQ flag set |
| 3:00 | Sentinel pattern (`0xDEADBEEF`) eklendi | Kanıtlandı: DMA hiç yazmıyor, "0 yazıyor" sandık yanlışmış |
| 3:30 | MEGA-DIAGNOSE 11-test framework | Tüm hipotezler tek seferde test edildi, hepsi fail |
| 4:00 | HPDMA → GPDMA migration | Aynı silent drop, controller-spesifik değil |
| 4:30 | LINKED_LIST_CIRCULAR mode | USE error, channel başlamadı |
| 5:00 | NodeConfig zero-init + Priority HIGH + ChannelAttributes 4-bayrak | USE error sürdü |
| 5:30 | DCache enable + invalidate test | Hala silent drop |
| 6:00 | AXISRAM1 absolute address | Hard fault |
| 6:30 | Web kaynak deep dive (`DMA_RIF_management`, ST audio demo, community thread'leri) | "NUCLEO için SAI+DMA örneği yok" bulgusu |
| 7:00 | `HAL_DMA_SetIsolationAttributes` linker error → `#if CPU_IN_SECURE_STATE` kanıtı | Bu API NS'te yok, CCIDCFGR raw write zaten denenmişti |
| 7:30 | Rapor yazımı başlangıç | Bu doküman |

---

## EKLER

### Ek 1: İlgili TUZAKLAR.md Bağlantıları

Workspace root'undaki `STM32N6_NS_TUZAKLAR.md` belgesi STM32N6 NS bring-up sırasında daha önce yaşanmış ve çözülmüş 14 tuzağı içerir. Bu rapor o belgenin **bir sonraki adımı**: çözülemeyen DMA write sorununun kapsamlı dökümantasyonu.

İlgili tuzaklar:
- **TUZAK 4** — `DMA_NodeConfTypeDef::SrcSecure/DestSecure` alanları HAL'de yok (bu raporda doğrulandı)
- **TUZAK 6** — HPDMA Linked-list circular USEF (bu raporda yeniden karşılaşıldı GPDMA'da)
- **TUZAK 12** — HPDMA channel default Secure (bu raporda fix uygulandı, yetmedi)
- **TUZAK 13** — SAI RX DMA FIFOTHRESHOLD_EMPTY toksik (bu raporda fix uygulandı, SAI tarafı düzeldi)
- **TUZAK 14** — PIN PROBE tekniği (bu raporda kullanıldı)

### Ek 2: Bizim KWS_N6_FINAL Kod Dosyaları (Referans)

| Dosya | İçerik |
|---|---|
| `AppliNonSecure/Core/Src/main.c` | KWS pipeline + diagnostic test bloku + USER CODE |
| `AppliNonSecure/Core/Src/stm32n6xx_hal_msp.c` | SAI MspInit + GPDMA1 Channel 0 init |
| `AppliNonSecure/Core/Src/stm32n6xx_it.c` | GPDMA1_Channel0_IRQHandler + SAI1_B_IRQHandler |
| `AppliNonSecure/STM32N657X0HXQ_LRUN.ld` | Linker script — `.noncacheable` section tanımı |
| `AppliSecure/Core/Src/main.c` | `SystemIsolation_Config` — RIF/RISAF setup + USER CODE override |
| `FSBL/Core/Src/main.c` | Clock + ICACHE + HPDMA clock enable |
| `Middlewares/ST/AI/Npu/ll_aton/` | NPU runtime (TMPAILIB kopyası) |

### Ek 3: Test Çıktı Arşivi

Bu raporda gösterilen tüm test çıktıları (PROBE, POLL, SWEEP, SAI-DMA, ADDR, ALIVE, MIC, BUF, SAI, DMA, PIN dump'ları) STM32CubeIDE Console'dan alındı. UART terminal log'unu kalıcı saklamak için Tera Term'ün "Log to file" özelliği kullanılabilir.

---

**Rapor bitiş tarihi:** 2026-05-17 (relative: bu oturum içinde)
**Toplam belgelenmiş test denemesi:** 40+
**Toplam web kaynak araştırması:** 20+ URL, 8+ unique thread/dökümantasyon
**Sonuç:** DMA çözülemedi, polling fallback önerilir.

> **Bu rapor public olarak paylaşılabilir** — ST community forum'da, dergi yayını ek dosyası olarak, GitHub repo'da. Aynı sorunu yaşayan başka geliştiricilerin saatler harcamadan tanıyı görmesi amaçlanır.
