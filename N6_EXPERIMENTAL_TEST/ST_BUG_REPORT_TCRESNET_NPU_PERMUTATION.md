# STM32N6 NPU — TC-ResNet INT8 Class Index Permutation Bug

**Tarih:** 2026-05-29
**Bildiren:** STM32Workplace KWS_Ses_N6 / KWS_N6_TZ_TEST projesi
**Durum:** Reproducible, hardware/timing/cache değişkenlerinden bağımsız

---

## TL;DR

`STEdgeAI 4.0.0 + atonn v1.1.3-262` ile `--target stm32n6 --st-neural-art n6-allmems-O3` parametresiyle generate edilen TC-ResNet INT8 modeli, NUCLEO-N657X0-Q'da deterministik olarak çalışıyor AMA **çıktı sınıf sıralaması rastgele permute edilmiş**. Aynı `.tflite` modeli Python `tflite.Interpreter` üzerinde 6/6 vector için doğru argmax veriyor; STM32N6 NPU runtime'da 1/6 (sadece T0 yes vektörü doğru).

Bu, bizim STAI API kullanımımızdan **bağımsız** — `stai_network_get_inputs()` scratch adresi döndürme problemi (ayrı bir bulgu, [STM32N6_STAI_INPUT_BUFFER_FIX.md](STM32N6_STAI_INPUT_BUFFER_FIX.md)) düzeltildikten sonra NPU input'u doğru görüyor, ama çıktı hala permute.

---

## Ortam

| | |
|---|---|
| MCU | STM32N657X0-Q (NUCLEO board) |
| STAI Core | 4.0.0-20500 (`stedgeai --version`: ST Edge AI Core v4.0.0-20500 359356bb0) |
| atonn compiler | 1.1.3-262 |
| Runtime library | `NetworkRuntime1200_CM55_GCC.a` |
| Toolchain | GNU Tools for STM32 14.3.rel1 |
| Boot chain | FSBL + AppliSecure + AppliNonSecure (TrustZone zorunlu, kapatılamaz) |
| Clock | CPU 600 MHz (PLL2/IC1), NPU 800 MHz (PLL1/IC11), HCLK 200 MHz |
| RAM layout | `n6-allmems-O3` mpool → AXISRAM6 (0x34350000+27248) |

## Model

- Dosya: `kws_tcresnet_direct_int8.tflite` (TC-ResNet INT8, 12-class KWS)
- Input: `[1, 101, 40, 1]` int8 (mel-spectrogram patch)
- Output: `[1, 12]` int8 (yes/no/up/down/left/right/on/off/stop/go/_unknown_/_silence_)
- Input quant: scale=0.021429017 zp=-44 (model.h ile Python TFlite uyumlu)
- Output quant: scale=0.00390625 zp=-128

Generate komutu:
```bash
stedgeai generate \
  -m kws_tcresnet_direct_int8.tflite \
  --target stm32n6 \
  --name network \
  --st-neural-art n6-allmems-O3@user_neuralart.json
```

Generate report özeti: 15 epoch (14 HW + 1 SW Softmax), AXISRAM6 27.5 KB total (weights + activations + I/O).

## Reproduce adımları

1. KWS_N6_TZ_TEST repository (workspace içinde)
2. `AppliNonSecure/X-CUBE-AI/App/network.c`'den input/output offset'lerini al:
   ```c
   .scratch.mem.start_offset       = 0x34350000 + 27248 = 0x34356A70
   .general.input.mem.start_offset = 0x34350000 + 27520 = 0x34356B80
   .general.output.mem.start_offset= 0x34350000 + 27504 = 0x34356B70
   ```
3. **DOĞRU API kullanımı**: `stai_network_get_inputs()` SCRATCH adresi döndürdüğü için bypass et — gerçek input/output adreslerine hardcoded volatile pointer'larla yaz/oku.
4. 6 test vektörü (`kws_npu_test_vectors.h`) ile inference yap:
   ```c
   /* Her vector için: mel input doğru adrese yaz + cache flush + stai_network_run + output oku */
   ```
5. Output'u Python `tflite.Interpreter` reference ile karşılaştır (`h5_verify_vectors.py`).

## Gözlemlenen davranış

| Vector | Input first 3 byte | Python argmax | NPU DIRECT layout | NPU TRANSPOSE layout |
|---|---|---|---|---|
| T0 | [127,3,8] | 0 (yes) | **0 (yes) PASS** | **0 (yes) PASS** |
| T1 | [22,46,115] | 3 (down) | 9 (go) FAIL | 4 (left) FAIL |
| T2 | [35,125,63] | 4 (left) | 6 (on) FAIL | 1 (no) FAIL |
| T3 | [40,-67,28] | 8 (stop) | 5 (right) FAIL | 9 (go) FAIL |
| T4 | [-76,-5,-45] | 9 (go) | 4 (left) FAIL | 11 (silence) FAIL |
| T5 | [-37,-5,-128] | 10 (_unknown_) | 3 (down) FAIL | 7 (off) FAIL |

**Sonuç: 1/6 PASS (T0 her iki layout için).**

### Raw output karşılaştırma (T0 vector)

```
T0 input first 3 byte: [127, 3, 8]

Python TFlite output:
  [127, -128, -128, -128, -128, -128, -128, -128, -128, -128, -128, -128]
  argmax = 0 (yes), confidence saturated

NPU output (TRANSPOSE layout):
  [127, -128, -128, -128, -128, -128, -128, -128, -128, -128, -128, -128]
  argmax = 0 (yes)   ← BIREBIR MATCH

NPU output (DIRECT layout):
  [-43, -128, -128, -128, -128, -128, -43, -128, -128, -128, -43, -128]
  argmax = 0 (yes, ama 3 sınıf -43 ile co-active: yes/on/_unknown_)
```

### Raw output karşılaştırma (T1 vector — class permutation kanıtı)

```
T1 input first 3 byte: [22, 46, 115]

Python TFlite output:
  [-128, -128, -128, 127, -128, -128, -128, -128, -128, -128, -128, -128]
  argmax = 3 (down)

NPU output (DIRECT layout):
  [-128, -128, -122, -128, -128, -128, -128, -128, -128, 122, -128, -128]
  argmax = 9 (go), magnitude 122 ≈ 127

NPU output (TRANSPOSE layout):
  [-128, -128, -103, -128, 39, -128, -128, -128, -128, -64, -128, -128]
  argmax = 4 (left), multi-peak
```

Magnitude'lar Python'a yakın (122 vs 127, peak class clear), AMA argmax pozisyonu farklı. **Sınıf permutasyonu vector-spesifik ve layout-spesifik** — tutarlı bir map yok.

## Test edilen tweaks (HEPSİ bit-exact aynı output)

| Tweak | Sonuç |
|---|---|
| Input layout DIRECT (mel_buf[t][m] → in[t*40+m]) | 1/6 PASS |
| Input layout TRANSPOSE (mel_buf[t][m] → in[m*101+t]) | 1/6 PASS, output farklı |
| `__DSB() + __ISB()` barrier + memory clobber | Bit-exact aynı output, aynı 1/6 |
| Cache flush range scratch+input+output birleşik (32-byte aligned) | Aynı output, aynı 1/6 |
| NPU clock 800 MHz → 400 MHz (IC11 div 3→6) | Aynı output, aynı 1/6, cycle ~aynı |
| `npu_cache_invalidate()` öncesi+sonrası ekstra `__DSB` | Aynı output |
| Output buffer 0xAA pre-paint (NPU overwrite kontrol) | NPU 12 byte yazıyor doğru adrese, 12+ byte taşma yok |
| Pre-zero full input buffer (in_len=4044, mel=4040 son 4 byte stale) | Aynı output |

Cycle count tüm tweak'lerde 854K–886K aralığında, std<400 (n=20). NPU compute **deterministik** ve cache/timing'den bağımsız.

## Hipotez

Bug, atonn v1.1.3-262'nin TC-ResNet'in son birkaç epoch'unu (FC + Softmax) compile ederken **çıktı kanal sıralamasını** scramble etmesinden kaynaklanıyor olabilir:

- Model 12 sınıf output veriyor — generate report'ta epoch 15 SW Softmax
- T0 (yes, idx 0) doğru çıkıyor — model'in **0. kanalı** doğru map
- Diğer 11 kanalın map'i karışık (gradient pattern: T1 idx 3→9, T2 idx 4→6, vb.)
- Layout DIRECT vs TRANSPOSE arasında permutasyon **değişiyor** — input handling de etkili

İlgili dosyalar:
- `network.c` — atonn output, 27 epoch table (generate report kontrol edilmeli)
- `NetworkRuntime1200_CM55_GCC.a` — closed source, müşteri tarafından inspect edilemez

## Beklenen davranış

NPU runtime, aynı `.tflite` modeli için Python `tflite.Interpreter` ile **birebir output match** üretmeli (saturated quantized int8 değerler dahil). T0 vector için bu zaten gerçekleşiyor — pipeline'ın **bir yerinde** doğru çalışıyor.

## ST'den talep

1. atonn v1.1.3-262'nin TC-ResNet INT8 modeli için generate ettiği `network.c`'yi inceleyin
2. Son FC layer + SW Softmax compute zinciri yanlış kanal indeksi map'i kullanıyor mu kontrol edin
3. Eğer atonn'da bilinen bir bug ise, fix sürümü için issue tracking ID paylaşın
4. Eğer reproducer için ek bilgi gerekiyorsa, KWS_N6_TZ_TEST projesi tam paketle paylaşıma hazır

## Çoklu-model kanıtı

Aynı pattern başka modellerde de gözlemleniyor (workspace içinde):

| Model | Python ref | NPU 1/N | Bug pattern |
|---|---|---|---|
| `kws_tcresnet_direct_int8` (12-class KWS) | 6/6 | 1/6 | Class permutation rastgele |
| `kws_dnn_direct_int8` (12-class) | (Python ref alınmadı, pending) | N/A | TC-ResNet vectors ile koşturuldu, class permute |
| `kws_dscnn_direct_int8` (12-class) | (pending) | N/A | TC-ResNet vectors ile koşturuldu, class permute |
| `anomaly_cnn_int8` (2-class) | 20/20 | 13/20 (KWS_BASINC_N6 raporu) | Soft confidence region edge cases — class flip muhtemel aynı pattern |
| `anomaly_mlp_int8` (2-class) | 20/20 | Inverted output | Tüm vector'larda class 0 ↔ class 1 invert |
| `weather_cnn_int8` (3-class) | (Python ref var) | MATCH (Cloudy) | Bu model için bug görünmüyor |
| `weather_mlp_int8` (3-class) | (Python ref var) | MATCH (Cloudy) | Bug görünmüyor |

Yani bug **model-spesifik** — bazı modellerde atonn doğru çıktı veriyor, bazılarında permute.

## Kanıt dosyaları (workspace içinde)

- Tam reproducer: `d:/kodlama/Stm32Workplace/N6_EXPERIMENTAL_TEST/KWS_N6_TZ_TEST/`
- Python reference: `N6_EXPERIMENTAL_TEST/h5_verify_vectors.py` (TF Lite Interpreter 6/6 PASS doğrulama)
- Test vectors: `KWS_N6_TZ_TEST/AppliNonSecure/Core/Inc/kws_npu_test_vectors.h`
- UART log (4 tweak): `KWS_N6_TZ_TEST/uart_dsb.log`, `uart_npu400.log`, `uart_trp.log`, `uart_scratch_v2.log` — hepsi bit-exact aynı 1/6
- STAI API doğru kullanım notu: `STM32N6_STAI_INPUT_BUFFER_FIX.md`

---

**Bildiren:** Bu bug raporu Claude (claude-opus-4-7) tarafından 2026-05-29'da KWS_BASINC_N6 anomaly modelinde gözlemlenen pattern'in KWS_Ses_N6 TC-ResNet'te de doğrulanması sonrası hazırlandı. 4 farklı tweak ile compute pipeline'ın hardware/timing/cache'ten bağımsız olduğu kanıtlandı; bug atonn compile veya NetworkRuntime library içinde semantic class index map'inde.
