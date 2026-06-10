/* BME280 driver — Bosch double-precision compensation (§4.2.3).
   Ported from KWS_Basinc_H7 (STM32H7) to STM32N6 NS context.
   Sadece include değişti: stm32h7xx_hal.h -> stm32n6xx_hal.h (bme280.h üstünden). */

#include "bme280.h"

/* ── Register map ──────────────────────────────────────────── */
#define REG_CHIP_ID    0xD0
#define REG_RESET      0xE0
#define REG_CALIB00    0x88   /* 26 bytes: T1-T3, P1-P9, H1 */
#define REG_CALIB26    0xE1   /*  7 bytes: H2-H6            */
#define REG_CTRL_HUM   0xF2
#define REG_CTRL_MEAS  0xF4
#define REG_CONFIG     0xF5
#define REG_DATA       0xF7   /*  8 bytes: press+temp+hum   */

#define BME280_CHIP_ID 0x60

/* ── Calibration data ──────────────────────────────────────── */
typedef struct {
    uint16_t T1;
    int16_t  T2, T3;
    uint16_t P1;
    int16_t  P2, P3, P4, P5, P6, P7, P8, P9;
    uint8_t  H1;
    int16_t  H2;
    uint8_t  H3;
    int16_t  H4, H5;
    int8_t   H6;
} Calib_t;

static Calib_t  cal;
static int32_t  t_fine;

/* ── Low-level I2C helpers ─────────────────────────────────── */
static HAL_StatusTypeDef reg_read(I2C_HandleTypeDef *hi2c,
                                  uint8_t reg, uint8_t *buf, uint16_t len)
{
    return HAL_I2C_Mem_Read(hi2c, BME280_I2C_ADDR,
                            reg, I2C_MEMADD_SIZE_8BIT, buf, len, 100);
}

static HAL_StatusTypeDef reg_write(I2C_HandleTypeDef *hi2c,
                                   uint8_t reg, uint8_t val)
{
    return HAL_I2C_Mem_Write(hi2c, BME280_I2C_ADDR,
                             reg, I2C_MEMADD_SIZE_8BIT, &val, 1, 100);
}

/* ── Read calibration data ─────────────────────────────────── */
static void read_calib(I2C_HandleTypeDef *hi2c)
{
    uint8_t b[26];
    reg_read(hi2c, REG_CALIB00, b, 26);
    cal.T1 = (uint16_t)(b[1]  << 8 | b[0]);
    cal.T2 = (int16_t) (b[3]  << 8 | b[2]);
    cal.T3 = (int16_t) (b[5]  << 8 | b[4]);
    cal.P1 = (uint16_t)(b[7]  << 8 | b[6]);
    cal.P2 = (int16_t) (b[9]  << 8 | b[8]);
    cal.P3 = (int16_t) (b[11] << 8 | b[10]);
    cal.P4 = (int16_t) (b[13] << 8 | b[12]);
    cal.P5 = (int16_t) (b[15] << 8 | b[14]);
    cal.P6 = (int16_t) (b[17] << 8 | b[16]);
    cal.P7 = (int16_t) (b[19] << 8 | b[18]);
    cal.P8 = (int16_t) (b[21] << 8 | b[20]);
    cal.P9 = (int16_t) (b[23] << 8 | b[22]);
    cal.H1 = b[25];

    uint8_t h[7];
    reg_read(hi2c, REG_CALIB26, h, 7);
    cal.H2 = (int16_t) (h[1] << 8 | h[0]);
    cal.H3 = h[2];
    cal.H4 = (int16_t)(((int8_t)h[3] << 4) | (h[4] & 0x0F));
    cal.H5 = (int16_t)(((int8_t)h[5] << 4) | (h[4] >> 4));
    cal.H6 = (int8_t)  h[6];
}

/* ── Compensation formulas (Bosch datasheet §4.2.3) ───────── */
static float comp_temp(int32_t adc_T)
{
    double v1 = ((double)adc_T / 16384.0 - (double)cal.T1 / 1024.0) * (double)cal.T2;
    double v2 = ((double)adc_T / 131072.0 - (double)cal.T1 / 8192.0);
    v2 = v2 * v2 * (double)cal.T3;
    t_fine = (int32_t)(v1 + v2);
    return (float)((v1 + v2) / 5120.0);
}

static float comp_press(int32_t adc_P)
{
    double v1 = (double)t_fine / 2.0 - 64000.0;
    double v2 = v1 * v1 * (double)cal.P6 / 32768.0;
    v2 += v1 * (double)cal.P5 * 2.0;
    v2 = v2 / 4.0 + (double)cal.P4 * 65536.0;
    v1 = ((double)cal.P3 * v1 * v1 / 524288.0 + (double)cal.P2 * v1) / 524288.0;
    v1 = (1.0 + v1 / 32768.0) * (double)cal.P1;
    if (v1 == 0.0) return 0.0f;
    double p = 1048576.0 - (double)adc_P;
    p = (p - v2 / 4096.0) * 6250.0 / v1;
    v1 = (double)cal.P9 * p * p / 2147483648.0;
    v2 = p * (double)cal.P8 / 32768.0;
    p += (v1 + v2 + (double)cal.P7) / 16.0;
    return (float)(p / 100.0);  /* Pa → hPa */
}

static float comp_hum(int32_t adc_H)
{
    double h = (double)t_fine - 76800.0;
    h = (adc_H - ((double)cal.H4 * 64.0 + (double)cal.H5 / 16384.0 * h)) *
        ((double)cal.H2 / 65536.0 * (1.0 + (double)cal.H6 / 67108864.0 * h *
        (1.0 + (double)cal.H3 / 67108864.0 * h)));
    h *= 1.0 - (double)cal.H1 * h / 524288.0;
    if (h > 100.0) h = 100.0;
    if (h <   0.0) h =   0.0;
    return (float)h;
}

/* ── Public API ────────────────────────────────────────────── */
HAL_StatusTypeDef BME280_Init(I2C_HandleTypeDef *hi2c)
{
    uint8_t id;
    if (reg_read(hi2c, REG_CHIP_ID, &id, 1) != HAL_OK) return HAL_ERROR;
    if (id != BME280_CHIP_ID) return HAL_ERROR;

    reg_write(hi2c, REG_RESET, 0xB6);
    HAL_Delay(10);

    read_calib(hi2c);

    reg_write(hi2c, REG_CTRL_HUM,  0x01);  /* hum  osrs x1          */
    reg_write(hi2c, REG_CONFIG,    0xA0);  /* standby 1s, filter off */
    reg_write(hi2c, REG_CTRL_MEAS, 0x27);  /* temp/press osrs x1,
                                               normal mode            */
    return HAL_OK;
}

HAL_StatusTypeDef BME280_Read(I2C_HandleTypeDef *hi2c, BME280_Data *out)
{
    uint8_t b[8];
    if (reg_read(hi2c, REG_DATA, b, 8) != HAL_OK) return HAL_ERROR;

    int32_t adc_P = (int32_t)(((uint32_t)b[0] << 12) | ((uint32_t)b[1] << 4) | (b[2] >> 4));
    int32_t adc_T = (int32_t)(((uint32_t)b[3] << 12) | ((uint32_t)b[4] << 4) | (b[5] >> 4));
    int32_t adc_H = (int32_t)(((uint32_t)b[6] <<  8) |  (uint32_t)b[7]);

    out->temperature = comp_temp(adc_T);   /* must be first — sets t_fine */
    out->pressure    = comp_press(adc_P);
    out->humidity    = comp_hum(adc_H);

    return HAL_OK;
}
