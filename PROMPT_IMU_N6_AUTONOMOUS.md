Bu yeni bir Claude Code session. Sen önceki konuşmaların hiçbirini bilmiyorsun.
Önce bağlamı okuyacaksın, sonra net bir görevin var. Türkçe yanıtla.

GENEL FELSEFE: Sen otonom çalışacaksın. Hata aldığında DURMA, ANALİZ ET,
DÜZELT, DEVAM ET. Kullanıcı geri dönmek istemiyor. Sadece 2 build'in TAMAMI
hazır olduğunda + UART'tan tüm CSV satırları doldurulduğunda + IOC pin haritası
çıkarılıp kullanıcıya bağlantı şeması bildirildiğinde + final rapor hazır olduğunda — DUR.
Ondan önce kullanıcıya soru sorma, oyalama. Karar verirken takılırsan mantıklı
varsayım yap + notlara belirt.

PROJE TAM SIFIRDAN OLUŞTURMUYORSUN. KWS_BASINC_N6_NPU projesi son template
(BME280 + 4 INT8 model, TZ chain hazır, dual-bus I2C scan, STAI scratch fix
uygulanmış). Onu klonlayıp MPU6050 IMU sensor + 2 WISDM model loop'a dönüştüreceksin.

## BAĞLAM (önce hepsini OKU, sonra başla)

Workspace: d:\kodlama\Stm32Workplace

### Mevcut durum (oku, anla, dokunma):

1. **KWS_Deploy/** — H7 (STM32H723ZG) üzerinde MPU6050 + WISDM/UCI-HAR modelleri
   çalışan referans. X-CUBE-AI 10.2.0, ai_network_* API.
   - `Core/Src/main.c` — MPU6050 driver inline (0x68 I2C addr, accel 4g, gyro 250dps)
     + WISDM/UCI-HAR dataset switch (DATASET_WISDM/DATASET_UCIHAR define)
     + StandardScaler norm (mean/std hardcoded notebook'tan)
     + WISDM: 200 sample × 3 axes × 20Hz, 6 class (A=Yürüme B=Koşma C=Merdiven D=Oturma E=Ayakta F=Yazma)
     + UCI-HAR: 561 pre-computed feature — MCU'da impractical
   - `Models/` — 6 tflite model:
     - wisdm_cnn1d_int8.tflite, wisdm_mlp_int8.tflite, wisdm_lstm_int8.tflite
     - ucihar_cnn1d_int8.tflite, ucihar_mlp_int8.tflite, ucihar_lstm_int8.tflite
   - `UCI_HAR_STM32.ipynb`, `WISDM_STM32 (1).ipynb` — model training notebook'ları
     (norm parametreleri buradan alındı, ek norm parametresi gerekirse buraya bak)

2. **BenchmarkOzet/benchmark_deploy_imu_h723zg.csv** — H7 IMU benchmark referansı:
   - wisdm_cnn1d_int8: 15.87 ms, IRL=YES (gerçek MPU6050 test edildi, oturma/ayakta/yazma sınıfları çalışıyor)
   - wisdm_mlp_int8: 0.69 ms, IRL=NO
   - wisdm_lstm: SKIP (X-CUBE-AI compile hatası)
   - ucihar_*: SKIP (561 feature impractical)

3. **N6_EXPERIMENTAL_TEST/KWS_BASINC_N6_NPU/** — SON N6 PROJE TEMPLATE (klonlayacağın baz):
   - TZ chain hazır (FSBL + AppliSecure + AppliNonSecure), STEdgeAI 4.0.0/atonn v1.1.3-262
   - **STAI scratch addr fix uygulanmış** — `NPU_REAL_IN_ADDR` hardcoded define
   - **Dual-bus I2C scan** — I2C1 (PH9/PC1) + I2C2 (PB10/PB11) paralel tara, bulduğu bus'tan oku
   - **HAL_I2C_MspInit** stm32n6xx_hal_msp.c'de hazır (her iki bus için GPIO AF + clock)
   - **AppliSecure SystemIsolation_Config** — 4 pin (PH9/PC1/PB10/PB11) NSEC + 2 peripheral (I2C1/I2C2) NSEC
   - **NS-side PLL fix** uygulanmış — AppliSecure FSBL clock guard bypass'lı, AppliNonSecure'dan HAL_RCC_OscConfig
     ile CPU 600 MHz / NPU 800 MHz aktif (bazı modellerde NPU 400 MHz gerekebilir, KWS_DSCNN örneği)
   - APP_MODE_TEST + APP_MODE_DEEP_TEST + APP_MODE_IRL + APP_MODE_BENCHMARK switch
   - 4 ELF build pipeline (FSBL + AppliSecure + AppliNonSecure) test edilmiş
   - CLI flash pipeline (run_v5.gdb + uart_logger_v2.ps1) ÇALIŞIYOR
   - `build_flash_capture.ps1` — model spesifik build+flash+capture script
   - `KWS_BASINC_N6_FINAL_RAPOR.md` — rapor şablonu (örnek olarak bak)

4. **KWS_BASINC_N6_NPU.bak.cubemx/** — KWS_BASINC yedeği (161 MB, dokunma)

5. **STM32N6_STAI_INPUT_BUFFER_FIX.md** + **STM32N6_ATONN_CLASS_PERMUTATION_BUG.md** (workspace root) —
   N6 NPU iki kritik bug'ın tam analizi. MUTLAKA OKU.

6. **Auto-memory dosyaları** (`C:\Users\muham\.claude\projects\d--kodlama-Stm32Workplace\memory\`):
   - **MEMORY.md** (index) — tüm memory dosyalarına link
   - **stm32n6_stai_input_buffer_fix.md** — stai_network_get_inputs() SCRATCH dönüyor, hardcoded addr workaround
   - **stm32n6_atonn_class_permutation_bug.md** — atonn v1.1.3 output class permute, ST gerçek bug
   - **stm32n6_i2c_dual_bus_diagnostic.md** — TZ I2C bring-up + dual-bus scan pattern
   - **stm32n6_ns_side_pll_fix.md** — AppliNonSecure'dan PLL setup, FSBL guard bypass
   - **stm32n6_cpu_dcache_npu_coherency.md** — mcu_cache + npu_cache iki ayrı flush gerek
   - **stm32n6_tz_mandatory.md** — TZ kapatılamaz, FSBL+S+NS zorunlu
   - **kws_basinc_n6_4builds_done.md** — son KWS_BASINC sonuç özeti
   - **n6_experimental_test_status.md** — CLI pipeline pattern
   BUNLARI ÖNCE OKU.

## ÖNEMLİ ÖNCEDEN ÖĞRENİLENLER (önceki session'larda kanıtlandı)

### A) Flash + UART tam CLI'dan otomatize — KANITLANDI
ST-LINK gdbserver `-k` (--initialize-reset) flag'i kritik. CubeIDE GUI YOK.

PATH'ler:
- gdbserver: `C:\ST\STM32CubeIDE_2.1.1\STM32CubeIDE\plugins\com.st.stm32cube.ide.mcu.externaltools.stlink-gdb-server.win32_2.2.400.202601091506\tools\bin\ST-LINK_gdbserver.exe`
- arm-none-eabi-gdb: `C:\ST\STM32CubeIDE_2.1.1\STM32CubeIDE\plugins\com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32.14.3.rel1.win32_1.0.100.202602081740\tools\bin\arm-none-eabi-gdb.exe`
- -cp (CubeProgrammer): `C:\ST\STM32CubeIDE_2.1.1\STM32CubeIDE\plugins\com.st.stm32cube.ide.mcu.externaltools.cubeprogrammer.win32_2.2.400.202601091506\tools\bin`
- STEdgeAI 4.0.0: `C:\ST\New_STEdgeAI\4.0\Utilities\windows\stedgeai.exe`

Template script: `N6_EXPERIMENTAL_TEST/KWS_BASINC_N6_NPU/build_flash_capture.ps1` — model+capture saniye parametreli, kopyala+adapt et.
UART logger: `uart_logger_v2.ps1` — StreamWriter + ReadExisting() pattern (eski v1 paket kayıp ediyordu).
UART config: COM9 @ 209700 baud (115200 değil!).

### B) STAI scratch addr bug — KESİN bilinen bug, fix uygula
`stai_network_get_inputs()` aktivasyon havuzunun SCRATCH başlangıç adresini döner, gerçek input buffer'ı DEĞİL.
Memcpy yapılan adres NPU compute'a giden veriyi DEĞİŞTİRMEZ.

**Fix:** Her `stedgeai generate` sonrası `network.c`'den hardcoded adresleri çıkar:
```bash
grep -E "\.(general\.input|general\.output)\.mem\.start_offset" path/to/network.c | head -3
```
Yorum satırında `Equivalent hex address = 0xXXXXXXXX` formatında. Bu adresleri define'a yaz:
```c
#define NPU_REAL_IN_ADDR   0x342702YYUL  /* network.c'den, model spesifik */
#define NPU_REAL_OUT_ADDR  0x342702ZZUL
```
`run_inference()` içinde `s_inputs[0]` ASLA kullanma, volatile pointer ile `NPU_REAL_IN_ADDR`'a yaz.
Doğrulama: 3 dramatic farklı input (all-0, all-127, all-128) → output farklı çıkmalı.

### C) ATONN class permutation bug — ST tarafı gerçek bug
atonn v1.1.3-262 bazı modellerin output class index'lerini rastgele permute ediyor.
Aynı .tflite Python'da tam doğru, NPU'da çoğu vector yanlış argmax veriyor — magnitude doğru, slot pozisyonu yanlış.
TC-ResNet 1/6 PASS, anomaly_cnn 13/20 PASS gözlemlendi. 4-class modellerde daha az gözlendi.
**Bu bug fix EDİLEMEZ kullanıcı tarafından** — ST'ye raporlandı (STM32N6_ATONN_CLASS_PERMUTATION_BUG.md root).
Sen yapacaksın: Python TFlite referans 6/6 vs NPU sonuç compare et, mismatch görürsen notlara "ATONN class permutation bug — STM32N6_ATONN_CLASS_PERMUTATION_BUG.md'ye bak" yaz, devam et.

### D) STM32N6 TrustZone ZORUNLU
TZ mimari olarak kapatılamaz. Tek-binary boot etmez. FSBL+S+NS şart.
KWS_BASINC_N6_NPU iskeletini KORU, dokunma — sadece MPU6050 + 2 model işine adapte et.

### E) STEdgeAI 4.0.0 / atonn v1.1.3 — sürüm kilit
stedgeai generate kullan, --st-neural-art default@<config>.json ile.
Sürüm KWS_BASINC_N6_NPU ile aynı kalmalı.

### F) NPU + tiny model — overhead beklentisi
WISDM modelleri H7 CPU'da 0.69 ms (MLP) ile 15.87 ms (CNN1D) arası. NPU init overhead (CACHEAXI, ATON init, weight load, cache flush) inference'tan büyük olabilir.
**Functional test yap, "NPU hızlı" demek zor.** CSV notlara "NPU latency includes init overhead — tiny model" yaz.

### G) MPU6050 hardware
- I2C address 0x68 (AD0 GND) veya 0x69 (AD0 3.3V)
- Internal pull-up YOK — external 4.7kΩ gerekli (GY-521 modülünde yerleşik)
- VLOGIC ve VCC ayrı bacaklar — ikisi de 3.3V'a bağlanmalı
- WHO_AM_I register 0x75 → 0x68 dönmeli (sanity check)
- Sample rate: WISDM için 20 Hz (SMPLRT_DIV = 49)
- Accel scale: ±4g (sensitivity 8192 LSB/g) — WISDM norm parametresi buna göre kalibre

### H) NUCLEO-N657X0-Q I2C pin bilinmiyor — IOC tarayarak çıkar
KWS_BASINC_N6_NPU template'inde 2 I2C bus tanımlı:
- I2C1: PH9 (SCL) + PC1 (SDA), AF4
- I2C2: PB10 (SCL) + PB11 (SDA), AF4

**Önceki session'da kullanıcı BME280'i bağladı ama dual-bus scan'de hiçbir bus'ta bulunamadı** — fiziksel wiring tarafı doğrulanmadan IRL tamamlanamadı.
Yeni projede de **dual-bus scan tut**, kullanıcı sensörü bağladığında otomatik bulsun.

### I) Cache flush — iki ayrı flush gerek
NPU compute'a giden ve NPU'dan dönen buffer'lar için:
1. `mcu_cache_clean_range(addr, size)` — CPU D-cache → RAM
2. `npu_cache_clean_invalidate_range(addr, size)` — NPU CACHEAXI sync
Tek başına npu_cache_* yetmez, kanıtlandı.

### J) NS-side PLL fix
AppliSecure FSBL clock guard çakışıyor. AppliNonSecure'dan HAL_RCC_OscConfig + HAL_RCC_ClockConfig çağrısı çalışıyor — CPU 600 MHz / NPU 800 MHz aktif. KWS_BASINC_N6'da pattern uygulanmış, klonladığında geliyor.
Bazı modellerde NPU 800 MHz hang ediyor (KWS_DSCNN örneği), 400 MHz'e düş (IC11 div 3→6) — sadece o modelde dene.

### K) CubeMX KESINLIKLE KULLANMA — SIFIR IDE ETKİLEŞİMİ
**KULLANICI CUBEMX/CUBEIDE'ye HİÇ DOKUNMAYACAK. Her şeyi sen yapacaksın, manuel.**

- `.ioc` dosyası **plain text key=value format** — sen Read tool ile aç, parse et, pin atamalarını çıkar
- Pin haritasını grep ile öğren: `grep -E "^P[A-Z][0-9]+\.Signal=" KWS_N6_FINAL.ioc`
- Tüm GPIO + I2C + clock config'i **manuel HAL kodu** ile yaz (KWS_BASINC_N6_NPU patterni — main.c'de MX_* fonksiyonları + msp.c'de HAL_*_MspInit)
- CubeMX Generate Code ÇAĞIRMA, CubeIDE açma talebinde BULUNMA, kullanıcıdan IOC değiştirmesini İSTEME

**Eğer pin değiştirmen gerekirse (örn. MPU6050 için yeni I2C bus):**
1. .ioc'u DEĞİŞTİRME (yan etkileri var, CubeMX yeniden generate yapınca tutarsızlık)
2. Doğrudan kodda yeni pin tanımla:
   - AppliSecure'da `HAL_GPIO_ConfigPinAttributes` ile NSEC|NPRIV
   - AppliNonSecure msp.c'de `HAL_I2C_MspInit` içinde GPIO_AF + clock
   - AppliNonSecure main.c'de `MX_I2C?_Init`
3. .ioc ile tutarsız kalır ama önemli değil — IOC sadece referans, gerçek konfig kodda

**Eğer KWS_BASINC_N6_NPU'da olmayan yeni bir peripheral lazımsa** (örn. SPI):
- Manuel olarak peripheral handle deklarasyonu + MX_*_Init + msp.c MspInit + RIF setup
- Pattern için KWS_BASINC_N6_NPU/AppliNonSecure/Core/Src/main.c'deki MX_I2C2_Init + stm32n6xx_hal_msp.c'deki HAL_I2C_MspInit'e bak
- AppliSecure tarafında peripheral RIF NSEC + GPIO pin attribute NSEC mutlaka

**TEMPLATE'i klonlayıp adapte et — sıfırdan IOC çıkarma**. KWS_BASINC_N6_NPU TZ chain + pin attribute + MspInit + RIF + cache + STAI fix hepsi hazır. Sen sadece BME280→MPU6050 ve 4→2 model değişikliği yapacaksın, geri kalan iskelet aynı kalır.

**ESCAPE HATCH — son çare:** Eğer IOC tarafında gerçekten tıkanırsan (örn. yeni bir peripheral lazım ama manuel HAL config çalışmıyor, RIF setup'ı çözemiyorsun, 3 build hatası üst üste IOC kaynaklı), o zaman **kullanıcıdan Generate Code istemek MÜMKÜN**. Kural:
1. Önce 3 retry kendin dene — manuel HAL, RIF inspect, KWS_BASINC pattern compare, memory dosyalarına bak
2. 3 retry sonrası hala fail → kullanıcıya şu net mesajla bildir:
   ```
   [BLOKE] Adım X: <kısa problem tanımı>. 3 manuel deneme fail.
   Çözüm: kullanıcı CubeMX'te şu değişikliği yapsın + Generate Code:
   - <net adım 1, örn: I2C3 ekle, pin PXY/PXZ ata, AppliNonSecure context'e taşı>
   - <net adım 2, örn: NVIC SAI1_B_IRQn AppliNonSecure işaretle>
   - Generate Code → sonrası ben halledeceğim (USER CODE + Middlewares + msp.c duplicate temizliği)
   Şimdi DURUYORUM, kullanıcı IDE'de adımı tamamlayıp 'devam' dediğinde geri dönüp:
     - Yedek al (robocopy /MIR <proj> <proj>.bak.cubemx_<ts>)
     - USER CODE blokları kontrol → boşaldıysa yedekten geri al
     - Middlewares/ST/AI sürüm kontrol → X-CUBE-AI 10.2 ise STAI 4.0.0'a geri çevir
     - stm32n6xx_hal_msp.c duplicate HAL_CACHEAXI_MspInit sil
     - subdir.mk pattern rule check (stm32n6xx_%.o: stm32n6xx_%.c)
     - 3 ELF build doğrula
   ```
3. Bu escape SADECE gerçek bloke için. "Daha kolay olur" diye değil — manuel HAL her zaman tercih edilir.

## GÖREVİN

KWS_Deploy N6 NPU portu. **2 satır CSV** oluştur:

| # | Proje | Model | Board | Runtime |
|---|---|---|---|---|
| 1 | KWS_Deploy_N6 | wisdm_cnn1d_int8 | STM32N657X0 | NPU |
| 2 | KWS_Deploy_N6 | wisdm_mlp_int8 | STM32N657X0 | NPU |

**ucihar_* ve wisdm_lstm**: SKIP. UCI-HAR 561 pre-computed feature istiyor (FFT etc. impractical MCU'da, H7'de de bilerek atlandı). LSTM modelleri X-CUBE-AI 10.2'de compile fail vermişti — atonn v1.1.3'de denenebilir ama büyük ihtimal yine fail. Eğer 2 WISDM build hızlı biterse opsiyonel olarak lstm bir dene; fail olursa CSV'de SKIP olarak işaretle.

## ÇALIŞMA DİZİNİ

**Yeni: `N6_EXPERIMENTAL_TEST/KWS_DEPLOY_N6_NPU/`** (tek klasör, 2 model compile-time ACTIVE_MODEL switch ile)

Template kaynağı: `N6_EXPERIMENTAL_TEST/KWS_BASINC_N6_NPU/` (TZ chain + dual-bus I2C + STAI fix + NS PLL fix hazır)
Driver kaynağı: `KWS_Deploy/Core/Src/main.c` (MPU6050 inline driver — kopyala+ayrıştır, mpu6050.c/.h yap)
Coeffs kaynağı: `KWS_Deploy/Core/Src/main.c` (DATASET_WISDM bloğu — NORM_MEAN/STD/class_labels)
Model kaynağı: `KWS_Deploy/Models/wisdm_cnn1d_int8.tflite + wisdm_mlp_int8.tflite`

## ADIMLAR (autonom)

### Adım 0 — Bağlam okuma (~2 saat)
1. `KWS_Deploy/Core/Src/main.c` TAM oku (DATASET_WISDM bloğu, MPU6050_Init, preprocess pattern, BENCHMARK loop)
2. `KWS_Deploy/WISDM_STM32 (1).ipynb` notebook'a hızlı bak — norm parametreleri ve label sırası doğrulama
3. Memory dosyaları (yukarıdaki MEMORY.md listesini sıra ile)
4. `STM32N6_STAI_INPUT_BUFFER_FIX.md` + `STM32N6_ATONN_CLASS_PERMUTATION_BUG.md` (workspace root)
5. `KWS_BASINC_N6_NPU/AppliNonSecure/Core/Src/main.c` yapısı (APP_MODE switch, run_inference, dual-bus scan)
6. `KWS_BASINC_N6_NPU/AppliSecure/Core/Src/main.c` (SystemIsolation_Config, NS PLL fix)
7. `KWS_BASINC_N6_NPU/KWS_N6_FINAL.ioc` — I2C pin atamaları (PH9/PC1, PB10/PB11) — yeni proje için aynı .ioc'u klonla, MPU6050 için yeni pin gerekirse SADECE inspect et, Generate Code ÇALIŞTIRMA
8. `KWS_BASINC_N6_FINAL_RAPOR.md` — rapor formatı örneği

### Adım 1 — KWS_DEPLOY_N6_NPU template klonu (~30 dk)
1. robocopy KWS_BASINC_N6_NPU → KWS_DEPLOY_N6_NPU (Debug/Release dahil değil, fresh build)
2. Proje adlarını rename: KWS_BASINC → KWS_DEPLOY veya benzer (cproject/project XML'lerde)
3. Generate_out_basinc / generate_ws_basinc klasörlerini sil (yeni generate çıktıları için boş)
4. `.bak.cubemx` yedek alma (önemli değişiklikten önce backup)

### Adım 2 — MPU6050 driver + sensor_coeffs port (~1.5 saat)
1. `KWS_Deploy/Core/Src/main.c`'den MPU6050 fonksiyonlarını ayır:
   - `MPU6050_Init`, `MPU6050_ReadAccel`, `MPU6050_ReadAll`, `MPU6050_TestWhoAmI`
   - Yeni dosyalar: `AppliNonSecure/Core/Src/mpu6050.c` + `AppliNonSecure/Core/Inc/mpu6050.h`
2. STM32H7xx HAL → STM32N6xx HAL adapt (`stm32h7xx_hal.h` → `stm32n6xx_hal.h`)
3. `g_imu_bus` (I2C_HandleTypeDef *) pointer ekle — dual-bus scan'in seçtiği bus
4. MPU6050 init: HAL_Delay(100) after PWR_MGMT_1, WHO_AM_I check, ACCEL_CFG=4g, SMPLRT_DIV=49
5. `sensor_coeffs.h` yaz: NORM_MEAN[3], NORM_STD[3], IN_SCALE, IN_ZERO_POINT, OUT_SCALE, OUT_ZERO_POINT, NUM_CLASSES, WISDM_LABELS[6] (KWS_Deploy main.c DATASET_WISDM bloğundan kopyala)
6. AppliNonSecure main.c'ye `MX_I2C2_Init` zaten mevcut, bırak. `MX_I2C1_Init` da. Dual-bus scan'i 0x68/0x69 için MPU6050 olarak adapte et (hem BME280 hem MPU6050 olabilir mantığı yerine SADECE MPU6050 ara)

### Adım 3 — 2 model generate + entegrasyon (~2 saat)
1. KWS_Deploy/Models/wisdm_cnn1d_int8.tflite + wisdm_mlp_int8.tflite → KWS_DEPLOY_N6_NPU/Projects/X-CUBE-AI/models/ kopyala
2. Her model için stedgeai generate (KWS_BASINC'te kullanılan user_neural_art_*.json ile):
   ```
   stedgeai generate -m <model.tflite> --target stm32n6 --st-neural-art default@<config.json>
   ```
3. Her model için network.c + weight blob C array → X-CUBE-AI/App/
4. **STAI scratch adres çıkar** — her generate sonrası:
   ```
   grep -E "\.(general\.input|general\.output)\.mem\.start_offset" generate_out_*/network.c
   ```
   Yorum'daki "Equivalent hex address = 0xXXXXXXXX" değerlerini `NPU_REAL_IN_ADDR` ve `NPU_REAL_OUT_ADDR` define'larına yaz (model spesifik #if/elif)
5. AppliNonSecure main.c'de #define ACTIVE_MODEL switch (0=wisdm_cnn1d, 1=wisdm_mlp)
6. set_active_model.ps1 script yaz (KWS_BASINC'teki gibi)

### Adım 4 — WISDM preprocessing + sliding window (~1.5 saat)
1. WISDM window: 200 sample × 3 axes (X,Y,Z accel) × 20 Hz → 10 saniye window
2. Sliding window buffer: `int8_t input_window[200*3]` aligned(32)
3. Sample alma (50 ms periyodda):
   - MPU6050_ReadAccel(&ax, &ay, &az) — m/s² (raw_int / sensitivity * G_TO_MS2)
   - StandardScaler: (val - NORM_MEAN[ax]) / NORM_STD[ax]
   - Quant: int8(norm / IN_SCALE + IN_ZERO_POINT), clip [-128, 127]
   - Window'a yaz, en eski sample'ı at (FIFO)
4. Window full olunca run_inference çağır
5. preprocess fonksiyonu cycle ölç (DWT) — H7'de ~0.8 µs, N6'da benzer olmalı

### Adım 5 — Test vectors + accuracy validation (~1 saat)
1. Python TFlite ile her model için 6 test vector üret (KWS_Deploy WISDM_STM32 notebook'undan veya random sentetik):
   - Her vector: 200×3 int8 input
   - Expected: argmax + raw output
2. C header export: `wisdm_test_vectors.h`
3. APP_MODE_TEST: 6 vector × inference, accuracy raporu UART'ta:
   ```
   [TEST] model=X vec=K predicted=Y(label) expected=Z(label) PASS/FAIL
   [TEST-SUMMARY] X/6 PASS (atonn class permutation bug görülürse not düş)
   ```
4. APP_MODE_DEEP_TEST: aynı vector 5 kez tekrar inference (determinizm + cycle std)

### Adım 6 — Harness + benchmark (~1 saat)
1. APP_MODE_BENCHMARK: 20 inference loop, sliding window full + MPU read paralel
2. UART format:
   ```
   [BENCH] model=X n=20 infer_mean_us=A std=B min=C max=D
   [BENCH] preproc_mean_us=E std=F
   [CSV] KWS_Deploy_N6,Hareket/IMU,<model>,WISDM,<arch>,STM32N657X0,20,<lat>,...
   ```
3. APP_MODE_IRL: MPU6050 sürekli okur (50ms periyod, 200-sample sliding window), inference sonucunu UART'ta sınıf etiketi olarak yazar (örn. "Oturma", "Yürüme", "Koşma" — class_labels[NUM_CLASSES])
4. 2 dakika IRL loop (KWS_BASINC ile aynı pattern)

### Adım 7 — Build + CLI flash + UART × 2 model (~1 saat)
1. ACTIVE_MODEL = wisdm_cnn1d için build → flash → UART → CSV satır 1
2. ACTIVE_MODEL = wisdm_mlp için build → flash → UART → CSV satır 2
3. Opsiyonel: ACTIVE_MODEL = wisdm_lstm dene; fail olursa CSV satır 3 = SKIP

### Adım 8 — IOC tara (text-parse ile), pin haritası çıkar, kullanıcıya bildir
**ÖNEMLİ:** Kullanıcı sensörleri **henüz bağlamadı**, CubeMX'e de DOKUNMAYACAK. 2 build + benchmark tamamlandıktan SONRA:

1. `KWS_DEPLOY_N6_NPU/KWS_N6_FINAL.ioc` dosyasını **Read tool ile** aç (plain text)
2. Pin atamalarını grep ile çıkar:
   ```
   grep -E "^P[A-Z][0-9]+\.(Signal|GPIO_Label)=" KWS_N6_FINAL.ioc
   ```
3. Şu sinyalleri öğren:
   - I2C1: PH9 (SCL) + PC1 (SDA), AF4
   - I2C2: PB10 (SCL) + PB11 (SDA), AF4
4. NUCLEO-N657X0-Q user manual (UM3300 veya benzer) **WebFetch ile** dene; bulamazsan kabul:
   - I2C2 (PB10/PB11) → standart Arduino-style header (en yaygın)
   - I2C1 (PH9/PC1) → STM Morpho header
   - 3.3V/GND → NUCLEO standart connector layout (CN8-16 = 3.3V, CN8-7 = GND)
5. Kullanıcıya **TEK SEFER, NET şema** çıkar:
   ```
   [MPU6050 BAĞLANTI ŞEMASI — NUCLEO-N657X0-Q]
   MPU6050 pin → NUCLEO pin (önerilen: I2C2, alternatif I2C1)
   VCC          → 3.3V        (CN8-16)
   GND          → GND         (CN8-7)
   SCL          → PB10        (I2C2_SCL, AF4)  | veya PH9 (I2C1_SCL)
   SDA          → PB11        (I2C2_SDA, AF4)  | veya PC1 (I2C1_SDA)
   AD0          → GND         (I2C adres 0x68; 3.3V yaparsa 0x69)
   INT/XDA/XCL/FSYNC → boş
   ```
   "Dual-bus scan aktif — hangi bus'a bağlarsan otomatik bulur, kod değiştirmen GEREKMEZ. Sadece USB tak-çıkar yeterli."

### Adım 9 — CSV güncelle + rapor
`BenchmarkOzet/benchmark_MASTER.csv`'a 2-3 satır ekle (KWS_Deploy H7 satırları altına). Format MASTER ile birebir. irl_test = "PENDING" (kullanıcı sensörü daha bağlamadı) veya "DONE" (sensör bağlıysa ve veri alındıysa).

Final rapor: `KWS_DEPLOY_N6_NPU_FINAL_RAPOR.md` (N6_EXPERIMENTAL_TEST altında)
- KWS_BASINC_N6_FINAL_RAPOR yapısına benzer
- 2 model NPU sonuçları + H7 CPU karşılaştırma + NPU overhead notu
- ATONN class permutation bug gözlem (var/yok, kaç vector PASS)
- MPU6050 bağlantı şeması (kullanıcıya)
- IRL test PENDING/DONE durumu
- Karşılaşılan bug'lar + uygulanan fix'ler

## SELF-HEALING — Hata aldığında ne yapacaksın

GENEL KURAL: Hata aldığında DURMA. ANALIZ ET → LOG → DÜZELT → DEVAM ET.

### gdbserver / GDB / UART logger hataları
KWS_BASINC'te kanıtlandı, çalışıyor.
1. Process kill: `Get-Process ST-LINK_gdbserver,arm-none-eabi-gdb | Stop-Process -Force`
2. Port reachable mi: `Test-NetConnection localhost 61234` → false ise gdbserver restart
3. COM9 access denied → uart_logger process'ini kill, restart
4. Hala fail → 2 retry sonra "[NOT] CLI pipeline timed out, CSV satırı sentetik notla dolduruldu" yaz, devam et

### Build hataları
1. "ll_aton library mismatch" → Middlewares/ST/AI swap unutuldu (CubeMX Generate Code yapıldıysa)
2. "undefined reference" → .cproject source path eksik veya subdir.mk'de eksik dosya
3. "no member named X" → HAL sürüm uyumsuzluğu, doğru include path
4. "multiple definition HAL_CACHEAXI_MspInit" → duplicate, msp.c'den sil (Middlewares zaten tanımlıyor)
5. subdir.mk pattern rule fail (`stm32n6xx_hal.o` üretilmiyor) → pattern rule `stm32n6xx_%.o: stm32n6xx_%.c` yap
6. Build retry max 3 → fail ise CSV not "build failed: <msg>", devam et

### STEdgeAI generate hatası
1. mpool config dene: `user_neural_art_*.json` (KWS_BASINC'tekiyle aynı başla)
2. Optimization düşür: `--optimization time` veya `--optimization ram`
3. --st-neural-art kaldır (default config)
4. Hala fail → CSV not "STEdgeAI generate failed: <msg>", deployed=NO, devam et

### MPU6050 / I2C bring-up hataları (sensor yokken NORMAL)
1. WHO_AM_I read fail → "No sensor connected" UART'ta, TEST mode'a düş
2. Dual-bus scan total=0 → KWS_BASINC'teki gibi, sentetik vector kullan, IRL=PENDING
3. WHO_AM_I != 0x68 → modül başka (örn. MPU9250 = 0x71), notlara yaz, devam et
4. CSV not "irl_test: PENDING, sensor disconnected during build" veya "irl_test: DONE, MPU6050 detected"

### Python TFlite hataları
1. TF kurulu: `python -c "import tensorflow"` — yoksa pip install
2. CSV/notebook path doğru mu
3. Input shape uyumsuzluğu → np.reshape(1, 200, 3) WISDM için

### NPU runtime hataları (önceki session'larda gözlendi)
1. NPU random sonuç → STAI scratch fix uygulu mu kontrol et (NPU_REAL_IN_ADDR define ve volatile pointer yazımı)
2. ATONN class permutation → Python TFlite ile compare et, mismatch varsa not düş, devam et
3. SUMMARY satırı gelmiyor → 30 sn timeout, UART log dök, devam et
4. NPU 800 MHz hang → IC11 div 3→6 (NPU 400 MHz), modele özel test

### CubeMX kullanma — sıfır IDE etkileşimi
KULLANICI CUBEMX/CUBEIDE'YE DOKUNMAYACAK. Sen de Generate Code ÇAĞIRMA.
.ioc dosyasını sadece Read tool ile text-parse yap (pin haritası için).
Tüm GPIO/peripheral/clock config manuel HAL kodu olarak yaz (KWS_BASINC patterni).

### Genel
- 3 retry üst sınır
- Etkilenmiş model "FAILED" işaretle, sonraki modele geç
- Her iki model fail ederse SON HATAYI dur, kullanıcıya net rapor

## YETKİLER & KURALLAR

1. CLI'da çalışabileceğin: stedgeai, STM32_Programmer_CLI, ST-LINK_gdbserver + arm-none-eabi-gdb, python + tensorflow, PowerShell SerialPort
2. **KWS_Deploy'A DOKUNMA** — sadece source dosyalarını kopyala (referans)
3. **KWS_BASINC_N6_NPU'YA DOKUNMA** — sadece template olarak klonla
4. **KWS_BASINC_N6_NPU.bak.cubemx'E DOKUNMA** — yedek, oku
5. Çalışman: `N6_EXPERIMENTAL_TEST/KWS_DEPLOY_N6_NPU/` altında
6. Üst klasör: sadece `BenchmarkOzet/benchmark_MASTER.csv` için (2-3 satır ekle)
7. Türkçe yanıtla
8. KULLANICIYA SORMA — mantıklı varsayım yap, notlara belirt
9. Hata aldığında self-healing kurallarını uygula
10. NPU latency tiny model için overhead-dominant — bunu CSV'de açıkça not düş
11. **Sensörler henüz bağlanmadı** — IRL=PENDING bırak, IOC pin haritasını ÇIKAR ve kullanıcıya net bildir
12. **CubeMX/CubeIDE'ye HİÇ DOKUNMA** — kullanıcı IDE açmayacak, sen de Generate Code çağırmayacaksın. .ioc dosyasını Read tool ile text-parse et (pin haritası için). Tüm konfig manuel HAL kodu olarak yaz (KWS_BASINC patterni). Eğer pin değiştirmen gerekiyorsa doğrudan koda yaz, .ioc'u TUTARSIZ bırak (önemli değil, gerçek konfig kodda).
13. **Dual-bus I2C scan tut** — hem I2C1 hem I2C2 paralel tara, sensör hangisindeyse otomatik bulsun
14. **STAI scratch fix UYGULA** — her stedgeai generate sonrası NPU_REAL_IN_ADDR çıkar, volatile pointer kullan
15. **ATONN class permutation bug görürsen NOT DÜŞ ve DEVAM ET** — ST tarafı bug, fix edilemez

## TEK PROMPTLA TAMAMLA — DURMA NOKTASI

Sen başlat, ben kullanıcı olarak müdahale etmem. Şu durumlarda DUR:
- 2 build hazır + CSV doldurulmuş + IOC pin haritası çıkarılmış + KWS_DEPLOY_N6_NPU_FINAL_RAPOR.md yazılmış
- VEYA hardware issue (board offline, ST-LINK firmware fail) gibi geri dönüşsüz durum
- VEYA IOC escape hatch tetiklendi (3 retry sonrası manuel HAL çözülemedi) → kullanıcıdan CubeMX Generate Code istedin → kullanıcı yapıp "devam" dedikten sonra yedekleme + temizlik + devam

Onun dışında sürekli devam. **Önemli olan projenin BITMESI** — manuel HAL tercih edilir ama gerçekten tıkanırsan CubeMX'e geçici izin var.

## ZAMAN SINIRI

Gerçekçi 1.5-2 gün. KWS_BASINC'ten daha hızlı çünkü:
- Template tam hazır (sadece BME280 → MPU6050 ve 4 model → 2 model)
- Tüm bug fix'ler (STAI scratch, dual-bus, NS PLL, cache flush) uygulu geliyor
- 2 model build (4 değil)
- Pipeline kanıtlı

Adım 0+1+2 ilk gün, Adım 3-7 ikinci gün, Adım 8-10 ikinci gün sonu.

## BAŞLA

İlk işin: Adım 0 — bağlam okuma. `KWS_Deploy/Core/Src/main.c` ile başla (DATASET_WISDM bloğu, MPU6050 driver), sonra memory dosyaları, sonra `STM32N6_STAI_INPUT_BUFFER_FIX.md` + `STM32N6_ATONN_CLASS_PERMUTATION_BUG.md`, sonra `KWS_BASINC_N6_NPU` yapısı.

Bittiğinde şunu yaz:

```
Okudum, anladım:
- MPU6050 + 2 WISDM model (cnn1d + mlp) STM32N657X0 NPU portu
- Template KWS_BASINC_N6_NPU hazır (TZ + dual-bus I2C + STAI fix + NS PLL fix)
- STAI scratch fix her generate sonrası uygulayacağım (NPU_REAL_IN_ADDR hardcoded)
- ATONN class permutation bug — görürsem not düşeceğim, ST bug fix edilemez
- CubeMX/CubeIDE'ye normalde dokunmayacağım (.ioc'u text-parse edip manuel HAL kodu), ama gerçekten tıkanırsam (3 retry sonrası) kullanıcıdan Generate Code isteyebilirim (escape hatch) — sonrasını yedek+temizlik ile ben halledeceğim
- Dual-bus I2C scan kalacak — sensör hangi bus'a takılırsa otomatik bulsun
- IOC pin haritası 2 build tamamlandıktan sonra çıkarıp kullanıcıya bildirceğim
- NPU latency tiny model için overhead-dominant olabilir, CSV'de açıkça not düşeceğim
- Sensör henüz bağlanmadı, IRL=PENDING bırakacağım, kullanıcı bağladığında USB tak-çıkar yeterli
- 2 model build (wisdm_cnn1d + wisdm_mlp), opsiyonel 3. wisdm_lstm dene, fail olursa SKIP
- ucihar_* atlanır (561 feature MCU'da impractical, H7'de de bilerek atlandı)
- Hata aldığımda self-healing uygulayacağım

Başlıyorum, Adım 1: KWS_BASINC_N6_NPU → KWS_DEPLOY_N6_NPU klon
```

ve duraksamadan devam et.
