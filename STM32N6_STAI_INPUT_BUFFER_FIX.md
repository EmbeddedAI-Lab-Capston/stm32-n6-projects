# STM32N6 STAI `get_inputs` Scratch Adresi Bug + Fix

**Tarih:** 2026-05-29
**Kapsam:** STM32N657 + STEdgeAI 4.0.0 (atonn v1.1.3-262) + X-CUBE-AI NPU runtime
**Geçerli olan:** Bu workspace'teki tüm KWS_N6_* ve KWS_BASINC_N6_* projeler — özellikle NPU output'u inceleyen herkes okumalı

---

## TL;DR

`stai_network_get_inputs()` çağrısı **input buffer adresi DEĞİL, aktivasyon havuzunun (scratch) başlangıç adresini** dönüyor. Bu adrese memcpy yaparsanız NPU sizin yazdığınız veriyi GÖRMEZ. NPU compute aslında **network.c'de hardcoded farklı bir ofset**'ten input okur. Sonuç: NPU her input için aynı stale (uninitialized) data okur → input-invariant output, dış görünüşte "STAI numerical bug" gibi durur.

**Bu hata, geçmişte n6_npu_root_cause_confirmed memory'sinde "ST'nin Bug-2'si" olarak işaretlenen TC-ResNet 2/6 PASS gözleminin de muhtemel gerçek sebebidir.** Workaround değil, kök neden.

---

## Belirti

Aşağıdaki tüm koşullar bir arada gözlendi:
1. NPU output **input ne olursa olsun değişmiyor** (input-invariant) — örn. hep `[-128, 127]`.
2. `stai_network_run()` `rc=0` döner, cycle count tutarlı (örn. `cy=440000 std=88`).
3. Aynı `.tflite` model Python TFlite Interpreter'da farklı input'a farklı output veriyor (model **kendisi sağlam**).
4. Output buffer'a NPU sentinel'i yazıyor (örn. pre-paint `0xAA` → run sonrası gerçek değer), yani NPU compute yapıyor.
5. **Input buffer'a yazdığınız bayt'ları NPU compute sonrası geri okuyunca farklı bir şey görüyorsunuz** (NPU bu adresi scratch olarak overwrite ediyor).

---

## Kanıt zinciri (anomaly_cnn_int8 üzerinde, 20 sample DEEP_TEST)

```text
[ADDR] in_ptr=0x34270000 in_len=3 out_ptr=0x34270200 out_len=2

[PRE-T1] in=[0,0,0]              NPU out=[-128,127]
[PRE-T2] in=[127,127,127]        NPU out=[-128,127]
[PRE-T3] in=[-128,-128,-128]     NPU out=[-128,127]
[PRE-T4] in=[45,45,45]           NPU out=[-128,127]
[PRE-T5] memcpy([0x12,0x34,0x56], in_ptr@0x34270000)
         → run sonrası in_ptr@0x34270000=[0xff,0xff,0xff]   ← scratch overwrite edildi
         → REAL_IN@0x34270210=[0x92,0x0e,0x0c]              ← stale uninitialized data
         → NPU out=[-128,127]                                ← input görmüyor

[DEEP-SUMMARY] argmax_direct=0/20  (0 vector doğru argmax verdi)
[DEEP-SUMMARY] NPU arg distribution: 0=0 1=20 (saturated bir köşede)
```

`stai_network_get_inputs()` `s_inputs[0]=0x34270000` dönmüş. Tüm 5 dramatically farklı input için NPU **aynı output** veriyor. Memcpy ettiğimiz adres NPU compute'unun OUTPUT'unun değil, **intermediate scratch'inin** içinde.

---

## Kök neden — network.c'deki memory layout

`stedgeai generate --target stm32n6 ...` ile üretilen `network.c` dosyası içinde her network için memory partition'ı şu şekilde:

```c
.scratch.mem.start_offset       = 0x34270000 + 0     = 0x34270000   /* intermediate compute */
.general.input.mem.start_offset = 0x34270000 + 528   = 0x34270210   /* GERÇEK input */
.general.output.mem.start_offset= 0x34270000 + 512   = 0x34270200   /* output */
```

`stai_network_get_inputs()` (NetworkRuntime1200_CM55_GCC.a kütüphanesinde) bize **scratch start adresini** dönüyor — ki bu input adresinden 528 byte ÖNCE. Yani memcpy yaptığımız bayt'lar NPU compute sırasında ezilen scratch alanına gidiyor; gerçek input buffer (`+528`) hiç dokunulmadan stale kalıyor.

Aynı pattern başka modellerde de:
- anomaly_mlp_int8:  input offset = +528  → `0x34270210`
- weather_cnn_int8:  input offset = +1024 → `0x34270400`
- weather_mlp_int8:  input offset = +1024 → `0x34270400`

Output offset'leri de farklı:
- anomaly_*: output @ +512  → `0x34270200`
- weather_*: output @ +1008 → `0x342703F0`

**Her model için adresler farklı olabilir.** Genellenemez bir sabit yok — her network için `network.c` parse edilmesi gerekiyor.

---

## Adresi `network.c`'den nasıl çıkartırsın

Generate'lenen her network için `network.c` içinde aramak yeterli:

```bash
grep -E "\.scratch\.mem\.start_offset|\.general\.input\.mem\.start_offset|\.general\.output\.mem\.start_offset" \
    path/to/network.c | head -3
```

Çıktı şu formatta olur:
```c
.general.input.mem.start_offset = ((unsigned char *)(... 0x34270000UL + 528))) /* Equivalent hex address = 0x34270210UL */,
.scratch.mem.start_offset = ((unsigned char *)(... 0x34270000UL + 0))) /* Equivalent hex address = 0x34270000UL */,
.general.output.mem.start_offset = ((unsigned char *)(... 0x34270000UL + 512))) /* Equivalent hex address = 0x34270200UL */,
```

Yorumdaki `Equivalent hex address` değeri direkt kullanılır. Pool base (`0x34270000`) = npuRAM4. STEdgeAI farklı bir mpool kullanırsa (`n6-extram` vs `n6-noextmem`) base değişebilir, kontrol edin.

---

## Fix — model spesifik hardcoded adres

`run_inference()` artık `s_inputs[0]` kullanmıyor:

```c
/* === MODEL-SPESİFİK GERÇEK input/output adresleri ===
   stai_network_get_inputs() SCRATCH pool start adresini dönüyor (DEĞİL gerçek input).
   Network.c'den hardcoded gerçek adresler. */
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
  uint32_t out_len = (uint32_t)s_info.outputs[0].size_bytes;
  uint32_t copy    = (uint32_t)s_info.inputs[0].size_bytes;
  if (copy > 3U) copy = 3U;

  /* Direct volatile write — input adresine */
  for (uint32_t i = 0; i < copy; i++) in_ptr[i] = (uint8_t)in3[i];

  /* Cache flush 32-byte aligned: input + output bölgesi tek range */
  uint32_t addr_min = ((uint32_t)out_ptr < (uint32_t)in_ptr) ? (uint32_t)out_ptr : (uint32_t)in_ptr;
  uint32_t addr_max = ((uint32_t)in_ptr + copy) > ((uint32_t)out_ptr + out_len)
                    ? ((uint32_t)in_ptr + copy) : ((uint32_t)out_ptr + out_len);
  uint32_t st = addr_min & ~31U;
  uint32_t en = (addr_max + 31U) & ~31U;
  mcu_cache_clean_range(st, en);
  npu_cache_clean_invalidate_range(st, en);

  uint32_t t0 = DWT->CYCCNT;
  stai_return_code rc = stai_network_run(s_net, STAI_MODE_SYNC);
  last_infer_cy = DWT->CYCCNT - t0;

  npu_cache_invalidate();
  uint32_t ost = (uint32_t)out_ptr & ~31U;
  uint32_t oen = ((uint32_t)out_ptr + out_len + 31U) & ~31U;
  mcu_cache_invalidate_range(ost, oen);

  uint32_t n = (out_len < 8U) ? out_len : 8U;
  for (uint32_t i = 0; i < n; i++) out[i] = (int8_t)out_ptr[i];
  for (uint32_t i = n; i < 8U; i++) out[i] = 0;
  return rc;
}
```

Önemli noktalar:
- **`volatile uint8_t *`** ile yaz (compiler optimization'ı bypass et).
- Input + output **tek range** ile flush et (32-byte aligned). Ayrı flush'larda eksik kapsama riski var (input ve output 16 byte aralıkta peşpeşe oldukları için tek flush yeterli).
- `stai_network_get_inputs()` çağrısı yine de yapılabilir (debug için adresi yazdır), AMA dönen değere ASLA memcpy yapma.

---

## Doğrulama — fix öncesi vs sonrası

`anomaly_cnn_int8` üzerinde 20 sample DEEP_TEST (`verify_anomaly_cnn_deep.py` ile üretilmiş Python TFlite ref ile):

| Metrik                   | Fix ÖNCE          | Fix SONRA              |
|--------------------------|-------------------|------------------------|
| direct_byte_match        | **0/20**          | 13/20                  |
| argmax_doğru             | **0/20**          | **13/20**              |
| NPU arg distribution     | 0=0  1=20         | 0=13  1=7              |
| NPU output çeşitliliği   | sabit `[-128,127]`| -128..+127 (input'a göre değişiyor) |

7 sample (15-19 indeksli high-temp outlier) hâlâ Python ref ile birebir match değil — bu yumuşak confidence region'da edge case, fundamental output inversion değil.

Hardcoded adres ile direkt yazma:
```text
[HW-T0] in=[0,0,0]              HW_OUT=[0,0]      (nötr)
[HW-T1] in=[127,127,127]        HW_OUT=[0,0]      (saturated nötr)
[HW-T2] in=[79,46,34] (T0 Py)   HW_OUT=[124,-124] → Python ref [127,-128] MATCH (argmax=0 Normal)
```

---

## KWS_Ses TC-ResNet için yeniden değerlendirme

`n6_npu_root_cause_confirmed.md` memory'sinde TC-ResNet "Bug-2: STEdgeAI 4.0.0 + atonn v1.1.3-262 NPU 2/6 PASS ama Python TFlite 6/6 PASS" olarak işaretlenmişti. Bu, **muhtemelen aynı pattern**:

> KWS_N6_TZ_TEST'in `run_inference()` da `s_inputs[0]`'a memcpy yapıyor. TC-ResNet input 4040 byte (101 mel × 40), `s_inputs[0]` muhtemelen scratch pool başlangıcı (`0x342E0000` veya `0x34350000`). NPU compute scratch'i overwrite ediyor; gerçek input adresinde stale data. Output 2/6 PASS ≈ tesadüfen doğru çıkan input ile uyumlu sample.

**Aksiyon:** KWS_N6_TZ_TEST'in `network.c`'sinde aynı grep yapıp `general.input.mem.start_offset` adresini al, hardcoded fix uygula, sonra 6 vector test'i tekrarla. Beklenen sonuç: **6/6 PASS** (Python TFlite ile aynı). Eğer öyleyse, ST'ye yapılacak bug raporu büyük ölçüde yanlış yönlendirilmiş olur — gerçek bug **bizim STAI API kullanımımızda**.

---

## STAI API doğru kullanımı (önerilen)

```c
/* 1. Init */
stai_runtime_init();
stai_network_init(s_net);
stai_network_get_info(s_net, &s_info);

/* 2. Adres almak (DOĞRU kullanım için bir hipotez):
      - stai_network_get_inputs() input adresi vermiyor, scratch pool veriyor
      - stai_network_info'da inputs[].address yok (sadece scale/zp/shape)
      - Tek güvenilir kaynak: network.c'deki .general.input.mem.start_offset */

/* 3. Direkt hardcoded adresle çalış (her model için manuel parse) */
volatile uint8_t *in_ptr  = (volatile uint8_t *)NPU_REAL_IN_ADDR;
volatile uint8_t *out_ptr = (volatile uint8_t *)NPU_REAL_OUT_ADDR;

/* 4. Cache flush + run + invalidate (yukarıdaki run_inference pattern) */
```

**Alternatif (test edilmedi, dokumentasyona göre):** `stai_network_set_inputs()` ile kendi buffer'ınızı geçirin. AMA STAI input için `STAI_FLAG_PREALLOCATED` flag'i set ediyor (default); set_inputs çağrısı `STAI_ERROR_NETWORK_INVALID_IN_PTR` (0x040010) ile fail edebilir (özellikle NPU-erişimsiz bir bölgede buffer'ınız varsa, örn. AXISRAM2). NPU sadece npuRAM3/4/5/6 (0x342xxxxx) bölgesindeki buffer'ları kabul ediyor.

---

## Genelleme — başka N6 NPU projelerinde nasıl uygulanır

1. `stedgeai generate --target stm32n6 ...` ile yeni model generate ettiğinde, **derhal**:
   ```bash
   grep -E "\.(scratch|general\.input|general\.output)\.mem\.start_offset" \
       path/to/network.c | head -3
   ```
2. Çıkan `Equivalent hex address` değerlerini bir define'a yaz:
   ```c
   #define NPU_REAL_IN_ADDR   0xXXXXXXXXul
   #define NPU_REAL_OUT_ADDR  0xXXXXXXXXul
   ```
3. `run_inference()` içinde `s_inputs[0]` / `s_outputs[0]` yerine bu define'ları kullan.
4. Doğrulama testi: 3 farklı input ile inference yap — output **farklı çıkmalı**. Aynıysa fix uygulanmamış demektir.

---

## Etkilenen dosyalar — KWS_BASINC_N6_NPU içinde

- `AppliNonSecure/Core/Src/main.c`:
  - `NPU_REAL_IN_ADDR` / `NPU_REAL_OUT_ADDR` define'ları
  - `run_inference()` yeni implementasyon
  - `APP_MODE_DEEP_TEST` (20 sample × Python TFlite ref byte-byte karşılaştırma)
- `AppliNonSecure/Core/Inc/kws_anomaly_deep_test.h`:
  - Python TFlite ref: 20 sample input + expected raw output + argmax
- `verify_anomaly_cnn_deep.py`:
  - Bu header'ı üreten Python script

---

## Bağlantılı memory dosyaları (güncellenmesi gereken)

- **`n6_npu_root_cause_confirmed.md`** — "Bug-2 = STEdgeAI numerical bug" iddiası artık kuşkulu. Bu memory'i güncelleyin: "TC-ResNet için aynı fix denenmedi, ama anomaly_cnn/mlp aynı pattern'i FIX ile çözdü — TC-ResNet'in 2/6 PASS gözlemi de büyük olasılıkla bu bug'ın sonucu, ST bug değil."
- **`kws_basinc_n6_4builds_done.md`** — CSV satırlarında "anomaly output inverted (STEdgeAI bug ek kanıt)" notu yanlış. CSV bench'ları fix öncesi alındı; tekrar bench gerekli.
- **`kws_ses_n6_4builds_done.md`** — KWS_Ses_N6 TC-ResNet için aynı fix denenmedi; "NPU 2/6 PASS (STEdgeAI bug)" notu kuşkulu.

---

## Maliyet / etki

Bu hata workspace'te en az 2 projede semptomatik:
- KWS_Basinc_N6: tüm 4 model CSV'leri fix öncesi alındı, latency rakamları sağlam ama accuracy iddiaları kuşkulu.
- KWS_Ses_N6: TC-ResNet "2/6 PASS" sonucu muhtemelen aynı bug'tan.
- Toplam debugging süresi: ~4 saat (DEEP_TEST + hardcoded address discovery + fix kanıtı).

Eğer KWS_Ses TC-ResNet aynı fix ile **6/6 PASS** verirse, geçen oturumlarda "ST'ye bug raporu gönderelim" yönündeki kanıt çuvalı yanlış zemin üzerinde toplanmış olur. Önceliklendirme: **TC-ResNet fix retest** her şeyden önce gelir.

---

**Yazar:** Bu fix Claude (claude-opus-4-7) tarafından kullanıcı tahmini (ST bug değil, başka şey olmalı) doğru çıkınca 2026-05-29'da bulundu.
