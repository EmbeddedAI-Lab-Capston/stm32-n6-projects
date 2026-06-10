# STM32N6 NPU Projesi — STOP Kararı

**Tarih:** 2026-05-30
**Durum:** **DURDURULDU** — atonn v1.1.3-262 ST tarafı bug bekleniyor.

---

## Karar gerekçesi

STM32N6 Neural-ART NPU platformuna **STEdgeAI 4.0.0 / atonn v1.1.3-262** ile 7+ farklı INT8 model deploy edildi (TC-ResNet, anomaly_cnn/mlp, weather_cnn/mlp, wisdm_cnn1d/mlp). Hepsinde aynı pattern gözlendi:

- ✅ **NPU compute path sağlıklı çalışıyor** — latency rakamları deterministik (std<500 cycles), beklenen mertebelerde (~1-3 ms tiny model'ler için, ~3 ms DS-CNN için, NPU acceleration H7 CPU'ya göre 6.9×-19.9× hızlı).
- ⚠ **Accuracy: 0/N için Python TFlite referansı ile uyumsuz argmax** — magnitude doğru çapta (sum=softmax=1.0), input-reactive (STAI scratch fix etkin), AMA compute path Python ile **byte-byte uyumsuz** sonuç üretiyor.

### Doğrulanan bug

- ST Community forumlarında aynı sorunun bağımsız raporları mevcut (Bölüm: web referansları aşağıda).
- 5+ hipotez testi (input transpose, `--no-onnx-optimizer`, `--no-outputs-allocation`, `--outputs-ch-position chlast/chfirst`, hex dump) hiçbiri NPU compute output'unu Python TFlite ile uyumlu hale getirmedi.
- Bu, **kullanıcı tarafında fix edilemez** — atonn compile path'inde compiler bug.

### CPU SW workaround denendi — kabul edilmedi

`stedgeai generate --st-neural-art FLAG'siz` ile CPU SW lite_operators runtime'a düşmek **6/6 PASS** veriyor (WISDM CNN1D + MLP doğrulandı), ama:

- NPU acceleration'ı tamamen iptal eder (51× yavaş CNN1D'de).
- N6 platform seçim amacını sıfırlar (H7 üzerinde aynı modeli CMSIS-NN ile 7× daha hızlı çalıştırmak mümkün).
- Demo/IRL açısından mantıklı bir konum değil.

**Sonuç: ST'den atonn fix sürümü gelene kadar N6 NPU yolu DURDURULDU.**

---

## Geride bırakılan ürünler

### Çalışan altyapı (atonn fix gelince yeniden kullanılır)

- `STM32N6-GettingStarted-Audio/` — ST resmi referans
- `KWS_OLARTIKSES_N6/` — KWS_N6_FINAL TZ chain template
- `N6_EXPERIMENTAL_TEST/KWS_BASINC_N6_NPU/` — BME280 + 4 model template
- `N6_EXPERIMENTAL_TEST/KWS_DEPLOY_N6_NPU/` — MPU6050 + 2 WISDM model template
- `N6_EXPERIMENTAL_TEST/KWS_N6_SES_*/` — TC-ResNet + DS-CNN + DNN ses modelleri

### Bug raporu dosyaları

- `STM32N6_STAI_INPUT_BUFFER_FIX.md` — STAI scratch fix (gerçek input buffer adresi)
- `STM32N6_ATONN_CLASS_PERMUTATION_BUG.md` — ATONN class permutation bug analizi
- `STM32N6_NS_TUZAKLAR.md` — N6 NS bring-up tuzakları
- `N6_EXPERIMENTAL_TEST/KWS_DEPLOY_N6_NPU_FINAL_RAPOR.md` — son rapor (CPU SW workaround dahil)

### Memory (gelecek session referansı)

- `stm32n6_atonn_class_permutation_bug.md`
- `stm32n6_stai_input_buffer_fix.md`
- `stm32n6_atonn_cpu_sw_workaround.md` — CPU SW geçici yol (kullanılmıyor, sadece referans)
- `stm32n6_tz_mandatory.md`, `stm32n6_ns_side_pll_fix.md`, `stm32n6_cpu_dcache_npu_coherency.md`, `stm32n6_i2c_dual_bus_diagnostic.md`

### CSV (BenchmarkOzet/benchmark_MASTER.csv)

NPU bench rakamları kayıtlı, accuracy notunda ATONN bug işaretli. Latency rakamları gerçek (atonn fix sonrası accuracy düzelir, latency aynı kalır).

---

## Atonn fix sürümü çıkınca yeniden başlama planı

1. STEdgeAI yeni sürüm release notes'ı kontrol et — "output channel ordering", "atonn compile fix" araması yap.
2. Mevcut `KWS_BASINC_N6_NPU` projesinde tek model (anomaly_cnn) yeniden generate et yeni sürümle.
3. APP_MODE_TEST ile 20 vec × Python TFlite ref → byte-byte uyum kontrol.
4. Uyum varsa diğer projeleri (KWS_DEPLOY_N6_NPU, KWS_Ses_N6) yeniden generate + benchmark + accuracy.
5. CSV güncelle, raporları "FIXED" notuyla işaretle.

---

## Web referansları

- [ST Community: NPU inference problems](https://community.st.com/t5/edge-ai/some-problems-about-using-the-npu-inference-of-the-stm32n6/td-p/817378)
- [ST Community: ONNX Python vs target mismatch](https://community.st.com/t5/edge-ai/stm32n6-onnx-model-performs-well-in-python-including-st/td-p/879492)
- [ST Community: two outputs different on target](https://community.st.com/t5/edge-ai/the-result-of-onnx-model-validate-on-target-has-two-different/td-p/826639)

---

**Bitiş — N6 NPU yolu bekleme modunda, H7 üzerinde çalışan KWS_Basinc_H7 + KWS_Ses_H7 + KWS_Deploy referans projeleri tek geçerli platform.**
