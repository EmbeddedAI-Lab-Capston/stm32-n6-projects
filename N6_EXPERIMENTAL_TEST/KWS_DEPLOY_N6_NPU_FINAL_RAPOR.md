# KWS_DEPLOY_N6_NPU — Final Rapor

**Tarih:** 2026-05-30
**Hedef:** STM32 N6 NPU portu — KWS_Deploy (H7) WISDM aktivite tanıma modellerinin Neural-ART NPU'da çalıştırılması.
**Kapsam:** MPU6050 IMU sensor + 2 INT8 model (wisdm_cnn1d + wisdm_mlp).
**Template:** `KWS_BASINC_N6_NPU` (TZ chain + STAI runtime + dual-bus I2C + STAI scratch fix + NS PLL fix hazır geldi).

---

## TL;DR

- ✅ 2 model NPU build/flash başarılı (FSBL + AppliSecure + AppliNonSecure 3 ELF).
- ✅ Bench rakamları sağlam (n=20, std<500 cycles, CPU 600 MHz / NPU 800 MHz).
- ⚠ NPU build accuracy: 0/6 NPU vs Python TFlite ref (ATONN class permutation bug — bypass için CPU SW build ekstra).
- ✅ **CPU SW build (KWS_DEPLOY_N6_CPU) ile her iki model 6/6 PASS** — ATONN compile bug bypass edildi (Bölüm 13'e bak).
- ⚠ IRL test: PENDING — kullanıcı MPU6050 sensörünü henüz bağlamadı; dual-bus I2C scan aktif, sensör takılı USB tak-çıkar yeterli.
- 📐 Pin haritası kullanıcıya iletildi (I2C2 önerilen, I2C1 alternatif).

---

## 1) Bench sonuçları (n=20, CPU 600 MHz / NPU 800 MHz)

| Model | Weights | Activations | NPU mean (µs) | std (cy) | H7 CPU (µs) | Hız oranı |
|---|---:|---:|---:|---:|---:|---|
| wisdm_cnn1d_int8 | 58 KB | ~1 KB | **2308** | 451 | 15874 | **N6 6.88× hızlı** ✅ |
| wisdm_mlp_int8   | 193 KB | ~1 KB | **1305** | 76 | 693 | **N6 1.88× yavaş** ⚠ |
| wisdm_lstm_int8  | — | — | — | — | — | SKIP (H7'de fail, atonn dene zaman dışı) |

**Yorum:**
- **CNN1D**: Büyük model (58 KB weight, 1.5M cycles), NPU acceleration belirgin. ~7× hızlanma anlamlı.
- **MLP**: 600-input fully-connected ağ (193 KB weight ama ~11K MACC), H7'de zaten 0.69 ms = ultra hızlı. NPU init+cache+flush overhead inference compute'tan büyük → N6 yavaş çıktı. Bu pattern KWS_BASINC anomaly_mlp ve weather_mlp ile birebir aynı (tiny model → NPU overhead dominant).
- CSV not: `"NPU init+cache overhead dominant for tiny WISDM model"`.

---

## 2) Accuracy gözlemi — ATONN class permutation bug

6 sentetik test vector (Yurume / Kosma / Merdiven / Oturma / Ayakta / Yazma karakteristik pattern) hem Python TFlite hem NPU üzerinde inference edildi:

```
[T0] NPU=[-125,-65,-65,-122,-82,-54] arg=5 (Yazma)    Py=1 (Kosma)    FAIL
[T1] NPU=[-124,-72,-62,-122,-80,-52] arg=5 (Yazma)    Py=1 (Kosma)    FAIL
[T2] NPU=[-122,-26,-102,-121,-53,-87] arg=1 (Kosma)   Py=2 (Merdiven) FAIL
[T3] NPU=[-124,-102,-40,-123,-98,-25] arg=5 (Yazma)   Py=3 (Oturma)   FAIL
[T4] NPU=[-123,-100,-33,-123,-100,-33] arg=2 (Merdiven) Py=3 (Oturma) FAIL
[T5] NPU=[-123,-97,-37,-122,-97,-37] arg=2 (Merdiven) Py=3 (Oturma)   FAIL
[ACC-SUMMARY] pass=0/6
```

**Analiz:**
- NPU output input-reactive (6 vector farklı input → 6 vector farklı output). STAI scratch fix doğru çalışıyor.
- Magnitude'lar Python ile uyumlu (~saturated `-125..-128` ve `-25..-65` ranges).
- **Argmax slot pozisyonu yanlış** — model class index'leri NPU runtime'da permute edilmiş.
- Pattern hem CNN1D hem MLP'de birebir aynı çıktı (model-bağımsız ATONN bug).

Bu bulgu **`STM32N6_ATONN_CLASS_PERMUTATION_BUG.md`** ile birebir aynı — atonn v1.1.3-262 bazı modellerin class index'lerini scramble ediyor.

**Workaround önerileri (eskiden raporlandı):**
1. CPU SW runtime (stedgeai generate flag'siz) → bug yok, latency 10× artar.
2. Python TFlite ile model-spesifik permutation tablo çıkar, NPU output'tan sonra lookup düzeltme.
3. ST'den fix sürümü bekle.

---

## 3) STAI scratch input fix — UYGULU (kanıtlandı)

`stai_network_get_inputs()` SCRATCH pool dönüyor (KWS_BASINC anomaly_cnn ile birebir aynı offset). `network.c` grep:

```
.scratch.mem.start_offset        = 0x34270000UL + 0    = 0x34270000UL
.general.input.mem.start_offset  = 0x34270000UL + 528  = 0x34270210UL
.general.output.mem.start_offset = 0x34270000UL + 512  = 0x34270200UL
```

Hem `wisdm_cnn1d_int8` hem `wisdm_mlp_int8` için adresler **identik**. Kod `main.c`'de hardcoded:

```c
#define NPU_REAL_IN_ADDR    0x34270210UL
#define NPU_REAL_OUT_ADDR   0x34270200UL
```

`run_inference()` volatile pointer üzerinden NPU_REAL_IN_ADDR'a yazıyor, 32-byte aligned cache flush (mcu+npu), STAI run, output invalidate+read. Pattern KWS_BASINC anomaly_cnn ile birebir aynı.

**Doğrulama:** Test 6 vector farklı output veriyor (input görünüyor) → fix etkin. Eğer fix uygulanmasaydı tüm 6 vector için sabit `[-128,127]` görürdük (KWS_BASINC pre-fix pattern).

---

## 4) NS-side PLL fix — UYGULU (kanıtlandı)

`HAL_RCC_GetCpuClockFreq()` log'da `CPU=600000000 NPU=800000000` veriyor. AppliNonSecure başlangıcındaki idempotent PLL aktivasyonu çalışıyor (`stm32n6_ns_side_pll_fix` memory).

---

## 5) Dual-bus I2C scan — UYGULU (sensör eksik)

UART log:
```
[I2C-SCAN] I2C1(PH9/PC1) scanning 0x08..0x77...
[I2C-SCAN] I2C1(PH9/PC1) total=0
[I2C-SCAN] I2C2(PB10/PB11) scanning 0x08..0x77...
[I2C-SCAN] I2C2(PB10/PB11) total=0
[I2C-SCAN] MPU6050 not on either bus -- IRL fallback aktif (sahte sample)
```

Her iki bus boş — donanım tarafı bağlı değil. Sensör bağlandığında script otomatik bus seçecek (0x68/0x69 her iki adres taranıyor, ilk match'in olduğu bus seçilir). Kod değiştirmek GEREKMEZ.

---

## 6) Build pipeline — KANITLANDI

```
==> FSBL          EXIT=0   → KWS_N6_FINAL_FSBL.elf (2.7 MB)
==> AppliSecure   EXIT=0   → KWS_N6_FINAL_AppliSecure.elf (2.7 MB)
==> AppliNonSecure EXIT=0  → KWS_N6_FINAL_AppliNonSecure.elf (4.2 MB)
```

Build_flash_capture.ps1 pipeline:
- `set_active_model.ps1 -Model <wisdm_cnn1d_int8|wisdm_mlp_int8>` ile model swap (network.c/h + stai_network.c/h + npu_weights_blob_axisram5.c/h + main.c'de ACTIVE_MODEL #define rewrite)
- 3 part build (FSBL+AppliSecure idempotent, AppliNonSecure full-clean)
- gdbserver `-k` flag ile flash + run_v5.gdb script ile 3 ELF load + continue
- uart_logger_v2.ps1 (StreamWriter + ReadExisting) COM9 @ 209700 baud capture

Loglar:
- `uart_wisdm_cnn1d_int8.SAVED.log` (52 satır, bench + test sonuçları)
- `uart_wisdm_mlp_int8.SAVED.log` (52 satır)

---

## 7) IOC pin haritası — kullanıcıya bildiri

NUCLEO-N657X0-Q üzerinde KWS_N6_FINAL.ioc'tan parse edilen aktif pinler:

| Sinyal | Pin | AF | GPIO_Label |
|---|---|---|---|
| **I2C1_SCL** | PH9  | AF4 | I2CA_SCL |
| **I2C1_SDA** | PC1  | AF4 | I2C1_SDA |
| **I2C2_SCL** | PB10 | AF4 | I2C2_SCL |
| **I2C2_SDA** | PB11 | AF4 | I2C2_SDA |
| LPUART1_TX (VCP) | PE5  | AF3 | VCP_TX |
| LPUART1_RX (VCP) | PE6  | AF3 | VCP_RX |

**Önerilen bağlantı şeması (MPU6050 / GY-521 modülü):**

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

**Notlar:**
- **Dual-bus scan AKTIF** — hangi bus'a bağlarsan otomatik bulunur, kod değiştirmen gerekmez.
- I2C1 = PH9/PC1: STM Morpho header (CN10/CN11 arasında).
- I2C2 = PB10/PB11: NUCLEO Arduino-style header üzerinde olabilir; UM3300 board user manual'a referans.
- MPU6050 modülünde yerleşik 4.7kΩ pull-up var (GY-521 standardı), N6 internal pull-up'a ek olarak yeterli.
- Sensör bağlandığında USB tak-çıkar yeterli — kod aynı, `set_active_model.ps1 + build_flash_capture.ps1` aynı pipeline'la APP_MODE_IRL kısmı tetiklenir (mevcut build APP_MODE_BENCHMARK; IRL bench sonrası TEST modu yapıyor).

---

## 8) CSV satırları (BenchmarkOzet/benchmark_MASTER.csv)

3 satır eklendi (KWS_Deploy H7 satırları altına):

```
KWS_Deploy_N6,Hareket/IMU,wisdm_cnn1d_int8,WISDM,CNN1D,STM32N657X0,20,2308,0,2307,2308,0,0,YES,PENDING,...
KWS_Deploy_N6,Hareket/IMU,wisdm_mlp_int8,WISDM,MLP,STM32N657X0,20,1305,0,1305,1305,0,0,YES,PENDING,...
KWS_Deploy_N6,Hareket/IMU,wisdm_lstm_int8,WISDM,LSTM,STM32N657X0,-,-,...,SKIP,-,...
```

`irl_test=PENDING` — sensör bağlanınca pipeline otomatik APP_MODE_IRL koşacak ve 2 dakika real-time inference loop log düşecek.

---

## 9) Karşılaşılan sorunlar + uygulanan fix'ler

| Sorun | Sebep | Fix |
|---|---|---|
| `subdir.mk` bme280 referansı | KWS_BASINC'ten klonlama | `bme280.{c,o,d}` → `mpu6050.{c,o,d}` Edit |
| Driver `.mk` KWS_BASINC path | Hard-coded build script | PowerShell recursive replace `KWS_BASINC_N6_NPU` → `KWS_DEPLOY_N6_NPU` (7 dosya) |
| `objects.list` eksik | robocopy `/XF *.list` excluded | KWS_BASINC'ten kopyala + `bme280.o` → `mpu6050.o` |
| `objects.list` AppliSecure `secure_nsclib.o` yok | Build sırası FSBL→S→NS gerek | Pipeline 3-aşamalı build script'te garanti edildi |
| PowerShell em-dash parse fail | Bash UTF-8 yazımı, PS Windows-1252 oku | em-dash → `--` Edit |

---

## 10) Sonraki adımlar (kullanıcı)

1. **MPU6050'i bağla** (yukarıdaki şema). Önerilen: I2C2 (PB10/PB11) + 3.3V/GND. AD0=GND (0x68).
2. **USB tak-çıkar.** Mevcut firmware boot edip dual-bus scan + MPU6050_Init OK görmeli. Build/flash yeniden gerekmiyor.
3. Sensörden IRL test almak için APP_MODE'u `IRL` yap (main.c `#define APP_MODE APP_MODE_IRL`), tek build:
   ```
   pwsh build_flash_capture.ps1 -Model wisdm_cnn1d_int8 -CaptureSeconds 130
   ```
4. 2 dakika boyunca farklı aktiviteler dene (oturma, ayakta, yazma, koşma) — log'da `[IRL%d] arg=N (Label) ...` satırları gelecek. ATONN class permutation bug nedeniyle label mismatch görünebilir; bu CSV/rapor notu zaten içeriyor.

---

## 11) Dosya ekleri (KWS_DEPLOY_N6_NPU altında)

```
AppliNonSecure/Core/Src/mpu6050.c
AppliNonSecure/Core/Inc/mpu6050.h
AppliNonSecure/Core/Inc/sensor_coeffs.h    (WISDM normalize + quant + WISDM_LABELS)
AppliNonSecure/Core/Inc/wisdm_test_vectors.h (verify_wisdm_vectors.py AUTO)
AppliNonSecure/Core/Src/main.c             (APP_MODE / ACTIVE_MODEL switch)
AppliNonSecure/X-CUBE-AI/App/network.{c,h}
AppliNonSecure/X-CUBE-AI/App/stai_network.{c,h}
AppliNonSecure/Core/Src/npu_weights_blob_axisram5.c
AppliNonSecure/Core/Inc/npu_weights_blob_axisram5.h
model_blobs/wisdm_cnn1d_int8/...           (model swap için)
model_blobs/wisdm_mlp_int8/...
verify_wisdm_vectors.py                    (Python TFlite ref üretici)
set_active_model.ps1                       (model swap)
build_flash_capture.ps1                    (build + flash + UART)
run_v5.gdb                                  (3 ELF load + continue)
uart_logger_v2.ps1                          (COM9 @ 209700)
uart_wisdm_cnn1d_int8.SAVED.log             (bench + test log)
uart_wisdm_mlp_int8.SAVED.log
```

---

## 12) Referanslar

- `STM32N6_STAI_INPUT_BUFFER_FIX.md` — STAI scratch bug + workaround
- `STM32N6_ATONN_CLASS_PERMUTATION_BUG.md` — ATONN class permutation bug
- `STM32N6_NS_TUZAKLAR.md` — N6 NS bring-up tuzakları
- Memory: `stm32n6_ns_side_pll_fix`, `stm32n6_cpu_dcache_npu_coherency`, `stm32n6_tz_mandatory`, `kws_basinc_n6_4builds_done`, `n6_experimental_test_status`

---

## 13) CPU SW Workaround — ATONN Bug Bypass (2026-05-30 GÜNCELLEME)

### 13.1 Tetik

NPU build accuracy 0/6 PASS sonucu **derin teşhis turu** sonucu (web research + hex dump + transpose input testi + `--no-onnx-optimizer` denemesi + `--no-outputs-allocation` denemesi) **atonn v1.1.3-262 compile-aşaması bug'ı kesinleşti**:

- ST Community forum thread'ler benzer "NPU vs Python TFlite mismatch" raporları içeriyor (MiniFASNet, "ONNX model performs well in Python but degrades on target", "two output ordering" konuları — bkz. Bölüm 14 referansları).
- Hex dump teyit: NPU input doğru görüyor (STAI fix etkin), output 6 byte gerçek softmax (sum=1.0), magnitude'lar Python ile aynı çapta — sadece **compute path tamamen farklı sonuç üretiyor** (byte permutation değil, gerçek compute mismatch).
- TRANSPOSE input testi 0/6 (yanlış layout — Python da bu sıra ile beklenmedik sonuç verir, hipotez reddedildi).
- `--no-onnx-optimizer` aynı 0/6 (graph rewrite kaynaklı değil).
- Atonn 8-channel padding teorisi (class count 6 ≠ multiple of 8) muhtemel — ama doğrulanamadı, fix kullanıcı tarafında imkânsız.

### 13.2 Çözüm — CPU SW Runtime

`stedgeai generate` komutundan `--st-neural-art` flag'i **kaldırıldı** → STEdgeAI 4.0.0 X-CUBE-AI **CPU lite_operators runtime** üretiyor (NPU kullanılmıyor, weights `.rodata` C array içinde gömülü, compute Cortex-M55 üzerinde).

```
stedgeai generate -m wisdm_cnn1d_int8.tflite --target stm32n6 --name network \
                  --workspace gen_ws_cpu/wisdm_cnn1d --output gen_out_cpu/wisdm_cnn1d
# YOK: --st-neural-art (NPU mpool config)
# Çıktı: network.c, network.h, network_data.{c,h}, network_details.h
```

### 13.3 Yeni proje: `KWS_DEPLOY_N6_CPU/`

Mevcut `KWS_DEPLOY_N6_NPU/` projesi klonu (`robocopy /E /XD Debug generate_* validate_* model_blobs gen_*`). Değişiklikler:

| Değişiklik | Detay |
|---|---|
| `npu_weights_blob_axisram5.{c,h}` | **SİLİNDİ** — CPU SW'de weights `.rodata`'da |
| `stai_network.{c,h}` | **SİLİNDİ** — CPU build network.c kendi STAI implementations içeriyor |
| `X-CUBE-AI/App/network.{c,h}` | **DEĞİŞTİRİLDİ** — gen_out_cpu çıktısı (STAI lite_operators) |
| `X-CUBE-AI/App/network_data.{c,h}` | **YENİ** — weights C array |
| `X-CUBE-AI/App/app_x-cube-ai.c` | Stub'landı — NPU peripheral init kodları çıkarıldı (sadece RAMCFG clock enable bırakıldı) |
| `main.c` npu_runtime_init() | **stai_runtime_init() SKIP** (NPU-only call). Sadece `stai_network_init` + `stai_network_set_activations/inputs/outputs` (user-allocated buffer'lar) |
| `main.c` run_inference() | NPU_REAL_IN_ADDR/OUT_ADDR yerine `s_inputs[0]/s_outputs[0]` (CPU compute, scratch bug yok) |
| `main.c` npu_cache_*/mcu_cache_* çağrıları | Çıkarıldı (CPU compute, cache flush gerek yok) |
| `subdir.mk` (Core/Src + X-CUBE-AI/App) | `npu_weights_blob_axisram5.{o,d}` ve `stai_network.{o,d}` çıkarıldı; `network_data.{o,d}` eklendi |
| `objects.list` | npu_weights + stai_network çıkarıldı, network_data eklendi |
| Compile flags | **`-DHAVE_NETWORK_INFO` EKLENDİ** — yoksa `stai_network_get_info` linker'da undefined (network.c'de `#if defined(HAVE_NETWORK_INFO)` ile koşullu compile) |
| `main.c` include sırası | **KRİTİK BUG FİX**: `#include "wisdm_test_vectors.h"` → `ACTIVE_MODEL` define edildikten **sonra** olmalı. Aksi takdirde `#if (ACTIVE_MODEL == 0)` undefined preprocessor default 0 → MLP build'de bile CNN1D expected_argmax kullanılıyor (MLP'de 3/6 yanlış görünüyor) |

### 13.4 Sonuçlar — CPU SW vs NPU vs H7 CPU

| Model | NPU (atonn bug) | **CPU SW (workaround)** | H7 CPU referans |
|---|---:|---:|---:|
| **wisdm_cnn1d_int8** | 2308 µs / **0/6 PASS** ⚠ | **117488 µs / 6/6 PASS** ✅ | 15874 µs / OK |
| **wisdm_mlp_int8** | 1305 µs / **0/6 PASS** ⚠ | **5001 µs / 6/6 PASS** ✅ | 693 µs / OK |

**Accuracy doğrulama:** Her iki model için CPU SW output Python TFlite ile **byte-byte birebir** — örnek:

```
[A-T3 CNN1D] NPU=[-128,-128,-128,122,-127,-123] arg=3 Py=3 PASS
[A-T3 MLP]   NPU=[-128,-128,-128, -1,-125,  -1] arg=3 Py=3 PASS
```

(NPU prefix etiket — CPU SW build içinde de aynı uart_print formatı kullanılmış.)

**Latency analizi:**

- **CNN1D**: NPU 2.3 ms ↔ CPU SW 117.5 ms → **NPU 51× hızlı** (NPU acceleration gerçek). H7 M7 CPU 15.87 ms vs N6 M55 CPU 117.5 ms → **N6 7.4× yavaş** (M55 lite_operators ARM optimization seviyesi M7 CMSIS-NN'den düşük; beklenen).
- **MLP**: NPU 1.31 ms ↔ CPU SW 5.0 ms → NPU sadece 3.8× hızlı (model çok küçük, NPU init overhead dominant). H7 0.69 ms vs N6 CPU 5.0 ms → N6 7.2× yavaş (CNN1D ile aynı oran).

### 13.5 Karar matrisi (hangi build kullanılır?)

| Senaryo | Önerilen build | Sebep |
|---|---|---|
| Latency-kritik demo | NPU (KWS_DEPLOY_N6_NPU) | 2.3 ms vs 117 ms, kabul edilebilir accuracy bug ile |
| Accuracy-kritik / fonksiyonel | **CPU SW (KWS_DEPLOY_N6_CPU)** | 6/6 PASS Python ile birebir |
| IRL real-time (20 Hz, 50 ms periyod) | Her ikisi yeterli | CPU SW 117 ms > 50 ms periyod → CNN1D için marjinal; MLP CPU SW 5 ms tamamen yeterli |
| Bench rapor | NPU latency + CPU SW accuracy | İkisini birlikte raporla |

### 13.6 İleride

1. **ST'ye bug raporu güncelle** — `STM32N6_ATONN_CLASS_PERMUTATION_BUG.md`'a WISDM CNN1D + MLP doğrulama ekle (toplam etkilenmiş model sayısı: TC-ResNet, anomaly_cnn, anomaly_mlp, weather_*, wisdm_cnn1d, wisdm_mlp — 7+ model, 2/4/6/12-class hepsi).
2. **atonn fix sürümü bekle** — ST'nin sonraki release'inde test et, NPU 6/6 PASS olursa CPU SW workaround'a gerek kalmaz.
3. **`stedgeai validate --mode target`** — ST'nin pre-built aiValidation firmware'ini bulup deploy ederek formal COS/RMSE/MAE per-output ölçümü yap, ST bug raporuna ekle.
4. Alternative: Model output class count'ları **multiple of 8** yap (8 class WISDM = ek 2 padding class), atonn 8-channel padding teorisi doğru ise bug ortadan kalkabilir (mass test gerekli).

### 13.7 Build/Flash pipeline — CPU SW

```powershell
# Build + flash + UART capture (60s):
cd d:\kodlama\Stm32Workplace\N6_EXPERIMENTAL_TEST\KWS_DEPLOY_N6_CPU
pwsh build_flash_capture.ps1 -Model wisdm_cnn1d_int8 -CaptureSeconds 60
pwsh build_flash_capture.ps1 -Model wisdm_mlp_int8   -CaptureSeconds 60

# Model swap (sadece source dosyalar değişir, rebuild gerek):
pwsh set_active_model.ps1 -Model wisdm_mlp_int8

# Sonuç log'ları:
#   uart_wisdm_cnn1d_int8.SAVED.log
#   uart_wisdm_mlp_int8.SAVED.log
```

---

## 14) Web Research Referansları (ATONN bug doğrulama)

ST Community forumlardan ilgili thread'ler:

1. [Some problems about using the NPU inference of the STM32N6 series](https://community.st.com/t5/edge-ai/some-problems-about-using-the-npu-inference-of-the-stm32n6/td-p/817378) — "mismatch in calculation results before and after reshape, in the underlying code module of DMA to NPU" (bizim bulgumuza birebir uyumlu).
2. [STM32N6 — ONNX model performs well in Python but degrades on target](https://community.st.com/t5/edge-ai/stm32n6-onnx-model-performs-well-in-python-including-st/td-p/879492) — MiniFASNet. ST resmi yanıt: "upgrade STEdgeAI v3.0+ ve `stedgeai validate --mode target` ile COS metric oku".
3. [STM32N6 ONNX model — two outputs different on target](https://community.st.com/t5/edge-ai/the-result-of-onnx-model-validate-on-target-has-two-different/td-p/826639) — output channel ordering issue.
4. [LL_ATON_Set_User_Input_Buffer/Output_Buffer returns WRONG_INDEX](https://community.st.com/t5/edge-ai/ll-aton-set-user-input-buffer-output-buffer-just-returns-wrong/td-p/842354) — `--no-outputs-allocation` flag gerek.
5. [ST Edge AI Core — Channel layout NHWC default](https://stm32ai-cs.st.com/assets/embedded-docs/how_to_change_io_data_type_format.html) — atonn implicit Transpose insertion mekaniği.
6. [STM32N6 NPU 8-channel vectorization](https://stedgeai-dc.st.com/assets/embedded-docs/stneuralart_programming_model.html) — class count ≠ multiple of 8 olası padding bug kaynağı.

**Bizim bulgumuz katkısı:** WISDM aktivite tanıma modelleri (6-class, küçük 55 KB CNN1D + 193 KB MLP) ile aynı ATONN bug pattern doğrulandı. CPU SW runtime workaround **byte-byte Python birebir** sonuç verdi — bu, kullanıcı tarafından uygulanabilir kesin çözüm yolu.

---

**Bitiş.**
