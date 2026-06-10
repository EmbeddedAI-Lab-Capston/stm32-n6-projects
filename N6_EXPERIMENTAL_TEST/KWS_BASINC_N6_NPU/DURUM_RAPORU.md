# KWS_N6_FINAL — Durum Raporu

Tarih: 2026-05-25 (v2 — kritik yorum revizyonu)
Proje: STM32N6 NUCLEO + INMP441 mikrofon ile Keyword Spotting (12 sınıf)
Model: `kws_tcresnet_direct_int8.tflite` (TC-ResNet, INT8 quantized)

---

## 1. Bağlam ve Hedef

12 sınıflı KWS demo:
`yes, no, up, down, left, right, on, off, stop, go, _unknown_, _silence_`

Pipeline:
```
INMP441 (I2S, 24-bit, 32 kHz)
  → SAI1_Block_B (master RX, FREE_PROTOCOL)
  → CPU polling FIFO (3200 int32 / 50 ms chunk)
  → mel_features.c (decimate 32→16 kHz, FFT 512, 40 mel, dB, CMVN, INT8 quantize)
  → mel_buf[101][40] int8
  → memcpy → NPU input buffer (0x342e6a70)
  → LL_ATON_RT_RunEpochBlock loop
  → NPU output buffer (0x342e6b80, 12 byte softmax-quantized)
  → argmax → label
```

X-CUBE-AI 10.2.0, target `stm32n6`, optimization `n6-allmems-O3`, model fresh CubeMX generate yapıldı, `--cache-maintenance=true`.

---

## 2. H7 vs N6 Farkı

### H7 (STM32H723ZG, kanıtlanmış çalışan)
- Aynı `.tflite` (`kws_tcresnet_direct_int8`)
- X-CUBE-AI 7.x ile CPU SW inference (NPU yok)
- `ai_network_create_and_init` + `ai_network_run` API
- Aynı `mel_features.c`, aynı `mel_coeffs.h`
- I2S2 mikrofon (PB13 SCK, PB15 SD, PB12 WS)
- **Sonuç**: yes/no/up/down vs. kelimelerini yüksek doğrulukla tanıyor. Video kanıtı, benchmark CSV mevcut.

### N6 (NUCLEO-N657X0-Q, mevcut bring-up)
- Aynı `.tflite` X-CUBE-AI 10.2.0 ile **N6 NPU hedefli yeniden compile** edildi
- LL_ATON runtime API
- Weights ve activations npuRAM5'te (`0x342E0000-0x34350000`, 36.876 kB)
- AppliSecure + AppliNonSecure TrustZone
- Aynı `mel_features.c` H7'den kopyalandı
- SAI1_Block_B mikrofon (PG1 SCK, PA3 SD, PG2 WS, AF6)
- **Sonuç**: Pipeline ayakta, NPU "çalışıyor" görünüyor ama **input'u büyük ihtimalle göremiyor** (Bölüm 4.4 ve 6'ya bakınız).

### H7 ile ELENEN ortak noktalar (N6'da da bu yüzden DOĞRU)
H7 aynı dosyaları kullanıp doğru sonuç verdiği için aşağıdakiler kanıtlanmış doğrudur, bunlara bakmaya gerek yok:
- `mel_coeffs.h`: filterbank, hann window, CMVN mean/std
- TC-ResNet quantization parametreleri (`TCRESNET_INPUT_SCALE`, `TCRESNET_INPUT_ZP`)
- Mel buffer layout `[101][40]` row-major (time-major, frame-major)
- Mel preprocessing pipeline (FFT 512, mel filterbank, dB, CMVN, INT8 quantize)

Hata N6'ya özgü: ya **NPU derlemesi** ya da **input'un NPU'ya ulaşması**.

---

## 3. Mevcut Pipeline Durumu

### Çalışıyor ✓

| Bileşen | Kanıt |
|---|---|
| FSBL + AppliSecure | NPU peripheral RIFSC/RIMC NS atanmış, NS context'te çalışıyor |
| SAI clock | BCLK 2.083 MHz, WS 32.55 kHz (target 2.048/32 kHz, %1.6 sapma) |
| SAI register state | `FBOFF=0 SLOTSZ=2 NBSLOT=1 SLOTEN=0003 CKSTR=0` (Philips I2S için doğru) |
| Mic data integrity | `clip=0/800` çoğu PUSH'ta, magnitude konuşmaya göre değişiyor (15k sessiz → 700k yüksek ses) |
| Mono slot routing | R kanal hep 0 (INMP441 SEL=GND, sol slot data) |
| Mel preprocessing | `M` log'ları speech için makul değerler, sessiz/konuşma dynamic range belirgin |
| Buffer adresleri (NOMINAL) | `in_ptr=0x342e6a70` = `addr_base(0x342e0000) + offset_start(27248)` match |
| memcpy CPU-side verify | POST-memcpy first 8 byte = mel_buf first 8 byte, `mismatch=0` — **AMA BU CPU'NUN KENDI VIEW'INDAN, ŞÜPHELI** (Bölüm 6.1) |

### Çalışıyor ama yanıltıcı ⚠️

| Gözlem | Eski yorum (yanlış) | Doğru yorum |
|---|---|---|
| NPU `0xDE` pre-paint'i siliyor | "NPU output'a yazıyor → compute yapıyor" | NPU output'a yazıyor evet, ama compute'un input'u kullandığı anlamına gelmiyor |
| `cycle=9.6M (I1) / 325k (I2+)` | "Cache hot warm-up" | Olası: gerçek compute sadece I1'de, sonraki "compute" stale activation state üzerinde no-op'a yakın |
| L5'te tek seferlik output değişimi | "NPU input'a duyarlı" | Olası: rastgele bir cache line eviction tek bir taze veri sızdırdı; her seferinde olmuyor |

### Çalışmıyor ✗

| Bileşen | Sorun |
|---|---|
| **Model output** | Sessiz ortamda `no=127` stuck. Konuşmada çoğunlukla `_unknown_`. Spesifik kelime tanıma yok. |
| **Input duyarlılığı** | 5 farklı dejenere-olmayan input (0/+100/-100/diagonal/+127) hepsi aynı uniform softmax üretti — **NPU mel verisini görmüyor olabilir** (Bölüm 4.4 — kritik). |

---

## 4. Test Sonuçları ve Bulgular

### 4.1 SAI tarafı — net çözüldü
- Orijinal `[SAI-FIX]` override 1-bit kaydırıyordu → ham sample ya 0x00xxxx ya 0x7Fxxxx zıplıyordu, `clip=800/800`.
- `FSOffset = SAI_FS_BEFOREFIRSTBIT` + `FSDefinition = SAI_FS_CHANNEL_IDENTIFICATION` ile düzeldi.
- `SLOTR` mask bug (LOW 16 bit yazılıyordu, SLOTEN HIGH 16 bit'de) → NBSLOT=0 (1 slot/frame) üretiyordu → `elapsed=98ms`. Mask `(SLOTR & 0x0000FFFFU) | (0x0003U << 16)` ile düzeldi → `elapsed=49ms`.
- `FIFOTHRESHOLD_HF` → `EMPTY` (CPU polling responsiveness).

### 4.2 Mel preprocessing — H7 ile özdeş (artık şüpheli değil)
- Tüm parametreler ve algoritma H7 ile bit-bit aynı.
- H7 aynı dosyalarla doğru çalıştığı için bu tarafta sorun yok.

### 4.3 NPU output yazıyor (ama compute *anlamlı mı* belirsiz)
- Output buffer'a inference öncesi `0xDE` pre-paint, `all_DE=0` her zaman.
- NPU buffer'a *bir şey* yazıyor — ama yazdığı şey input'a göre değişmiyor (4.4'e bakınız).

### 4.4 Mel override testi — KRİTİK YENİDEN YORUMLAMA

5 farklı sabit pattern denendi: `mel=0`, `+100`, `-100`, **diagonal pattern (her satır farklı)**, `+127`.

**5'inin de output'u: uniform softmax -107 (her sınıf, %8.3 = 1/12)**.

Eski yorumum yanlıştı ("model compute yapıyor, constant input'a uniform cevap normal"). Diagonal pattern dejenere değil, conv+bias+ReLU+Gemm zinciri ondan tipik konuşma mel'inden çok farklı bir logit dağılımı üretmeli. Bu beş input'un hepsi için identical uniform çıktı **NPU'nun bizim memcpy ile yazdığımız mel_buf'u görmediğinin kanıtıdır** — compute yapıyor ama girdideki değişimi okumuyor.

L5'te real mel ile bir kez "_unknown_=53" çıktısı (L1-L4 ve L6+ "no=127") bunu çürütmüyor; tek seferlik bir cache line eviction ile taze verinin sızdığını düşündürüyor.

### 4.5 Asıl soru değişti
Eski: "model neden yanlış tahmin ediyor?"
Yeni: **"mel_buf gerçekten NPU'ya ulaşıyor mu?"**

---

## 5. Denenmiş Yollar (model accuracy'sini değiştirmedi)

### 5.1 NPU cache çağrıları
- `npu_cache_clean_range(in_ptr, ...)` input memcpy sonrası
- `npu_cache_invalidate()` NPU run sonrası
- `npu_cache_clean_invalidate_range` her iki buffer için
- Hiçbiri output'u değiştirmedi
- **Not**: `npu_cache_*` fonksiyonları `npu_cache.c`'de kendi static `hcacheaxi_s` handle'ı üzerinden `HAL_CACHEAXI_Invalidate` çağırıyor. Ama `main.c`'de ayrı bir `hcacheaxi` handle ile `MX_CACHEAXI_Init` da çağrılıyor — **iki HAL handle aynı CACHEAXI peripheral'ı yönetiyor**, state çakışması olabilir (Bölüm 6.1).

### 5.2 Init/DeInit pattern varyasyonları
1. **Per-call Init+DeInit** (mevcut): NPU compute yapıyor, output yazıyor, ama input'a duyarsız (4.4).
2. **Init sıra değişimi** (Init sonrası Buffer_Info): Init/DeInit pool'a dokunmuyor (kod incelemesi), sıra farkı semptomu değiştirmedi.
3. **Boot tek Init + per-call Reset_Network** (KWS_OLARTIKSES_N6 referansı): I2+ cycle=325k, `[A1]` arithacc diagnostic prints I1 dışında düşmedi → `ec_network_init` per-call gerek → Reset yetersiz. Boot Init kaldırıldı, per-call Init+DeInit'e dönüldü.

### 5.3 Test patternleri ve yanılgı
Bölüm 4.4'te detaylandı.

### 5.4 Hardware kontroller
- Mikrofon multimetre ile test edildi (user), çalışıyor.
- SD pin (PA3) AF6 mode, MODER=2, AFRL=6 doğru.
- VDD/GND/L/R SEL bağlantısı KWS_Ses_H7 ile aynı.
- Pinler farklı: H7 PB13/PB15/PB12, N6 PG1/PA3/PG2.

---

## 6. Açık Sorular ve Sıralı Şüpheliler

### 6.1 BAŞ ŞÜPHELI: CACHEAXI koheransı

Hipotez: M55 D-cache `main.c`'de kapatılmış AMA **CACHEAXI birimi açık ve aktif**. `npu_cache_*` ile yönettiğimiz cache ile `MX_CACHEAXI_Init` ile init edilen `hcacheaxi` aynı peripheral ama farklı HAL handle. Eğer CACHEAXI `0x342e0000` bölgesini cache'liyorsa:

- CPU `memcpy(in_ptr, mel_buf, ...)` → CACHEAXI'ye yazılır, fiziksel RAM'e inmez.
- NPU RAM'den okur → **stale veri görür**.
- CPU `memcpy` verify (POST-memcpy okuma) yine CACHEAXI'sinden okur → `mismatch=0` görünür ama gerçekte RAM henüz güncellenmemiş olabilir.
- Sonuç: NPU her seferinde aynı stale activation pool üzerinde compute eder → output sabit, input ignore edilir.
- L5'teki tek seferlik değişim: rastgele cache line eviction taze veri sızdırdı.

Bu hipotez aşağıdakileri açıklıyor:
- ✅ 5 farklı pattern için identical uniform output
- ✅ memcpy verify `mismatch=0` ama input efektif değil
- ✅ L5'in tek seferlik anomali olması
- ✅ "NPU compute yapıyor" (cycles geçiyor, output yazılıyor) ama "input görünmüyor"
- ✅ I1'in farklı output vermesi (boot sırasında CACHEAXI henüz sıcak değil, ilk inference RAM'den okudu)

Hızlı test: `MX_CACHEAXI_Init` çağrısını devre dışı bırak ve model'i tekrar dene. Düzelirse hipotez doğrulandı. Düzelmezse 6.2'ye geç.

Kalıcı çözüm: `HAL_CACHEAXI_CleanByAddr(...)` input memcpy sonrası ve NPU run öncesi (RAM'e flush). `HAL_CACHEAXI_InvalidateByAddr(...)` NPU run sonrası output read öncesi. By-addr varyantı yoksa whole-cache versiyon + `__DSB()`. Kesin API isimleri için `Drivers/STM32N6xx_HAL_Driver/Inc/stm32n6xx_hal_cacheaxi.h` kontrol edilmeli.

**Not**: `0x342e0000`'ın CACHEAXI tarafından gerçekten cache'lendiği %100 emin değil — N6'da AXISRAM bazı alias'lar üzerinden cacheable, bazıları üzerinden değil. "Kapat ve dene" bunu en hızlı şekilde çözer.

### 6.2 İkincil şüpheli: ASYNC mode / Polling karışıklığı
- `.cproject`'te NPU0..NPU3 IRQ NVIC'te enable edilmiş.
- `LL_ATON_RT_MODE` POLLING olarak set edilmiş (mode değişimi sonrası).
- Eğer RunEpochBlock implementation hala ASYNC pattern'i kullanıyorsa, DONE flag'i NPU compute bitmeden dönebilir → output erken okunur.
- Düşük ihtimal; CACHEAXI elenirse bakılır.

### 6.3 Üçüncül şüpheli: NPU compile artefaktları
- X-CUBE-AI 10.2.0 `--optimization 3 --Os --Ocache-opt --Omax-ca-pipe 4` ile compile.
- `--cache-maintenance=true` ile network.c'de implicit cache çağrıları olabilir; ama efektif olup olmadığı belirsiz.
- 6.1 ve 6.2 elenirse `ai_validate_on_target` (X-CUBE-AI built-in validation) ile model bit-bit referansla karşılaştırılır.

### 6.4 Elenen sorular (artık bakma)
- ~~CMVN mismatch~~ → H7 ile aynı dosya, kanıtlanmış doğru
- ~~Tensor layout (NHWC vs NCHW, time-major vs freq-major)~~ → H7 ile aynı memcpy, kanıtlanmış doğru
- ~~DC offset etkisi~~ → H7'de aynı DC vardı, çalışıyordu

---

## 7. Önerilen Ayrıştırıcı Testler (kullanıcının yapacağı)

### Test A — En hızlı doğrulama (10 saniye)
İki ardışık inference: mel_buf'ı önce `memset(-100)`, sonra `memset(+100)`. Output'taki herhangi bir byte değişiyor mu?

- **Değişiyor** → NPU input'u okuyor, sorun başka yerde
- **Değişmiyor** → NPU mel_buf'u görmüyor (6.1 hipotezi güçlenir)

### Test B — CACHEAXI eleme
`MX_CACHEAXI_Init()` çağrısını main.c'de comment'le, yeniden build, çalıştır.

- Model **düzgün** sonuç veriyor → CACHEAXI koherens problemi, 6.1 doğru → kalıcı fix `HAL_CACHEAXI_CleanByAddr/InvalidateByAddr` veya analog
- Model **aynı bozuk** sonuç → CACHEAXI değil, 6.2 veya 6.3'e geç

### Test C — H7'den bilinen-iyi mel injection
H7'de yüksek güvenle "yes" sınıflanan bir inference'ın `mel_out[101][40]` array'ini dump'la (örn. UART hex dump, ~4 KB). N6'da `const int8_t known_yes_mel[101][40]` olarak hardcode et. Inference'tan önce `memcpy(mel_buf, known_yes_mel, sizeof(mel_buf))`. Çalıştır.

- N6 **"yes"** diyor → ses yakalama / preprocessing tarafında sorun (H7 ile özdeş olmasına rağmen). Bu pek beklenmiyor ama net ayrıştırır.
- N6 **garbage** → NPU derlemesi veya input teslimi sorunu (yüksek ihtimalle 6.1).

Bu test ses yolunu inference yolundan tamamen ayırır — sentetik pattern'lerle yapamadığın şey.

### Test D — X-CUBE-AI on-target validation
"Validate on target" özelliği modeli N6 NPU üzerinde çalıştırıp `.tflite` referansıyla nümerik karşılaştırır.

- **Geçer** → NPU derlemesi doğru, hata entegrasyon kodunda (6.1)
- **Kalır** → derleme/quantization sorunu (6.3)

Elle pattern denemekten çok daha kesin.

---

## 8. Veri Noktaları (referans)

- **Mel input örnekleri** (sessiz ortam):
  `M1: min=-77 max=127 mean=-26 first8=[37,15,11,12,11,10,8,9]`
  `M3: min=-45 max=127 mean=13 first8=[24,6,-2,-4,-2,-4,-3,-5]`

- **Model output sessiz ortamda**:
  `yes=-128 no=127 up=-128 down=-128 ... sil=-128` → "no" (yanlış, "_silence_" beklenirdi)

- **Model output güçlü signal'de (L5, tek seferlik)**:
  `yes=-120 no=-127 ... unk=53 ...` → "_unknown_" (%71 confidence)

- **Mel override sonuçları** (5 pattern, hepsi identical):
  `yes=-107 no=-107 up=-107 down=-107 ... sil=-107` → uniform softmax 1/12

- **Cycle counts (per-call Init+DeInit)**:
  I1=9659797 (cold), I2-I5=~325k. **Bu fark CACHEAXI hipotezi ile tutarlı**: I1 RAM'den okurken sonrakiler cached aynı state'i okuyor.

- **NPU memory**:
  weights 26.595 kB (npuRAM5 offset 0..0x6a70), activations 10.281 kB (npuRAM5 offset 0x6a70..0x9390)
  Input buffer offset 27248 (0x6a70), Output buffer offset 27520 (0x6b80)

- **CACHEAXI**:
  Iki ayrı HAL handle:
  - `main.c`: `CACHEAXI_HandleTypeDef hcacheaxi` → `MX_CACHEAXI_Init()` ile init
  - `npu_cache.c`: `static CACHEAXI_HandleTypeDef hcacheaxi_s` → `npu_cache_init()` ile init
  Sonuncusu çağrıldığında peripheral state önceki init üzerine yazılıyor olabilir.
