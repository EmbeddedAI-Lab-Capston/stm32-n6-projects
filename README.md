# STM32N6 Neural-ART — NPU Hızlandırmalı Kenar Yapay Zekâ

STM32N6 (NUCLEO-N657X0-Q, Cortex-M55 @ 600 MHz + Neural-ART NPU @ 800 MHz)
üzerinde, [STM32H7 baz hat projelerinin](../stm32-h7-ptojects) **NPU portu**.
Üç KWS pipeline'ı (Ses, Basınç, Hareket) TrustZone zorunlu mimaride NPU üzerine
deneysel olarak ayağa kaldırılmış; latency kazanımları ölçülmüş, ST toolchain'inde
tespit edilen derleyici hataları belgelenmiştir.

> **Proje durumu (2026-05-30):** NPU **latency yolu çalışıyor ve deterministik**;
> ancak `atonn v1.1.3-262` derleyicisinde bir **class-permutation bug**'ı nedeniyle
> bazı modellerde doğruluk (accuracy) Python referansıyla uyuşmuyor. Kullanıcı
> tarafında düzeltilemeyeceği için NPU yolu **ST düzeltmesi beklenerek durduruldu**.
> CPU SW (lite-operators) yolu ise bit-bire-bit doğru sonuç veriyor.

---

## İçindekiler

- [Genel Bakış](#genel-bakış)
- [Donanım](#donanım)
- [Toolchain](#toolchain)
- [H7 → N6 Mimari Farkları](#h7--n6-mimari-farkları)
- [Proje Yapısı](#proje-yapısı)
- [Sonuç Matrisi](#sonuç-matrisi)
- [Benchmark — H7 vs N6](#benchmark--h7-vs-n6)
- [Önemli Bulgular ve Tuzaklar](#önemli-bulgular-ve-tuzaklar)
- [Derleme ve Çalıştırma](#derleme-ve-çalıştırma)
- [Raporlar](#raporlar)

---

## Genel Bakış

STM32N6, ST'nin entegre **Neural-ART NPU** (integer-only, ~1 GOPS) içeren ilk
mikrodenetleyicisidir. Bu çalışmada H7'de CPU üzerinde koşan üç TinyML
pipeline'ı, NPU'ya taşınarak hızlandırma potansiyeli incelenmiştir:

| Proje | Sensör | Modeller | NPU | CPU SW |
|---|---|---|---|---|
| **KWS_Ses_N6** | INMP441 mikrofon | DNN, TC-ResNet, DS-CNN | Var | TC-ResNet 6/6 PASS |
| **KWS_Basinc_N6** | BME280 | anomaly MLP/CNN, weather MLP/CNN | Var | — |
| **KWS_Deploy_N6** | MPU6050 | WISDM CNN1D, MLP | Var | 6/6 PASS |

---

## Donanım

| Bileşen | Değer |
|---|---|
| **Kart** | NUCLEO-N657X0-Q (MB1940) |
| **MCU** | STM32N657X0HXQ — Cortex-M55 @ 600 MHz + Helium SIMD |
| **NPU** | Neural-ART, ~1 GOPS, 8-kanal vektörizasyon, integer-only |
| **NPU saati** | 800 MHz (DS-CNN'de 400 MHz'e düşürüldü — hang fix) |
| **SRAM** | 4.2 MB AXISRAM (AXISRAM1-6) + 256 KB DTCM |
| **İç Flash** | **Yok** — harici xSPI2 NOR (0x70000000 XIP) |
| **Güvenlik** | **TrustZone zorunlu** — FSBL + AppliSecure + AppliNonSecure zinciri |
| **UART** | LPUART1 (PE5/PE6), **209700 baud** (dikkat: 115200 değil) |

---

## Toolchain

| Bileşen | Sürüm |
|---|---|
| STM32CubeIDE | 2.1.1 (GCC ARM 14.3) |
| STEdgeAI Core | **4.0.0**-20500 |
| atonn compiler | **v1.1.3-262** |
| STM32CubeAI | 12.0.0-RC4 |
| Eski stack (KWS_N6_FINAL) | X-CUBE-AI 10.2.0 + atonn v1.1.1 |

İki dağıtım yolu:
- **NPU yolu:** `stedgeai generate --st-neural-art …` → Neural-ART donanımı, düşük latency.
- **CPU SW yolu:** `--st-neural-art` bayrağı **olmadan** → lite-operators runtime,
  M55 üzerinde çalışır, atonn bug'ını bypass eder, doğruluk Python ile birebir.

---

## H7 → N6 Mimari Farkları

| Özellik | STM32H723ZG | STM32N657X0HXQ |
|---|---|---|
| CPU | Cortex-M7 @ 550 MHz | Cortex-M55 @ 600 MHz + Helium |
| NPU | Yok | Neural-ART (integer-only) |
| İç Flash | 1 MB | **Yok** (harici xSPI) |
| SRAM | ~1 MB | **4.2 MB** |
| Güvenlik | TrustZone opsiyonel | **TrustZone zorunlu** (3-binary chain) |
| Boot | İç flash XIP | Dev Boot (RAM yükleme) / xSPI XIP |

---

## Proje Yapısı

```
stm32-n6-projects/
├── N6_EXPERIMENTAL_TEST/        # Ana deneysel workspace
│   ├── FSBL/                    # First-Stage Boot Loader (secure)
│   ├── Drivers/  Middlewares/   # HAL, BSP, AI runtime (NetworkRuntime CM55)
│   ├── KWS_N6_SES_*/            # DNN / TC-ResNet / DS-CNN ses build'leri
│   ├── KWS_BASINC_N6_NPU/       # BME280 anomali + hava (NPU)
│   ├── KWS_DEPLOY_N6_NPU/       # WISDM IMU (NPU)
│   ├── KWS_DEPLOY_N6_CPU/       # WISDM IMU (CPU SW — doğrulama)
│   ├── KWS_N6_TZ_TEST/          # TrustZone bring-up testleri
│   ├── *_FINAL_RAPOR.md         # Proje bazlı nihai raporlar
│   └── *.py / *.ps1             # doğrulama vektörü + UART logger araçları
├── BenchmarkOzet/              # H7+N6 normalize benchmark özeti
├── N6_BITIRME_RAPORU_HAM.md    # Tüm bring-up'ın ham detay raporu
├── STM32N6_NS_TUZAKLAR.md      # 16 mimari tuzak + çözümleri
├── STM32N6_DMA_DIAGNOSE_REPORT.md
├── STM32N6_STAI_INPUT_BUFFER_FIX.md
├── ST_BUG_REPORT_TCRESNET_NPU_PERMUTATION.md   (N6_EXPERIMENTAL_TEST içinde)
└── N6_PROJECT_STOP.md          # Durdurma kararı gerekçesi
```

---

## Sonuç Matrisi

| Proje | Model | NPU Latency | NPU Accuracy | Not |
|---|---|---|---|---|
| Ses | DNN | 733 µs | N/A | NPU çalışıyor |
| Ses | TC-ResNet | 1.43 ms | 1/6 (NPU) · **6/6 (CPU SW)** | atonn permute bug |
| Ses | DS-CNN | 3.08 ms | N/A | NPU 400 MHz |
| Basınç | anomaly_cnn | 712 µs | 13/20 (STAI fix sonrası) | kalan 7 permute bug |
| Basınç | anomaly_mlp | 376 µs | — | |
| Basınç | weather_cnn | 1.86 ms | — | |
| Hareket | wisdm_cnn1d | 2.31 ms | 0/6 (NPU) · **6/6 (CPU SW)** | permute bug |
| Hareket | wisdm_mlp | 1.31 ms | 0/6 (NPU) · **6/6 (CPU SW)** | tiny model, NPU avantajsız |

---

## Benchmark — H7 vs N6

> NPU'nun asıl kazancı **büyük modellerde** ortaya çıkar; küçük modellerde NPU
> başlatma + cache flush yükü inference süresini gölgeler.

| Model | H7 (CPU) | N6 (NPU) | Hızlanma |
|---|---|---|---|
| **DS-CNN (ses)** | 61.193 µs | 3.078 µs | **19.9× hızlı** |
| CNN1D (IMU) | 15.874 µs | 2.308 µs | 6.88× hızlı |
| TC-ResNet (ses) | 2.730 µs | 1.426 µs | 1.91× hızlı |
| DNN (ses) | 885 µs | 733 µs | 1.21× hızlı |
| **MLP (IMU)** | 693 µs | 1.305 µs | **1.88× yavaş** |

**Çıkarım:** NPU, hesaplama-yoğun büyük modellerde dramatik kazanç sağlar
(DS-CNN 20×); ancak küçük MLP'lerde sabit NPU init + cache koherens maliyeti
inference süresini aşar ve NPU dezavantajlı hale gelir.

---

## Önemli Bulgular ve Tuzaklar

N6 bring-up sırasında belgelenen başlıca mimari engeller
(detaylar: [STM32N6_NS_TUZAKLAR.md](STM32N6_NS_TUZAKLAR.md)):

1. **TrustZone kapatılamaz** — reset sonrası bootrom her zaman secure başlar;
   FSBL + S + NS zinciri mimari zorunluluktur.
2. **HPDMA/GPDMA NS context'te AXISRAM'e sessizce 0 yazar** — kanalların
   SEC/PRIV attribute'ları `HAL_DMA_ConfigChannelAttributes` ile NSEC yapılmalı.
3. **CPU D-cache + NPU CACHEAXI çift flush gerekir** — yalnızca `npu_cache_*`
   yetmez; memcpy sonrası `mcu_cache_clean_range` zorunlu ("hex dump doğru, NPU
   yanlış" paradoksu).
4. **STAI `get_inputs()` scratch adresi döndürür** — gerçek NPU input buffer'ı
   network.c'deki hardcoded offset'te; workaround uygulandı
   ([STM32N6_STAI_INPUT_BUFFER_FIX.md](STM32N6_STAI_INPUT_BUFFER_FIX.md)).
5. **atonn v1.1.3-262 class-permutation bug** — derleme aşamasında output
   kanallarını karıştırıyor; magnitüd doğru ama argmax slot'u yanlış. ST'ye
   bug raporu hazırlandı.
6. **NS-side PLL aktivasyonu** — CPU 600 / NPU 800 MHz, NS tarafından açılmalı.
7. **SAI inference'ı:** linked-list yerine plain DMA + ping-pong, `__WFE` yerine
   aktif polling (aksi halde sonsuz uyku).

---

## Derleme ve Çalıştırma

1. **STM32CubeIDE 2.1.1** + **STEdgeAI 4.0.0** kurulu olmalı.
2. İlgili alt projeyi (`N6_EXPERIMENTAL_TEST/KWS_*`) içe aktarın.
3. Run/Debug Configuration'a **FSBL + AppliSecure + AppliNonSecure** üçünü de
   multi-binary sırasına ekleyin (yalnızca NS flash'lanırsa kart başlamaz).
4. Dev Boot modunda (BOOT0=0, BOOT1=1) ELF'ler STLINK ile RAM'e yüklenir.
5. UART terminalini **209700 baud** ile açın (115200 değil).
6. NPU doğruluk şüphesinde CPU SW build'iyle (`KWS_*_CPU`) çapraz doğrulayın.

---

## Raporlar

| Dosya | İçerik |
|---|---|
| [N6_BITIRME_RAPORU_HAM.md](N6_BITIRME_RAPORU_HAM.md) | Tüm bring-up'ın detaylı ham raporu (kaynak bağlı) |
| [STM32N6_NS_TUZAKLAR.md](STM32N6_NS_TUZAKLAR.md) | 16 mimari tuzak + çözümleri |
| [STM32N6_DMA_DIAGNOSE_REPORT.md](STM32N6_DMA_DIAGNOSE_REPORT.md) | HPDMA/GPDMA silent-drop teşhisi |
| [STM32N6_STAI_INPUT_BUFFER_FIX.md](STM32N6_STAI_INPUT_BUFFER_FIX.md) | STAI scratch-adres düzeltmesi |
| [N6_PROJECT_STOP.md](N6_PROJECT_STOP.md) | NPU yolunun durdurulma gerekçesi |

---

*Bitirme Projesi — Gömülü Sistemlerde TinyML | STM32N6 NPU port çalışması*
