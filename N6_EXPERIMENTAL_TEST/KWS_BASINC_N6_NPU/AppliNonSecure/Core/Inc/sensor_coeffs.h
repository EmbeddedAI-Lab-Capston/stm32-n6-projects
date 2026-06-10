#ifndef SENSOR_COEFFS_H
#define SENSOR_COEFFS_H

#include <stdint.h>

/* Ported from KWS_Basinc_H7 — identical normalize/quant parameters.
   H7'de X-CUBE-AI 10.2.0 ai_network_* API ile 4 model çalıştırıldı,
   bu coeffs onların report'undan alındı. N6'da STEdgeAI 4.0.0 STAI API
   ile aynı .tflite modellerini kullanacağız; quant scale/zp .tflite
   gömülü olduğundan TEORİDE aynı kalır. Build sonrası
   stai_network_info ile doğrulayacağız (mismatch varsa buradaki
   değerleri stai_info'dan oku ile günceller). */

/* ================================================================
 * ANOMALY  (anomaly_cnn_int8.tflite + anomaly_mlp_int8.tflite)
 * Input  : [Temperature, Humidity, CO]  →  int8(1×3×1)
 * Output : [Normal, Anomali]            →  int8(1×2)
 * Dataset: IoT Telemetry, balanced 10:1
 * ================================================================ */

#define A_TEMP_MEAN    22.267314f
#define A_TEMP_STD      2.788822f
#define A_HUM_MEAN     61.317606f
#define A_HUM_STD      11.624848f
#define A_CO_MEAN       0.004589f
#define A_CO_STD        0.001532f

/* CO sensörü yok → mean değer → normalize = 0.0 → INT8 = INPUT_ZP */
#define A_CO_FIXED      0.004589f

/* Giriş tensor quantizasyonu  —  report: QLinear(0.037805241, 45, int8) */
#define A_INPUT_SCALE   0.037805241f
#define A_INPUT_ZP      45

/* Çıkış tensor quantizasyonu  —  report: QLinear(0.003906250, -128, int8) */
#define A_OUTPUT_SCALE  0.003906250f   /* = 1/256 */
#define A_OUTPUT_ZP    (-128)

#define A_CLASS_NORMAL  0
#define A_CLASS_ANOMALY 1
static const char * const A_LABELS[2] = {"Normal", "Anomali"};


/* ================================================================
 * WEATHER  (weather_cnn_int8.tflite + weather_mlp_int8.tflite)
 * Input  : [Temperature, Humidity, Pressure]  →  int8(1×3×1)
 * Output : [Sunny, Rainy, Cloudy, Snowy]      →  int8(1×4)
 * Dataset: Weather Type Classification
 * ================================================================ */

#define W_TEMP_MEAN    19.080682f
#define W_TEMP_STD     17.331159f
#define W_HUM_MEAN     68.559091f
#define W_HUM_STD      20.172474f
#define W_PRES_MEAN  1005.656206f
#define W_PRES_STD     37.311331f

#define W_INPUT_SCALE   0.030175343f
#define W_INPUT_ZP      (-26)

#define W_OUTPUT_SCALE  0.003906250f
#define W_OUTPUT_ZP     (-128)

static const char * const W_LABELS[4] = {"Sunny", "Rainy", "Cloudy", "Snowy"};


/* ================================================================
 * Yardımcı fonksiyonlar
 * ================================================================ */

#define CLAMP_INT8(x) \
    ((int8_t)(((x) > 127) ? 127 : (((x) < -128) ? -128 : (x))))

static inline int8_t quant_to_int8(float norm_val, float scale, int32_t zp)
{
    float q = (norm_val / scale) + (float)zp;
    int32_t qi = (int32_t)(q >= 0.0f ? q + 0.5f : q - 0.5f);
    return CLAMP_INT8(qi);
}

static inline uint32_t int8_to_pct(int8_t val)
{
    return (uint32_t)(((int32_t)val + 128) * 100 / 256);
}

#endif /* SENSOR_COEFFS_H */
