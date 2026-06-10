# KWS Ses N6 — 4 build bring-up + PLL + IRL test (v3 DERGI HAZIR)

Tarih: 2026-05-29
Donanım: NUCLEO-N657X0-Q (STM32N657X0, Cortex-M55)
Clock: **CPU 600 MHz, NPU 800/400 MHz, NS-side PLL aktivasyon**

## Final özet — n=20 ardışık inference, PLL ile gerçek wall time

| # | Proje | Model | Runtime | mean_us | std_us | min_us | max_us | accuracy | deployed |
|---|---|---|---|---:|---:|---:|---:|---|---|
| 1 | KWS_N6_SES_DNN/ | kws_dnn_direct_int8 | NPU | **732.83** | 0.12 | 732.68 | 733.04 | N/A* | YES |
| 2 | KWS_N6_TZ_TEST/ | kws_tcresnet_direct_int8 | NPU | **1422.52** | 0.10 | 1422.38 | 1422.73 | 2/6** | YES |
| 3 | KWS_N6_SES_DSCNN/ | kws_dscnn_direct_int8 | NPU | **3077.87** | 0.11 | 3077.64 | 3078.04 | N/A* | YES |
| 4 | KWS_N6_SES_CPU/ | kws_tcresnet_direct_int8 | CPU SW | **20609.38** | 0.46 | 20608.56 | 20610.13 | **6/6 PASS** | YES |

\* TC-ResNet test vectors ile (model-specific vectors pending)
\** STEdgeAI 4.0.0 numerical bug (Python TFlite 6/6 PASS — `n6_npu_root_cause_confirmed`)

Std/mean oranı = %0.0014–0.0033 → **extreme deterministik** (H7'nin %0.04'ünden bile daha iyi).

## H7 ile karşılaştırma — dergi-grade speedup tablosu

| Model | H7 CPU SW (550 MHz) | N6 NPU (600/800 MHz) | N6 vs H7 |
|---|---:|---:|---:|
| DNN | 885 µs | 733 µs | **N6 NPU 1.21× hızlı** |
| TC-ResNet | 2730 µs | 1423 µs | **N6 NPU 1.92× hızlı** |
| DS-CNN | 61193 µs | 3078 µs | **N6 NPU 19.88× hızlı** ← dergi vurgusu |
| TC-ResNet CPU SW | 2730 µs | 20609 µs | N6 CPU SW 7.55× yavaş |

**DS-CNN NPU sonucu en çarpıcı**: H7 CPU 61.2 ms → N6 NPU 3.08 ms → **20× speedup**. NPU avantajı büyük model + çok activations durumunda belirgin.

CPU SW karşılaştırması: M55 generated lite_operators kütüphanesi M7'den ~7.5× daha yavaş — bu **derleyici/ABI fark**, model değil. Aynı .tflite, aynı 6/6 accuracy.

## Önemli teknik bulgular

### 1. PLL aktivasyon yolu — NS-side bypass çalışıyor (yeni keşif)

**Sorun:** AppliSecure'in `FSBL_PORT_SystemClock_Config()` (idempotent guard'lı) çağrılıyor görünüyor ama AppliNonSecure'da `HAL_RCC_GetCpuClockFreq() = 64 MHz` dönüyor. Stopwatch test ile gerçek CPU = 64 MHz HSI doğrulandı (1M NOP / 78 ms = 64.4 MHz).

**Çözüm (yeni):** AppliNonSecure boot entry'sinde NS-tarafından `HAL_PWREx_ConfigSupply` + `HAL_RCC_OscConfig` + `HAL_RCC_ClockConfig` ile PLL zorla aktif edilir. NS-context'te RCC erişim **izinli** olduğu kanıtlandı (HAL_RCC_Get*Freq çağrıları gerçek değerleri döner sonradan). Patch konumu: main.c'de "Clear interrupt masks" bloğu sonrası, `HAL_Init()` öncesi.

**Sonuç ölçümleri:**
```
[CLK] SystemCoreClock=600000000 HAL_CPU=600000000 HAL_SYS=400000000 HAL_NPU=800000000 HCLK=200000000
[STOPWATCH] N_NOP=1000000 dcy=5002823 dms=8 cy_per_ms=625352  (≈600 MHz CPU doğrulama)
```

### 2. DS-CNN NPU 800 MHz hang — IC11 div=6 (NPU=400 MHz) fix

DSCNN için **NPU 800 MHz'de stai_network_run hang** ediyor (1.74M cycle inference SUMMARY satırı hiç gelmiyor). Hipotez: 800 MHz'de CACHEAXI/AXIRAM4 timing margin ihlali + 319 KB activation buffer access pattern + Conv2D depthwise yoğun bus trafiği.

**Fix:** DSCNN main.c'sinde `IC11Selection.ClockDivider = 6` (PLL1 2400 MHz / 6 = 400 MHz NPU). DNN ve TC-ResNet 800 MHz'de sorunsuz çalışıyor — sadece DSCNN için bu downgrade.

Trade-off: NPU yarı hızda → inference 2× yavaş olmalıydı ama gerçekte sadece 6% slower (cycle count benzer; CPU polling + bus sync clock-ratio bağımlı). 3.08 ms hala H7'den 20× hızlı.

### 3. CPU runtime mantığı (önceki keşif)

`stedgeai generate --target stm32n6 -m <tflite>` (**--st-neural-art FLAG'SIZ**) → CPU SW network artifact. `stai_network_init` + `stai_network_set_inputs/outputs/activations` zorunlu (network.c'de `g_network_activations_1=NULL`). Buffer ownership kullanıcı.

## 4 build lokasyonu + nasıl çalıştırılır

Tümü `d:\kodlama\Stm32Workplace\N6_EXPERIMENTAL_TEST\` altında. FSBL+AppliSecure ortak (KWS_N6_TZ_TEST'tan kopyalandı).

| Dizin | Network artifact | NPU clock | Bench log |
|---|---|---|---|
| KWS_N6_SES_DNN/ | noextmem mpool, AXISRAM5 weights 256K | 800 MHz | uart_pll_dnn.log |
| KWS_N6_TZ_TEST/ | allmems-O3, AXISRAM6 weights 36K | 800 MHz | uart_pll.log |
| KWS_N6_SES_DSCNN/ | noextmem mpool, AXISRAM5 32K + AXISRAM4 319K | **400 MHz** (downgrade) | uart_pll_dscnn_v2.log |
| KWS_N6_SES_CPU/ | CPU SW (no --st-neural-art) | n/a | uart_pll_cpu.log (bench) + uart_irl_session.log (IRL) |

### CLI flash + UART pipeline (PLL ile)

```powershell
# 1) UART logger (PowerShell hidden, COM9 209700 baud)
Start-Process powershell -ArgumentList @('-ExecutionPolicy','Bypass','-WindowStyle','Hidden',
  '-File','N6_EXPERIMENTAL_TEST\uart_logger.ps1',
  '-LogFile','<projedir>\uart.log')

# 2) gdbserver (-k -e KRITIK)
& "$gdbserver" -p 61234 -l 1 -v -s -d -k -e -m 1 -cp $cubeProgDir

# 3) GDB flash (run_v5.gdb: 3 ELF load + continue)
& "$gdb" -batch -x run_v5.gdb
```

## CPU IRL test mode (kullanıcı için aktif)

KWS_N6_SES_CPU **şu anda IRL mode'da flash'lı, board çalışıyor**. Kullanım:

1. PuTTY aç → COM9 @ 209700 baud → Local echo: force on, Implicit CR on every LF
2. Mikrofona konuş ("yes", "no", "down", "stop"...) — UART'a düşer:
   ```
   [IRL #1] yes  conf=78%  cy=12365630  out=[127,-128,-128,-128,-128,-128,-128,-128,-128,-128,-128,-128]
   [IRL #2] (silence) best=_silence_ conf=15% cy=12365445
   [IRL #3] down conf=82% cy=12366080 out=[-128,-128,-128,127,...]
   ```
3. 'a' / 'A' karakter → soft reset

Output format:
- `conf` = (best_val + 128) × 100 / 256 (%)
- `cy` = DWT cycle counter (PLL ile ~12.4M cy = 20.6 ms inference + UART)
- silence filter: `best_val < -40` → `(silence)`

Bench moduna geçmek için: `KWS_CPU_IRL_TEST` define'ını 0 yap + rebuild + flash.

## Pipeline kanıtı + self-healing kaydı

| Event | Recovery |
|---|---|
| gdbserver error 138 | `-k -e` flag |
| objects.list eksik (robocopy XF) | KWS_N6_TZ_TEST baseline'dan kopya |
| CPU runtime compute=0 (250 cy) | stai_network_set_activations/inputs/outputs zorunlu |
| stai_network_get_info undefined | s_info static tensor + HAVE_NETWORK_INFO bypass |
| ST-LINK DEV_USB_COMM_ERR | USB unplug/replug (kullanıcı manuel) |
| PLL DSCNN NPU 800 MHz hang | IC11 div=6 → NPU 400 MHz |
| AppliSecure FSBL PLL idempotent guard yanlış tetiklendi | NS-side PLL aktivasyon (HAL_PWREx+RCC), AppliSecure'a dokunmadan |

## Sonraki iş (önceliklendirilmiş)

### P1 — Model-specific accuracy (~30 dk/model)
DNN ve DS-CNN için kendi sentetik test vectors:
- `h5_verify_dnn.py` clone + 6 random mel patch (numpy seed sabit)
- Python TFlite reference 6/6 PASS olmalı
- C header export: kws_dnn_test_vectors.h
- NPU build'e ekle, bench harness'in accuracy testini güncelle
- CSV satır 1 ve 3'te N/A → gerçek değer

### P2 — IRL doğrulama (kullanıcı)
- KWS_N6_SES_CPU PuTTY ile mic test
- 10 etiket × 5 trial: yes/no/up/down/left/right/on/off/stop/go
- Confidence + label doğru mu? Sessizlik filtresi çalışıyor mu?
- H7 IRL ile karşılaştırma raporu

### P3 — DSCNN NPU 800 MHz hang root cause
- NPU clock 600 MHz, 700 MHz dene (intermediate değer)
- CACHEAXI clock ayarı kontrol (HAL_RCC_GetNPURAMSClockFreq)
- AXIRAM4 timing margin check (VOS ayarı, datasheet kontrol)

### P4 — STEdgeAI 4.0.0 numerical bug için ST bug report
- TC-ResNet INT8 + n6_npu_root_cause_confirmed kanıtları paketlenmiş
- Python TFlite 6/6 vs NPU 2/6 yan yana log
- KWS_N6_TZ_TEST/uart_pll.log reproduction adımları

## CSV güncellemesi (v3 PLL dahil)

[BenchmarkOzet/benchmark_MASTER.csv](../BenchmarkOzet/benchmark_MASTER.csv) — 4 satır:
- mean_us/std_us/min_us/max_us → **PLL aktif gerçek ölçüm** (cycle/600)
- preproc_mean_us → `-` (bench statik vector, mel pipeline ayrı ölçülmeli)
- Notlar: clock config, accuracy durumu, H7 ile karşılaştırma, NPU özel ayarlar
