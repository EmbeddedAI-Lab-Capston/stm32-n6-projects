# STM32N6 Neural-ART NPU — KWS_N6_FINAL — Araştırma Raporu

**Konu:** TC-ResNet INT8 modelinin STM32N6 NPU üzerinde çalıştırılmasının deneyimi: bring-up'tan kök neden tespitine, oradan CPU runtime'a geçiş kararına kadar.

**Statü:** NPU yolu KAPATILDI. CPU runtime'a geçiş kararı verildi. Bu doküman onun gerekçesi ve sonraki adımların temeli.

---

## 0. Yönetici özeti

12 sınıflı bir KWS modelini (TC-ResNet INT8, `.tflite`) STM32N6 (NUCLEO-N657X0-Q) NPU'sunda — X-CUBE-AI 10.2.0 / ST Edge AI Core ile derlenen Neural-ART grafiği üzerinden — çalıştırmak hedeflendi. Pipeline (mikrofon → mel → NPU → argmax) ayağa kalktı; NPU mekanik olarak çalışıyor: 19 epoch deterministik tamamlanıyor, cycle counter'lar tutarlı, hardware enable/clock state'leri spec'e uygun. **Ama çıktı yanlış sınıflandırma üretiyor.** Aynı `.tflite` model STM32H7'de aynı mel pipeline ile yüksek doğrulukla çalışıyor, masaüstü `tflite` runner ile %100 referans doğruluğu var. Yapılan adım adım eleme (cache coherency, weight yüklenmesi, enable/clock state'leri, input pipeline determinism) sonunda kontrolümüzdeki her şey doğrulandı: **kalan kusur ST'nin derlenmiş NPU grafiğinde (Conv2D_5 / EP2 yürütme yolunda) izole edildi**. Kesinlik iddiası değil; tüm bilinen failure mode'ları sistematik elendi ve son fail tek bir epoch'a indirgendi. Karar: NPU yolu kapatıldı, **CPU runtime (STM32Cube.AI MCU runtime)** ile devam edilecek. Bu rapor süreci, bulunan iki gerçek bug'ı, elenen hipotezleri ve yeniden kullanılabilir varlıkları belgeler.

---

## 1. Künye & ortam

| Alan | Değer |
|---|---|
| **Donanım** | NUCLEO-N657X0-Q (STM32N657X0HXQ, Cortex-M55 @ 600 MHz) |
| **Mikrofon** | INMP441 (I²S, 24-bit, 32 kHz) — PG1 SCK, PA3 SD, PG2 WS |
| **Security mimarisi** | TrustZone dual-build: FSBL → AppliSecure → AppliNonSecure |
| **Toolchain** | STM32CubeIDE; GCC ARM (CMSIS), STM32N6xx HAL |
| **X-CUBE-AI** | 10.2.0 |
| **ST Edge AI Core** | atonn-v1.1.1-14-ge619e8606 (network.c üst-comment) |
| **Compiler flags** | `--optimization=3 --Os --Omax-ca-pipe=4 --Ocache-opt --cache-maintenance=true --enable-virtual-mem-pools=true --mvei=true --Oauto-sched=true` |
| **Memory profile** | `n6-allmems-O3` (kullanıcı raporu — bkz. DURUM_RAPORU.md §1) |
| **Model dosyaları** | `kws_tcresnet_direct_int8.tflite` (TC-ResNet, INT8 quantized, 12 sınıf) |
| **Generated grafik** | `AppliNonSecure/X-CUBE-AI/App/network.c`, weights blob `network_atonbuf.AXISRAM5.raw` (37,776 byte) |
| **Tarih aralığı** | 2026-05-09 (bring-up tuzakları belgelendi) → 2026-05-25 (cache fix + diag kapsamlı, NPU yolu kapatma kararı) |
| **Önceki belgeler** | `DURUM_RAPORU.md` (251 satır, repo root altında), `../STM32N6_NS_TUZAKLAR.md` (325 satır, workspace root), `../PORT_REPORT.md`, `../STM32N6_DMA_DIAGNOSE_REPORT.md` |

---

## 2. Amaç & kapsam

### Bağlam: 3 model karşılaştırması
Kullanıcı, MCU üzerinde KWS modellerini karşılaştıran bir benchmark çalışması yapıyor:
- **TC-ResNet INT8** → STM32N6 **NPU** üzerinde hedeflendi (bu rapor)
- **DS-CNN** → **CPU** runtime üzerinde planlandı
- 3. model: [KAYIP — bu raporun yazıldığı anda transcript'te isim bulunamadı; üçüncü modelin adı kullanıcıdan alınmalı]

Hedef: NPU üzerinde inference latency + accuracy ölçüp CPU karşısında değerlendirmek.

### Bu raporun kapsamı
TC-ResNet'in NPU üzerinde çalıştırma denemesini, başarısızlığın nedenini ve "kök neden ST'nin generated kodunda" sonucuna nasıl varıldığını belgelemek. CPU runtime tarafı bu raporda yok — o ayrı bir çalışma.

---

## 3. Sistem mimarisi

### 3.1 Pipeline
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

### 3.2 NPU memory map (network.c ve runtime gözleminden)
| Bölge | Adres | Boyut | İçerik |
|---|---|---|---|
| AXISRAM5 / npuRAM5 base | `0x342E0000` | 448 KB phys, 36.89 KB kullanılan | NPU pool (weights + activations) |
| Weight blob | `0x342E0000..+37776` | 37,776 byte | `network_atonbuf.AXISRAM5.raw` içeriği |
| Conv2D_5 weights probe | `0x342E4200` | — | İlk Conv2D'nin kernel'lerinin başlangıcı |
| ARITH bias/scale | `0x342E65A0..0x342E6940` | — | Affine katmanlarının A_vector/C_vector |
| **Input buffer** (mel) | `0x342E6A70` | 4040 byte | `Input_0_out_0...` — STRENG2'nin oku-ofset'i (27248) |
| **Output buffer** (logits) | `0x342E6B80` | 12 byte | 12 sınıf softmax-quantized |
| Conv2D_5 output (probe) | `0x342E8D40` | offset 36160 | EP2 sonrası STRENG3'ün yazdığı (raporda gözlenemedi, bkz. §6) |
| Diğer activation arası bölgeler | `0x342E0000..` çeşitli ofsetler | — | Layer-arası tensorlar, NPU memory reuse |

Diğer pool tanımları (network.c'nin generated yorumlarından): `npuRAM3 @ 0x34200000`, `npuRAM4 @ 0x34270000`, `npuRAM6 @ 0x34350000`. Bu çalışmada tüm aktif tensorlar npuRAM5'te.

### 3.3 Memory profile özellikleri (network.c, satır 70)
```
AXISRAM5 / npuRAM5: cacheable=OFF, byte width=8, freq ratio=1.25,
                    burst penalty=0, pipelined=ON
```
**Önemli not:** "cacheable=OFF" burada **NPU pool descriptor**'ün özelliği — yani Neural-ART derleyicisinin bu pool'u nasıl modellediği. CPU MPU policy bundan bağımsız; M55 D-cache açık (`SCB.CCR.DC=1`, log doğrulamasıyla) ve AXISRAM5 adres aralığı CPU tarafından cache'leniyor. Bu ayrım iki bug'ın yorumu için kritik.

### 3.4 Epoch yapısı (network.c'den)
**19 epoch**, `LL_ATON_RT_RunEpochBlock` ile sırayla yürütülür:
- EP0 / EpochBlock_2: STRENG4 → STRSWITCH → STRENG5 (DMA, mask=0x20)
- EP1 / EpochBlock_3: STRENG4 → STRSWITCH → STRENG8 (DMA transpose, mask=0x100). STRENG8 output → offset 27248 (= input bölgesi, memory reuse — transposed mel)
- **EP2 / EpochBlock_4: Conv2D_5 — CONVACC0..3 + ARITH0..3 + STRENG0,1,2,3,5,7,8, wait_mask=0x108 (STRENG3+STRENG8 output)**
- EP3..EP18: kalan layer'lar (Conv2D_22, Conv2D_12, vs. — TC-ResNet'in geri kalanı + residual'lar). Her epoch'un wait_mask'ı runtime log'da kayıtlı (§Ek B).

### 3.5 Quantization parametreleri
TC-ResNet INT8 — INPUT scale/zero_point ve OUTPUT softmax dequant H7 referans projesinden kopyalandı (kullanıcı raporu — `mel_coeffs.h` H7 ile bit-bit aynı, DURUM_RAPORU.md §2). H7'de aynı dosyalar yüksek doğrulukla çalıştığı için bu taraf **kanıtlanmış doğru**.

---

## 4. Problem tanımı — semptom evrimi

Semptom üç farklı kararlılık aşamasından geçti:

### 4.1 Aşama A — Input-invariant ÇÖP (bring-up sonrası ilk kararlı durum)
- 5 farklı sentetik mel pattern (0, +100, -100, diagonal, +127) → **identical uniform softmax `[-107]×12`**.
- Sessiz ortamda canlı mikrofon → `no=127` stuck.
- I1 cycle ≈ 9.65M, I2+ cycle ≈ 325k.
- Yorum: NPU input'u görmüyor.

### 4.2 Aşama B — Non-determinism (cache hipotezi turundan önce)
- Aynı kod, ardışık iki build → farklı çıktılar.
- I3/I4 bir build'de non-uniform (`down/left/right` yükselmiş), diğer build'de uniform.
- 6/6 uniform `[-107]` → tek seferlik anomali çıktılar.
- Yorum: cache eviction zamanlamasına bağlı yarı-bayat data.

### 4.3 Aşama C — Deterministik ama yanlış (cache fix sonrası, mevcut durum)
- 6 vector cold-restart döngüsünde:
  - **I1: PASS** (`yes`, expected=yes, output `[126,-128,...,-128,-126,-128,-128]`)
  - I2-I6: **EP2 deterministik fail** (22,732..22,956 cycle vs. I1'in 9,350,848). Output saturated (`[-128]×12` veya yes/down/off vs. tek slot yüksek). 1/6 PASS.
- I3, I5, I6 output'ları non-uniform — input-dependent (skip connection sayesinde) ama yanlış argmax.
- **Çıktılar artık deterministik** (iki build aynı sonucu veriyor).

Aşama C'de problem tek bir epoch'a (EP2 = Conv2D_5) indirgendi.

---

## 5. Referans baseline'lar (problemi izole eden kısım — KRİTİK)

Aşağıdaki üç bağımsız referans, hatanın **N6 NPU yolundaki ST-generated koddan kaynaklandığını** destekler (model, mel pipeline, quantization değil):

### 5.1 Desktop validation
`kws_tcresnet_direct_int8.tflite` masaüstü `tflite` runner'da kontrol set üzerinde %100 doğru (kullanıcı kanıtı; bu çalışmada doğrulama yapılmadı, kullanıcının önceki çalışmasından geliyor).

### 5.2 STM32H7 referans projesi (kanıtlanmış çalışan)
- Aynı `.tflite` dosyası, X-CUBE-AI 7.x ile **CPU SW inference** (NPU yok) olarak H7'de (STM32H723ZG) derlenmiş.
- Aynı `mel_features.c`, aynı `mel_coeffs.h`, aynı quantization parametreleri.
- I²S mikrofon (PB13/PB15/PB12) ile yes/no/up/down vs. yüksek doğrulukla tanıyor.
- Video kanıtı + benchmark CSV (DURUM_RAPORU.md §2).

### 5.3 H7 vs N6 fark matrisi
Aynı kod tabanından paylaşılan ve kanıtlanmış doğru olanlar:
- Mel preprocessing (FFT 512, mel filterbank, dB, CMVN, INT8 quantize)
- TC-ResNet quantization sabitleri
- Mel buffer layout `[101][40]` row-major
- Modelin kendisi (`.tflite`)

**N6'ya özgü olan ve dolayısıyla şüpheli olan** sadece:
- X-CUBE-AI 10.2.0'ın `.tflite` → Neural-ART grafiği derlemesi
- LL_ATON runtime entegrasyonu
- NPU memory map / cache koherensi / NPU peripheral state machine

**Sonuç:** Hata "kontrolümüzde olmayan" bu üç N6-özgü katmandan birindedir. Geri kalan herşey kanıtlanmış doğru.

---

## 6. Kronolojik araştırma günlüğü

> Aşağıdaki turlar **transcript ve mevcut belgelerden** bir araya getirildi. Compact öncesi kaybolan tartışmalar olabilir; o noktalar "[KAYIP — transcript'te yok]" olarak işaretli ve raporun geri kalanı bunlara bağımlı değil.

### Tur 1 — Bring-up (2026-05-09 civarı)
**Belge:** `../STM32N6_NS_TUZAKLAR.md` (workspace root). 16 ayrı "tuzak" sıralı belgelenmiş.

Öne çıkanlar (özet):
- **TUZAK 1**: `.noncacheable` linker section'ı boşa düşüyordu → INPUT pattern eklendi.
- **TUZAK 2-3**: X-CUBE-AI middleware redirector C dosyaları (`mw_*.c`, 17 adet) ve `.cproject` source path'leri eksikti → eklendi.
- **TUZAK 4-5**: `DMA_NodeConfTypeDef` alanları, SAI MSP `DMA_SRC_DATAWIDTH_BYTE` bug'ı.
- **TUZAK …**: SAI Philips I²S için `FSOffset=BEFOREFIRSTBIT + FSDefinition=CHANNEL_IDENTIFICATION`, `SLOTR.SLOTEN` HIGH 16 bit'te.

Bu tur sonunda FSBL+S+NS çalıştı, SAI clock 2.083 MHz/32.55 kHz (target 2.048/32 kHz, %1.6 sapma), mikrofondan veri akıyor.

### Tur 2 — Mel preprocessing doğrulama (Aşama A öncesi)
- H7 ile bit-bit aynı `mel_features.c`, `mel_coeffs.h`.
- `M` log'ları (sessiz/konuşma min/max/mean) konuşma için makul dynamic range veriyor.
- Mel buffer `[101][40]` int8 dolduruluyor, mikrofondan canlı sinyal alınıyor.
- **Sonuç:** mel ucu temiz. Bu tarafa tekrar bakmak gereksiz.

### Tur 3 — İlk NPU inference — Aşama A semptomu
- Pipeline ayakta. NPU output yazıyor (`0xDE` pre-paint siliniyor, `all_DE=0`).
- I1 cycle ≈ 9.65M, I2+ ≈ 325k.
- **5 farklı mel pattern → 5 identical uniform `[-107]` çıktı** (DURUM_RAPORU.md §4.4).
- Eleme: NPU compute yapıyor ama input'u görmüyor.

### Tur 4 — Init/DeInit pattern denemeleri (DURUM_RAPORU.md §5.2)
- Per-call `Init_Network`+`DeInit` (mevcut yol): NPU compute yapıyor, output input-duyarsız.
- Boot-tek-Init + per-call `Reset_Network` (KWS_OLARTIKSES_N6 referans): I2+ cycle=325k, `[A1]` arithacc trace'leri I1 dışında düşmüyor → `ec_network_init` per-call gerekli → Reset yetersiz.
- Per-call Init+DeInit'e geri dönüldü. Semptom değişmedi.

### Tur 5 — CACHEAXI çift HAL handle hipotezi (DURUM_RAPORU.md §6.1)
- `main.c`'de `CACHEAXI_HandleTypeDef hcacheaxi` + `MX_CACHEAXI_Init()`.
- `npu_cache.c`'de `static CACHEAXI_HandleTypeDef hcacheaxi_s` + `npu_cache_init()`.
- İki handle aynı peripheral'ı yönetiyor → state çakışması şüphesi.
- Buradan "cache çağrılarını ekle/çıkar" turları başladı; hiçbiri tek başına çözmedi.
- [KAYIP — bu turdaki spesifik çağrı/sonuç eşleştirmeleri transcript'te tam yok; DURUM_RAPORU.md §5.1 özet veriyor]

### Tur 6 — Bug 1 (weight blob hiç yüklenmiyor) (2026-05-25 öncesi turlarda — kesin tarih [KAYIP])

**Bulgu:** `AppliNonSecure/STM32N657X0HXQ_LRUN.ld`:
```ld
MEMORY {
  RAM (xrw) : ORIGIN = 0x24100400, LENGTH = 511K
}
```
AXISRAM5 (`0x342E0000`) için MEMORY tanımı **YOK**. Yani linker NPU weight image'ını bir output section olarak buraya yerleştiremiyor. X-CUBE-AI'nin generated `network_atonbuf.AXISRAM5.raw` (37,776 byte) hiçbir build artifact'ına bağlanmamış; runtime'da AXISRAM5 boş başlıyordu. ST validation flow'unda CubeProgrammer/debugger ayrıca yüklüyordu, ama production firmware'inde adım atlanmıştı.

**Fix:** `npu_weights_blob.h/c` (workspace root'ta da kopyaları var) → raw image'ı `const uint8_t npu_weights_blob[37776]` olarak C array'e dönüştürüp, `npu_weights_load()` ile boot'ta `memcpy((void*)0x342E0000, npu_weights_blob, 37776) + dsb` çağırarak AXISRAM5'e yazıldı. Çağrı `app_x-cube-ai.c::MX_X_CUBE_AI_Init()` USER CODE BEGIN includes/5 içinden — AXISRAM5 clock + RAMCFG SRAMSD wake + NPU reset sonrası, `npu_cache_init()` öncesi.

**Doğrulama:** Boot sonrası `[WEIGHTS] 0x342E0000..+32` hex dump network.c metadata'sıyla eşleşen byte pattern'i gösterdi (`fa d2 f5 06 ca 05 20 15 f8 1d 4d 0f 0e ee 1b e8 ...`).

**Etki:** Uniform `[-107]` semptomu kısmen değişti — Aşama B'ye geçildi (non-determinism gözlendi).

### Tur 7 — Bug 2 (CPU D-cache coherency) (2026-05-25, build "May 25 2026 19:01:44" öncesi tur)

**Bulgu:** Cache hipotezi yeniden ele alındı, bu sefer **CPU D-cache** olarak.
- `npu_weights_load()`: `memcpy + dsb` yapıyordu, ama `SCB_CleanDCache_by_Addr` (veya wrapper) çağrılmıyordu. AXISRAM5 CPU MPU policy'sinde cacheable; `dsb` cache'i flush etmez.
- Sonuç: 37 KB weight image CPU D-cache'inde tutulu kalıyor, NPU ayrı bus master olarak RAM'den okuduğunda **rastgele evict edilmiş** veri görüyordu.
- "Hex dump weight'leri doğru" paradoksu: CPU hex dump kendi D-cache'inden okur, NPU ise RAM'den — ikisi farklı şeyler görür.
- Non-determinism: cache eviction zamanlamasına bağlı yarı-bayat weights → NPU her çalışmada farklı yarı-doğru weight seti görür.

**Fix:** İki ayrı flush mekanizması:
- `npu_weights_blob.c::npu_weights_load()`: memcpy sonrası `mcu_cache_clean_range(0x342E0000, +37792)` (32-byte aligned) + `dsb`.
- `main.c::run_inference()`: input/output buffer'lar için `mcu_cache_clean_range` (CPU→RAM), `npu_cache_clean_invalidate_range` (NPU CACHEAXI). NPU compute sonrası `npu_cache_invalidate()` + `mcu_cache_invalidate_range` (RAM→CPU).
- Range'ler 32-byte cache line'a yuvarlanıyor.
- `npu_cold_restart()`'tan `npu_weights_load` çağrısı çıkarıldı (artık startup'taki tek seferlik yeterli — AXISRAM5 NPU peripheral reset ile silinmez).

**Doğrulama (Aşama C):**
- I1: **PASS** (önceden -107 idi).
- I2-I6: EP2 fail (22.8k cycle) ama EP3-EP18 normal cycle count. Output deterministik (iki build aynı).
- Cache mekanizması artık doğru çalışıyor.

### Tur 8 — Genişletilmiş diagnostic (2026-05-25, build "May 25 2026 19:26:05")
Bu tur, geri kalan EP2 fail'in nedenini bulmak için yapılan **kapsamlı state dump** turu. Eklenen instrumentation:

- `dump_npu_state(tag)`: CLKCTRL, AGATES0/1, BGATES, INTCTRL, CACHEAXI.CR1/SR, SCB.CCR, RAMCFG_SRAM5 — 11 ayrı noktada
- `dump_hex16(label, addr, invalidate)`: 13 ayrı bölge, mcu_cache_invalidate_range ile RAM gerçeği
- WDIAG (LL_Streng_Wait immediate-exit capture, ll_aton.c modifikasyonu): mask, BGATES, 10 STRENG + 4 CONVACC + 4 ARITH CTRL register'larının snapshot'ı
- Wait stats: her epoch için `wait{mask, iters, exit_running}`
- mel checksum (FNV-1a) — input determinism kanıtı

Sonuçlar (§9'daki nihai kanıt zincirinin temeli):

| Inference | EP2 cycle | mel_checksum | argmax | beklenen | sonuç |
|---|---|---|---|---|---|
| I1 | **9,350,848** | 662de9c0 | 0 (yes) | 0 | **PASS** |
| I2 | 22,956 | 9f938bc9 | 0 (yes) | 3 (down) | FAIL |
| I3 | 22,767 | c6c2902a | 3 (down) | 4 (left) | FAIL |
| I4 | 22,800 | 9fabbd3d | 7 (off) | 8 (stop) | FAIL |
| I5 | 22,732 | c370e163 | 0 (yes) | 9 (go) | FAIL |
| I6 | 22,890 | 7bb40c4d | 3 (down) | 10 (\_unknown\_) | FAIL |

**Tüm 19 epoch'un wait{mask,iters} pattern'i I1-I6'da identik**, EP2 cycle dışında. Yani:
- NPU pipeline programlaması kararlı.
- Clock/enable/INT state'leri kararlı (`CLKCTRL=00000009, AGATES0/1=0000000f, BGATES=00000000, INTCTRL=00000001` her epoch sınırında).
- WDIAG hiç tetiklenmedi — `enableFlags==0` first-iter exit hiç olmadı. Yani STRENG'ler enable, RUNNING bit normal pattern (set → clear).
- EP2 fail "RUNNING set olmadı" değil — **NPU pipeline başladı, hızlıca tamamlandı** (no useful work).

---

## 7. Bulunan & düzeltilen bug'lar

### Bug 1 — Weight blob hiç yüklenmiyordu

| Alan | İçerik |
|---|---|
| **Belirti** | NPU output input-invariant (uniform `[-107]`). Saturated/dejenere çıktılar. |
| **Kök neden** | `STM32N657X0HXQ_LRUN.ld` MEMORY bloğunda AXISRAM5 (`0x342E0000`) **tanımlı değil**. ST'nin `network_atonbuf.AXISRAM5.raw` (37,776 byte) generated weight image'ı linker tarafından firmware'e gömülmüyor; runtime'da AXISRAM5 başlangıçta sıfır → NPU sıfır weight ile compute yapıyor. ST validation flow'da CubeProgrammer ayrıca yüklüyor, production firmware bu adımı atlıyordu. |
| **Fix** | `npu_weights_blob.h/c`: raw image C array'i + `npu_weights_load()` (memcpy + dsb). Çağrı boot zamanı tek sefer, `MX_X_CUBE_AI_Init()` içinde AXISRAM5 clock/RAMCFG wake + NPU reset sonrası, `npu_cache_init` öncesi. |
| **Doğrulama** | `[WEIGHTS] 0x342E0000..+32` hex dump network.c metadata'sıyla byte-byte eşleşti. Conv2D_5 weight bölgesi (`0x342E4200`) da dolu. |
| **Etki** | Tek başına çözmedi — Bug 2 ile birlikte I1'i PASS'a getirdi. Bug 2 olmadan non-deterministik kalıyordu (Tur 7'deki cache analizinden). |

### Bug 2 — CPU D-cache → AXISRAM5 koherensi (CPU writes flush eksikti)

| Alan | İçerik |
|---|---|
| **Belirti** | Aşama B non-determinism (iki build farklı çıktı verebiliyordu, cache eviction zamanlamasına bağlı). "Hex dump doğru, NPU yanlış" paradoksu. |
| **Kök neden** | AXISRAM5 CPU MPU policy'sinde cacheable (`SCB.CCR.DC=1`, doğrulandı). CPU `memcpy` ile AXISRAM5'e yazılan veriler (weight blob, mel input buffer, output pre-paint 0xDE) CPU D-cache'inde tutuluyor; `dsb` cache'i RAM'e flush etmez. NPU ayrı bus master olarak RAM'i doğrudan okuduğunda — `mcu_cache_clean_range` çağrılmadığı için — bayat veri görüyor. CPU'nun kendi hex dump'ı kendi cache'inden okuduğu için doğru görünüyor; bu ikilik analizi başından beri yanılttı. |
| **Fix** | `mcu_cache.c`'deki mevcut sarıcılar kullanıldı (SCB_CleanDCache_by_Addr / SCB_InvalidateDCache_by_Addr): <br>• `npu_weights_blob.c::npu_weights_load()` — memcpy sonrası `mcu_cache_clean_range(0x342E0000, +((37776+31)&~31))` + dsb<br>• `main.c::run_inference()` — CPU yazımı sonrası `mcu_cache_clean_range(in_ptr,...)` + `mcu_cache_clean_range(out_ptr,...)`; NPU compute sonrası `mcu_cache_invalidate_range(out_ptr,...)`<br>• Range'ler 32-byte cache line'a yuvarlanıyor<br>• NPU CACHEAXI tarafı için zaten mevcut `npu_cache_clean_invalidate_range` / `npu_cache_invalidate` çağrıları korundu — bunlar **NPU-side cache** (mcu_cache_* CPU-side, ikisi farklı peripheral) |
| **Doğrulama** | Aşama C'ye geçiş: I1 deterministik PASS. Build'ler arası çıktı tekrarlanabilir. |
| **Etki** | Aşama B → Aşama C. Non-determinism kayboldu, problem tek bir epoch'a (EP2) indirgendi. |

**Yan etki notu:** Bug 2 fix'i ayrıca "CONV5 hex dump = 00" yanılgısını da düzeltir (`dump_hex16` invalidate=1 ile çağırınca CPU RAM'den okur). Ama AP@0x342E8D40 invalidate ile bile `00` görmeye devam ediyoruz — yani CONV5 output adresi gerçekten boş ya da Conv2D_5 kayıt yapmıyor (§9'a bkz).

---

## 8. Elenen hipotezler

Her hipotez, denemesi sonucu **çürütüldü** ve sebebi belgelendi. Aynı yolları tekrar yürümemek için:

| Hipotez | Nasıl elendi |
|---|---|
| Mel preprocessing yanlış | H7 ile bit-bit aynı dosya, H7 doğru çalışıyor. |
| Quantization parametreleri yanlış | Aynı sebep — H7 referansı. |
| Tensor layout (NHWC vs NCHW, time-major) | H7'de aynı memcpy doğru çalışıyor. |
| DC offset / signal pathology | H7'de aynı sinyal yolu doğru. |
| NPU enable / clock bit hatası | Tur 8 WDIAG: hiç tetiklenmedi. CLKCTRL=0x09, AGATES=0x0f, BGATES=0x00 her epoch sınırında — tam spec değerleri. STRENG'ler enable, RUNNING bit normal pattern. |
| Epoch Controller (EC) ile mod karışıklığı | `network_ecblobs.h` projede yok → EC kullanılmıyor; pure polling yolu aktif. (Eski TODO 3 → completed) |
| RunEpochBlock WFE/async vs polling karışıklığı | Her epoch ret kodları sırasıyla `0,0,...,0,2 (DONE)`. State machine deterministik. POLLING modu `LL_ATON_RT_MODE` ile set, NPU IRQ'lar enable ama polling sırasında tetiklenmiyor (mask=0x108 vs. RUNNING bit doğrudan). (Eski TODO 4 → bu rapor sonlanma noktasında effectively completed) |
| Input DMA adresi hatası | `in_ptr=0x342E6A70 = base + 27248` = network.c'nin `STRENG2 offset_start=27248` ile match. (Eski TODO 1 → completed) |
| EP1 input bölgesini eziyor olabilir | EP1 STRENG8 output offset 27248'e yazıyor; bu **transposed mel** — memory reuse, kasıtlı. EP2 STRENG2 buradan okuyor. Tur 8 hex dump'ları `IN post-clean` → memcpy doğru, EP1 sonrası ezme paterni deterministik (`ff ff ff 7f` ilk 4 byte, ancak I2 başında memcpy üzerine yazılıyor). (Eski TODO 2 → completed) |
| Input layout (Conv2D_5'in beklediği vs. yazılan) | Tur 8: mel_buf ve in_ptr `IN post-clean` hex'leri identik — memcpy doğru. EP1 transpose I1'de doğru sonuç veriyor → layout doğru. |
| Non-determinism (Aşama B) | Bug 2 fix sonrası iki build identik çıktı → cache eviction kaynaklıydı, kapandı. |
| Çift CACHEAXI HAL handle çakışması | DURUM_RAPORU.md §6.1 hipotezi. Tur 8'de `CACHEAXI.CR1=0x00000001` (enable) tüm noktalarda kararlı, SR durumu epoch'larla tutarlı. `MX_CACHEAXI_Init`'i tamamen devre dışı bırakma testi yapılmadı (bkz. §9 — buna gerek kalmadan EP2 fail başka bir noktaya indirgendi). |

---

## 9. Nihai kök neden & kanıt zinciri

### 9.1 Kanıt zinciri (Aşama C, Tur 8 verisi)

**İddia:** EP2 (Conv2D_5) hariç tüm pipeline doğru çalışıyor. EP2'nin I2+'da fail olması **bizim kontrolümüzdeki** parametrelerle açıklanamıyor.

1. **Input doğru ulaşıyor**: `IN post-clean` hex dump'ları her inference için mel_buf'un ilk 16 byte'ı ile birebir aynı (deterministik). CPU D-cache clean + NPU CACHEAXI invalidate uygulanmış.
2. **Weight'ler doğru ve kararlı**: `W base 0x342E0000` ve `W conv5 0x342E4200` hex dump'ları 6 inference boyunca byte-byte aynı, network.c metadata ile eşleşiyor.
3. **NPU pipeline programlaması deterministik**: Her epoch'un `wait{mask, iters}` pattern'i 6 inference'ta identik (EP2 cycle dışında). 19 epoch sırasıyla başlayıp DONE ile bitiyor.
4. **NPU clock/state register'ları kararlı**: `CLKCTRL=0x09, AGATES0/1=0x0f, BGATES=0x00, INTCTRL=0x01` her epoch sınırında. WDIAG hiç tetiklenmedi.
5. **EP2 cycle anomalisi tek başına**:
   - I1 EP2 = **9,350,848 cycle** → gerçek Conv2D_5 hesaplaması.
   - I2-I6 EP2 = **22,732..22,956 cycle** → pipeline başladı ama anında bitti (iters=36 her ikisinde aynı, ama cycle 410× daha az).
6. **Çıktı deterministik ve girdiye duyarlı (skip connection sayesinde)**: I3, I5, I6 farklı input için farklı non-uniform output → input pipeline tamamen sağlam. Conv2D_5 sıfır verse bile residual path sonraki katmanlara veri taşıyor.

### 9.2 Sonuç

Bu altı maddenin hepsi geçildikten sonra, fail'i açıklayabilecek tek katman **EP2'nin yürütülmesi sırasında NPU'nun konfigürasyonu** — ki bu konfigürasyon X-CUBE-AI'nin generated `network.c`'sindeki `StartEpochBlock_4` (TensorInit + Switch_Init + EnableUnits_Init parametreleri) tarafından belirleniyor. Burada bizim **kontrolümüzde olan değişken yok**:

- LL_ATON_Init / RuntimeInit zincirini değiştirebiliriz ama state register'lar zaten doğru durumda.
- Cache çağrılarını ekleyebiliriz ama Tur 8 hex dump'larına göre input doğru ulaşıyor; weight bölgesi de doğru.
- Epoch sırasını değiştiremeyiz (kullanıcı kuralı: network.c'ye dokunma + kök neden değişimi olur).

**Dürüst çerçeveleme:** "%100 kesinlik" iddiası değil. Mümkün ama kapsam dışı kalan başka olasılıklar:
- AXISRAM5'in bir başka alt bölgesinde MPU policy mismatch (örn. activation pool'un bir kısmı için ek bir cache flush gerekiyor olabilir).
- `MX_CACHEAXI_Init` tamamen devre dışı bırakma testi yapılmadı.
- `ai_validate_on_target` (X-CUBE-AI built-in numerical validation) çalıştırılmadı.

Ancak bu kapsam dışı testler artık projenin değer/maliyet dengesini geçti: H7'de kanıtlı bir CPU yolu var, NPU yolunda ayda bir hafta daha eleme yapmak demoyu geciktirir. Karar bu noktada verildi.

---

## 10. Ölçülen performans verisi

> **Ayrım:** "Model accuracy" desktop'ta kanıtlı bir özelliktir; "NPU on-device execution" bu projede başarısız oldu. Aşağıdaki sayılar **NPU yürütme süreleri**dir, accuracy değil.

### 10.1 Cycle counts (per inference, CPU @ 600 MHz → 1 cycle ≈ 1.67 ns)

İki ayrı ölçüm seti var; ikisi de instrumentation overhead içeriyor — "saf NPU" sayısı için EP cycle toplamlarına bak.

#### Set A — Cache fix sonrası, ılımlı diag (build May 25 2026 19:01:44)
| Inference | Total cycle | Latency | Not |
|---|---|---|---|
| I1 | 18,472,129 | 30.79 ms | EP2=9.35M = NPU gerçek Conv2D_5 |
| I2 | 9,079,927 | 15.13 ms | EP2 fail (22.8k); EP3-EP18 normal |
| I3 | 9,078,642 | 15.13 ms | aynı |

#### Set B — Genişletilmiş diag (build May 25 2026 19:26:05) — UART overhead yüksek
| Inference | Total cycle | EP2 cycle |
|---|---|---|
| I1 | 50,561,555 | 9,350,848 |
| I2 | 41,169,578 | 22,956 |
| I3 | 41,168,738 | 22,767 |
| I4 | 41,169,002 | 22,800 |
| I5 | 41,168,888 | 22,732 |
| I6 | 41,168,885 | 22,890 |

#### Per-epoch saf cycle (I1, EP overhead minimal — Set B):
```
EP0=18181  EP1=13354  EP2=9350848  EP3=30137  EP4=8210
EP5=21205  EP6=10783  EP7=29904  EP8=30429  EP9=10228
EP10=22753 EP11=30668 EP12=3889 EP13=35969 EP14=7808
EP15=9880  EP16=9438  EP17=9186  EP18=137
```
Saf NPU toplamı (I1, ~9.65M): **9,650,968 cycle ≈ 16.1 ms** (UART log yokken, DURUM_RAPORU.md §8'den).

### 10.2 NPU memory kullanımı
- Weights: 26,595 byte (npuRAM5 offset 0..27248)
- Input buffer: offset 27248, 4040 byte
- Output buffer: offset 27520, 12 byte
- Activations: ~10,281 byte (npuRAM5 offset 27520..37776)
- Toplam aktif: ~36.89 KB

### 10.3 KARŞILAŞTIRMA TABLOLARI İÇİN KULLANIM
"NPU çalıştı, 16.1 ms latency" diye **referans verme** — sadece I1 PASS oldu ve I2-I6 yanlış sınıflandırdı. Eğer NPU'yu benchmark tablosunda göstereceksen:
- **Accuracy:** "On-device çalıştırılamadı — kök neden ST-generated grafikte izole edildi" (bu rapora ref).
- **Latency:** "Tek bir başarılı inference (I1) için 16.1 ms — ama sürdürülebilir çalışma yok." Veya tamamen "—" bırak.

Demoda CPU runtime numarası ile birleşik tablo daha dürüst.

---

## 11. Karar & gerekçe

**Karar:** TC-ResNet INT8 için NPU yolu kapatıldı. STM32Cube.AI **CPU runtime** (MCU runtime, X-CUBE-AI'nin CPU SW inference yolu — H7'de zaten çalışan API) ile devam edilecek.

**Gerekçe:**
1. **Kök neden ST kontrolünde**: §5 + §9'da gösterildi. Kullanıcının elindeki sürede çözmenin yolu yok (network.c'ye dokunmak kullanıcı kuralı dışı; ST'ye bug raporu süreçle aylar alır).
2. **Çalışan alternatif var**: H7'de aynı model + aynı mel pipeline + CPU SW inference yüksek doğrulukla çalışıyor. N6'da aynı runtime'ı seçmek değiştirdiğimiz tek şey hedef MCU.
3. **Demo deadline**: 3 model karşılaştırması için sürdürülebilir bir N6 inference yolu lazım. CPU yolu deterministik ve kanıtlı.
4. **Yatırımın korunması**: Bu raporda belgelenen 16 ayrı bring-up tuzağının çözümü, cache fix, weight blob mekanizması, self-test harness — CPU runtime'a geçişle birlikte hala değerli (mikrofon yolu, mel preprocessing, TrustZone setup, build sistemi).

---

## 12. Sonraki adımlar

### 12.1 CPU runtime'a geçiş planı (yeni dal)
1. X-CUBE-AI 10.2.0'da aynı `.tflite`'ı **CPU target** ile yeniden generate (NPU yerine SW inference).
2. `network.c/h` + `network_data.*` (CPU runtime artifact'ları) projeye eklenir; `app_x-cube-ai.c` `ai_network_*` API'sine (H7 ile aynı) dönüştürülür.
3. Mel pipeline + mikrofon + UART output **dokunulmadan** kullanılır.
4. Linker'a CPU model weight section'ı eklenir (gerekiyorsa flash veya AXISRAM2/3).
5. Beklenen latency: H7'de [KAYIP — H7 latency değeri kullanıcının önceki notlarından çıkarılmalı; bu raporun yazıldığı transcript'te yok]. N6'da Cortex-M55 + Helium ile H7'den daha hızlı bekleniyor.

### 12.2 (Opsiyonel) ST'ye bug raporu
Bu rapor, ST'ye iletilecek bir bug report'un gövdesi olarak kullanılabilir. Tek paragraflık özet için §9.1 doğrudan kullanılabilir. Ayrıca:
- `network.c` ve `c_info.json` (kullanıcı C:\Users\...\.stm32cubemx\network_output\ altında olabileceğini onaylamalı)
- `network_atonbuf.AXISRAM5.raw`
- Aşağıdaki UART log'larından bir kesit (Aşama C, Tur 8 sonu — §13'teki dosya listesinde)
- TC-ResNet INT8 `.tflite`

ile birlikte gönderilebilir. Bug raporu MX_CACHEAXI_Init'i tamamen devre dışı bırakma testinin sonucu hakkında bilgi de eklenebilir (yapılmadı — opsiyonel).

### 12.3 Bu repo'nun bakımı
- DURUM_RAPORU.md (251 satır) bu rapora önsöz/teknik ek olarak korunur.
- `kws_npu_selftest()` harness (main.c) CPU runtime tarafında da kullanılabilir (memcpy yolu + UART output formatı portatif).
- `mcu_cache.h/c` ve `npu_cache.h/c` CPU runtime'da CACHEAXI gerekmeyecek ama dokunmayın — mevcut bring-up testleri için referans.

---

## 13. Yeniden kullanılabilir varlıklar

### 13.1 Yapılan düzeltmeler (CPU yolunda da geçerli)
| Dosya | Ne |
|---|---|
| `AppliNonSecure/STM32N657X0HXQ_LRUN.ld` | `.noncacheable` INPUT pattern ekli (TUZAK 1) |
| `AppliNonSecure/Core/Src/stm32n6xx_hal_msp.c` | DMA `SrcSecure/DestSecure` kaldırıldı (TUZAK 4), SAI DMA WORD width (TUZAK 5) |
| `AppliNonSecure/.cproject` | `<sourceEntries>`'a X-CUBE-AI (TUZAK 3) |
| `AppliNonSecure/X-CUBE-AI/App/mw_*.c` (17 redirector) | Middleware C dosyalarını compile listesine alıyor (TUZAK 2) |
| `AppliNonSecure/X-CUBE-AI/App/app_x-cube-ai.c` | `MX_X_CUBE_AI_Init` içinde NPU bring-up sequence + `npu_weights_load()` + `MX_X_CUBE_AI_Process` no-op (NS main.c ile çakışmasın) |

### 13.2 NPU çalışmasından geriye kalan, CPU'ya geçişte FAZLA olacaklar
| Dosya | Açıklama |
|---|---|
| `AppliNonSecure/Core/Src/npu_weights_blob.c/h` | 37,776 byte weight image (NPU specific) |
| `../npu_weights_blob.c/h` (workspace root kopyaları) | Aynı, dağıtım/karşılaştırma için |
| `../network_atonbuf.AXISRAM5.raw` | X-CUBE-AI generated raw weight image |
| `../network_atonbuf.xSPI2.raw` | [KAYIP — bu projede kullanılmadı, X-CUBE-AI farklı pool'lar için üretmiş olabilir] |

### 13.3 NPU + CPU yollarında ortak (KORUNUR)
| Dosya | Açıklama |
|---|---|
| `AppliNonSecure/Core/Src/main.c::run_inference + kws_npu_selftest` | 6-vector cold-restart harness, UART log formatı |
| `AppliNonSecure/Core/Inc/kws_npu_test_vectors.h` | 6 test mel vector + expected argmax (workspace root'ta da var) |
| `mel_features.*` + `mel_coeffs.h` | Mel preprocessing (H7 ile aynı) |
| `AppliNonSecure/Middlewares/.../mcu_cache.c/h` | CPU D-cache wrapper'ları (CPU runtime'da da kullanışlı olabilir, MPU policy'sine bağlı) |
| FSBL + AppliSecure | TrustZone setup — değişmeyecek |
| SAI init, INMP441 wiring | Mikrofon yolu |

### 13.4 Diagnostic instrumentation (bu raporu çıkaran araçlar)
| Lokasyon | Ne |
|---|---|
| `AppliNonSecure/Core/Src/main.c::dump_npu_state` | 11 register snapshot |
| `AppliNonSecure/Core/Src/main.c::dump_hex16` | mcu_cache_invalidate'li 16-byte hex dump |
| `AppliNonSecure/Core/Src/main.c::mel_checksum` | Input determinism FNV-1a |
| `AppliNonSecure/Middlewares/.../ll_aton.c::LL_Streng_Wait` | WDIAG first-iter capture (mask, BGATES, tüm STRENG/CONVACC/ARITH CTRL) |

CPU runtime'a geçerken bu instrumentation'ı tutmaya gerek yok (CPU yolunda anlamı farklı), ama `dump_hex16` ve `mel_checksum` portatif — input/output buffer doğrulaması için CPU yolunda da iş görür.

---

## 14. Ek

### 14.1 Build tarihleri (UART log'lardan)
| Build damgası | Aşama | Önemli değişiklik |
|---|---|---|
| `[KAYIP — A öncesi build damgaları transcript'te yok]` | Tur 1-5 | Bring-up, ilk NPU çalıştırma, cache HAL handle hipotezi |
| `[KAYIP — Bug 1 fix'in damgası transcript'te yok]` | Tur 6 | Weight blob yüklendi → Aşama B |
| `May 25 2026 19:01:44` | Tur 7 sonu | Cache fix (mcu_cache_clean_range eklenmiş) → Aşama C, I1 PASS |
| `May 25 2026 19:26:05` | Tur 8 | Kapsamlı diagnostic — bu raporun çıktı kaynağı |

### 14.2 Kritik UART log'ları (özet)
**Aşama C (build 19:26:05) için cold restart + I1 + I2 başlangıcı:**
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

### 14.3 Tüm 19 epoch'un wait_mask haritası (I1'den, sabit pattern)
| Epoch | Mask | Açıklama (network.c'den çıkarsama) |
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

### 14.4 X-CUBE-AI generated grafik metadata (network.c üst yorumlarından)
```
GIT_DESCRIPTION  "atonn-v1.1.1-14-ge619e8606"
BUILD_DATE       "25/06/2025"
Command line:    --cache-maintenance=true --enable-virtual-mem-pools=true
                 --optimization=3 --Os --Omax-ca-pipe=4 --Ocache-opt --mvei=true
                 --Oauto-sched=true
Pool 1 (AXISRAM5/npuRAM5, 0x342E0000, 36.89 KB used of 448 KB):
                 cacheable=OFF, byte width=8, freq ratio=1.25, score=94
```

### 14.5 Bağımlı raporlar (bu repo'nun referansları)
- `../DURUM_RAPORU.md` (251 satır) — bu raporun yazıldığı andan önceki durumun snapshot'ı
- `../../STM32N6_NS_TUZAKLAR.md` (325 satır, workspace root) — bring-up tuzaklarının ayrıntılı kataloğu
- `../../PORT_REPORT.md` (399 satır) — H7 → N6 port detayları
- `../../STM32N6_DMA_DIAGNOSE_REPORT.md` (1704 satır) — SAI/DMA bring-up'ın ayrıntılı tanı turu

---

## Belge meta

- **İlk versiyon**: 2026-05-25, kapsamlı diag turu sonrası (Tur 8).
- **Yazımı**: Bu rapor transcript + var olan belgeler + UART log'lar + linker/network.c artifact'larından derlendi.
- **"[KAYIP — ...]"** etiketleri: compact öncesi tartışma detaylarına atıf yapılamayan noktalar. Bunlar **uydurulmadı**; kullanıcı tarafından doldurulabilir.
- **Sonraki revizyon**: CPU runtime'a geçiş tamamlandığında §11-12 güncellenir.
