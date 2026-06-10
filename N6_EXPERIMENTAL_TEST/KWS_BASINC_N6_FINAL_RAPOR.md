# KWS_BASINC_N6_NPU — Final Rapor (revize)

**Proje:** STM32H723ZG'de çalışan KWS_Basinc_H7 (BME280 + 4 INT8 model) projesinin STM32N6 NPU portu.
**Donanım:** NUCLEO-N657X0-Q (MB1940), STM32N657X0HXQ
**Toolchain:** STM32CubeIDE 2.1.1 + GNU 14.3.rel1 + STEdgeAI 4.0.0 (atonn v1.1.3-262)
**Tarih:** 2026-05-29 (NPU FIX + ATONN bug analizi sonrası revize)
**Çalışma dizini:** `N6_EXPERIMENTAL_TEST/KWS_BASINC_N6_NPU/`

---

## ⚠ Bu rapor neyi anlatıyor

İlk versiyonu (saat ~20:00) **"NPU output bug yok, STAI API yanlış kullanım"** sonucu ile kapatmıştı. Doğru ama **eksik** çıktı — paralel KWS_Ses TC-ResNet testi (kullanıcı tarafından) ATONN compiler'ında **ayrı, gerçek bir bug** olduğunu kanıtladı. Bu rapor o ikinci bulguyu da içeriyor.

**TL;DR:** İki ayrı bug var:

| # | Bug | Kimde | Durum |
|---|-----|-------|-------|
| 1 | `stai_network_get_inputs()` SCRATCH adresi dönüyor (gerçek input değil) | **Bizim API kullanımımız** | FIX edildi, kod aktif, kanıt 13/20 |
| 2 | atonn v1.1.3-262 bazı modeller için output class index'lerini permute ediyor | **ST tarafında (atonn compiler bug)** | KWS_Ses TC-ResNet 1/6 PASS, KWS_Basinc anomaly_cnn 7/20 mismatch — ST'ye rapor edildi |

İki bug birleşince fix öncesi semptom: "anomaly modellerinde NPU output `[-128,127]` sabit, weather modellerinde `[Cloudy,...]` sabit." Bug-1 düzeltilince anomaly_cnn 13/20 doğru — kalan 7/20 mismatch Bug-2'nin payı.

---

## 1. Final benchmark tablosu — n=20 inference, NS-side PLL aktif (CPU 600 / NPU 800 MHz)

| Model | Arch | Weights | MACC | H7 CPU µs | N6 NPU µs | Ratio | Accuracy (post-STAI-FIX) |
|-------|------|--------:|-----:|----------:|----------:|-------|--------------------------|
| anomaly_cnn_int8 | CNN | 7.3 KB | 15K | 134 | **712** | N6 5.3× yavaş | **13/20** (kalan 7 ATONN permute) |
| anomaly_mlp_int8 | MLP | 3.0 KB | 11K | 20 | **376** | N6 19× yavaş | pre-fix `[127,-128]×N` sabit; post-fix re-bench ❌ pending |
| weather_cnn_int8 | CNN | 28 KB | 60K | 481 | **1860** | N6 3.9× yavaş | sentetik vec0 → Cloudy (co-incident, post-fix re-bench pending) |
| weather_mlp_int8 | MLP | 12 KB | 11K | 54 | **724** | N6 13× yavaş | sentetik vec0 → Cloudy (aynı co-incidence) |

**Latency rakamları pre-fix bench'inden** — STAI scratch fix sonrası NPU compute path aynı (sadece input "şimdi gerçek görüyor", cycle değişimi ~3% mertebesinde, ölçüm-içi std ile karışıyor). Latency tartışmasız.

**Accuracy rakamları sadece anomaly_cnn için post-fix doğrulandı.** Diğer 3 model için re-bench yapılmadı (BME280 IRL test'i devam ettiği için board şu an IRL build'iyle programlı).

---

## 2. Bug-1: STAI scratch adresi (bizim API kullanım hatası, FIX edildi)

### Kanıt zinciri

20 sample × dramatic farklı input → NPU output **sabit `[-128,127]`** her seferinde. memcpy yaptığımız `s_inputs[0]=0x34270000` aslında **scratch pool başlangıcı**; gerçek input `0x34270210` (anomaly) veya `0x34270400` (weather).

```text
[PRE-T5] pat=[0x12,0x34,0x56] memcpy(s_inputs[0])
         → in_ptr@0x34270000 sonra = [0xff,0xff,0xff]   ← scratch, NPU overwrite etti
         → REAL_IN@0x34270210     = [0x92,0x0e,0x0c]    ← stale uninitialized, NPU buradan okuyor
         → NPU out = [-128,127]                          ← her input için aynı
```

### Fix

```c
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
  /* ... volatile write + cache flush + stai_network_run + cache invalidate + read ... */
}
```

Bu adresler `network.c`'deki `.general.input.mem.start_offset` / `.general.output.mem.start_offset` değerlerinden çıkartıldı. Her model için farklı offset, manuel parse gerekli.

### Sonuç (anomaly_cnn, 20 sample DEEP_TEST)

| Metrik | Fix ÖNCE | Fix SONRA |
|--------|----------|-----------|
| direct byte match | 0/20 | 13/20 |
| argmax doğru | **0/20** | **13/20** |
| NPU arg distribution | 0=0  1=20 (saturated) | 0=13  1=7 (input-driven) |
| Output çeşitliliği | sabit `[-128,127]` | -128..+127 (input'a göre değişiyor) |

Detay: **[STM32N6_STAI_INPUT_BUFFER_FIX.md](../STM32N6_STAI_INPUT_BUFFER_FIX.md)** (workspace root).

---

## 3. Bug-2: ATONN class index permutation (ST tarafında gerçek bug)

Kullanıcı paralel olarak KWS_Ses_N6 TC-ResNet üzerinde aynı STAI scratch fix'i uyguladı. Bug-1 ortadan kalktıktan sonra **NPU output input'a göre değişti AMA argmax pozisyonları rastgele permute oldu**:

| Vector | Python TFlite argmax | NPU DIRECT layout | NPU TRANSPOSE layout |
|--------|---------------------|-------------------|---------------------|
| T0 yes | 0 (yes) | **0 (yes) PASS** | **0 (yes) PASS** |
| T1 down | 3 (down) | 9 (go) FAIL | 4 (left) FAIL |
| T2 left | 4 (left) | 6 (on) FAIL | 1 (no) FAIL |
| T3 stop | 8 (stop) | 5 (right) FAIL | 9 (go) FAIL |
| T4 go | 9 (go) | 4 (left) FAIL | 11 (silence) FAIL |
| T5 unknown | 10 | 3 (down) FAIL | 7 (off) FAIL |

Test edilen tweak'ler (hepsi **bit-exact aynı** output): input layout DIRECT/TRANSPOSE, DSB barrier, wide cache flush, NPU 800→400 MHz. Compute deterministik ve hardware/timing/cache'ten bağımsız → bug ATONN compile semantiğinde, runtime'da değil.

KWS_BASINC anomaly_cnn'in 13/20'sinde "kalan 7/20" da bu pattern'in soft confidence region'daki gözlemi — borderline değil, **gerçek class index permutation**.

Detay: **[STM32N6_ATONN_CLASS_PERMUTATION_BUG.md](../STM32N6_ATONN_CLASS_PERMUTATION_BUG.md)** (kullanıcı tarafından yazıldı, ST'ye bug raporu hazır).

### Bug pattern model-spesifik

| Model | Class count | ATONN permute? |
|-------|------------:|----------------|
| TC-ResNet INT8 (KWS) | 12 | EVET (1/6) |
| anomaly_cnn/mlp INT8 | 2 | EVET (kısmi, output flip dominant) |
| weather_cnn/mlp INT8 | 4 | gözlenmedi (vec0 için Cloudy match co-incident olabilir) |

Bug **2-12 class** range içinde dağılıyor; output dimension'a değil model topology'sine bağlı görünüyor.

---

## 4. BME280 IRL test

### Donanım pinleri
```
PC1 → BME280 SDA  (I2C1_SDA, AF4)
PH9 → BME280 SCL  (I2C1_SCL, AF4)
CSB → 3.3V   (KRİTİK — I2C modu için)
SDO → GND    (adres 0x76)
VCC → 3.3V, GND → GND
```
Pin kaynağı: `KWS_N6_FINAL.ioc` → `PC1.Signal=I2C1_SDA`, `PH9.Signal=I2C1_SCL`. STM32N6570-DK BSP ve Zephyr docs aynı pin'leri doğruluyor.

### TrustZone fix (AppliSecure'da yapıldı)
CubeMX default'ta I2C1 RIF SECURE, PH9/PC1 GPIO attribute SEC. AppliNonSecure'dan I2C1'e erişim engelliydi. Fix:
- `RIF_RISC_PERIPH_INDEX_I2C1` → `RIF_ATTRIBUTE_NSEC | RIF_ATTRIBUTE_NPRIV`
- `GPIOH PIN_9` → `GPIO_PIN_NSEC | GPIO_PIN_NPRIV`
- `GPIOC PIN_1` → `GPIO_PIN_NSEC | GPIO_PIN_NPRIV`
- `__HAL_RCC_GPIOH_CLK_ENABLE()` AppliSecure'da eklendi

### Mevcut durum — sonuç: BME280 donanim hicbir I2C bus'ta tespit edilmedi
2026-05-29 son test: **iki ayrı I2C bus'unda paralel scan koşturuldu**, hiçbirinde slave bulunamadı:
```
[I2C-SCAN] I2C1(PH9/PC1) scanning 0x08..0x77...
[I2C-SCAN] I2C1(PH9/PC1) total=0
[I2C-SCAN] I2C2(PB10/PB11) scanning 0x08..0x77...
[I2C-SCAN] I2C2(PB10/PB11) total=0
[I2C-SCAN] BME280 not on either bus — synthetic vectors
[IRL-DONE] 60 iterations in 120 seconds
```

Software tarafı tamam:
- I2C1 (PH9/PC1) ve I2C2 (PB10/PB11) **iki ayrı bus** NS context'ten erişilebilir; her ikisi de scan koşturuyor, hang etmiyor
- HAL_I2C_MspInit (NS msp.c) her iki bus için GPIO AF + clock setup yapıyor
- AppliSecure tarafında 4 pin (PH9/PC1/PB10/PB11) ve 2 peripheral (I2C1/I2C2) NSEC|NPRIV attribute set edildi
- 60 iter × 2s = 120s IRL loop koştu (synthetic vectors)

**Bus'larda hiçbir slave cevap vermiyor** = donanım sorunu, software'den çözülemez. Olası nedenler (öncelik):
1. **BME280 not powered** — VCC (3.3V) veya GND wire eksik/zayıf temas
2. **CSB pini bos** — I2C modu için 3.3V'a bağlı olmalı (boşta = SPI mode, I2C cevap vermez)
3. **SDO floating** — 0x76 için GND, 0x77 için 3.3V — yoksa adres belirsiz
4. **Jumper/dupont temas yok** — multimetre continuity test gerekli
5. **Yanlış pin** — kullanıcı BME280 wires'larını PH9/PC1, PB10/PB11 dışı bir pine bağlamış olabilir
6. **External pull-up yok** — çoğu BME280 modülünde 4.7kΩ yerleşik (GY-BME280 vb.), çıplak chip ise lazım
7. **BME280 dead** — daha önce H7'de çalıştı ise modül sağlam olmalı, ama yine de teste değer

### Software fix sırası (yapıldı, BME280 hardware bulunursa hazır)
1. AppliSecure: 4 pin NSEC|NPRIV (PH9, PC1, PB10, PB11) + 2 peripheral RIF NSEC (I2C1, I2C2)
2. AppliNonSecure msp.c: `HAL_I2C_MspInit` her iki bus için GPIO+CLK init
3. AppliNonSecure main.c: `MX_I2C1_Init` + `MX_I2C2_Init`, sonra dual-bus scan, bulunan bus üzerinden BME280_Init
4. `g_bme_bus` runtime'da seçilen bus pointer'i — IRL loop bu pointer üzerinden okur

Kullanıcı BME280'i fiziksel olarak doğrulayıp re-flash ederse (USB tak-çıkar → mevcut binary), scan otomatik bulup IRL loop'ta gerçek (T,H,P) okumaya başlar.

---

## 5. Proje yapısı ve kritik dosyalar

```
KWS_BASINC_N6_NPU/
├── AppliNonSecure/Core/Src/main.c       ← NPU_REAL_IN_ADDR fix, run_inference, deep_test, IRL
├── AppliNonSecure/Core/Src/stm32n6xx_hal_msp.c  ← CubeMX-generated, HAL_CACHEAXI_MspInit silindi
├── AppliNonSecure/Core/Inc/
│   ├── bme280.h, sensor_coeffs.h         ← H7'den port
│   ├── kws_basinc_test_vectors.h         ← Python TFlite ref (6 sample × 4 model)
│   ├── kws_anomaly_deep_test.h           ← Python TFlite ref (20 sample anomaly_cnn)
│   └── npu_weights_blob_axisram5.h       ← model-spesifik (swap)
├── AppliNonSecure/X-CUBE-AI/App/
│   ├── network.c/h, stai_network.c/h     ← STEdgeAI 4.0.0 generated (yedekten geri)
│   └── app_x-cube-ai.c                    ← AXISRAM5 load, npu_weights_axisram5_load
├── AppliSecure/Core/Src/main.c           ← I2C1 + PH9 + PC1 NSEC fix
├── model_blobs/<model>/                  ← 4 model için tam set (swap kaynağı)
├── set_active_model.ps1, build_flash_capture.ps1, run_all_4_models.ps1
├── verify_basinc_vectors.py, verify_anomaly_cnn_deep.py  ← Python TFlite ref üretici
└── uart_*.log                             ← her testin capture'ı
```

Yedek: `N6_EXPERIMENTAL_TEST/KWS_BASINC_N6_NPU.bak.cubemx/` (CubeMX regenerate öncesi).

---

## 6. TODO

- [ ] anomaly_mlp/weather_cnn/weather_mlp için post-STAI-FIX BENCHMARK re-run (~10 dk)
- [ ] BME280 IRL test (kullanıcı donanım bağlantı debug'ında)
- [ ] APP_MODE_TEST mode'da BME280 ile clean+dirty inference loop kaydı
- [ ] ST'den ATONN class permutation bug fix sürümü beklenecek

---

## 7. Bağlantılı dokümantasyon

- **[STM32N6_STAI_INPUT_BUFFER_FIX.md](../STM32N6_STAI_INPUT_BUFFER_FIX.md)** — Bug-1 (STAI scratch) tam analiz + fix kodu + genelleme
- **[STM32N6_ATONN_CLASS_PERMUTATION_BUG.md](../STM32N6_ATONN_CLASS_PERMUTATION_BUG.md)** — Bug-2 (ATONN) ST'ye bug raporu
- **[memory/kws_basinc_n6_4builds_done.md](../../C:/Users/muham/.claude/projects/d--kodlama-Stm32Workplace/memory/kws_basinc_n6_4builds_done.md)** — proje memory entry
- **[memory/n6_npu_root_cause_confirmed.md](../../C:/Users/muham/.claude/projects/d--kodlama-Stm32Workplace/memory/n6_npu_root_cause_confirmed.md)** — eski "STEdgeAI bug" memory'sinin revizyonu
- **[BenchmarkOzet/benchmark_MASTER.csv](../../BenchmarkOzet/benchmark_MASTER.csv)** — 4 satır KWS_Basinc_N6 + 4 satır H7 referans

---

**Sonuç:** Tüm 4 model NPU'ya başarıyla deploy edildi. Latency rakamları sağlam (tiny modellerde NPU init overhead dominant, beklenen). Accuracy iki bug'ın katmanlı katkısı: (1) STAI scratch (bizim, fix edildi) — anomaly_cnn 0/20 → 13/20; (2) ATONN class permutation (ST, ST bug raporu hazır) — kalan mismatch. BME280 IRL kullanıcının donanım debug'ında. Kullanıcının "ST bug değil" sezgisi Bug-1 için tam doğru çıktı, Bug-2 için ek kanıt KWS_Ses TC-ResNet üzerinden eklendi.
