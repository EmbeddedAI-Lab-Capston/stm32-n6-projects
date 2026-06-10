/* MPU6050 (GY-521) driver — KWS_Deploy/Core/Src/main.c (STM32H7) port'u.
   STM32N6 NS context'inde I2C1 (PH9/PC1) veya I2C2 (PB10/PB11) bus'undan kullanılır.
   Dual-bus scan ile bus runtime'da seçilir, sensör hangisindeyse o.

   WISDM/UCI-HAR aktivite tanıma modelleri ±4g accel + 20 Hz sample rate ile
   eğitildi — driver bu konfigle initialize eder. */

#include "mpu6050.h"
#include <stdint.h>

static HAL_StatusTypeDef reg_read(I2C_HandleTypeDef *hi2c, uint8_t addr,
                                  uint8_t reg, uint8_t *buf, uint16_t len)
{
  return HAL_I2C_Mem_Read(hi2c, addr, reg, I2C_MEMADD_SIZE_8BIT, buf, len, 100);
}

static HAL_StatusTypeDef reg_write(I2C_HandleTypeDef *hi2c, uint8_t addr,
                                   uint8_t reg, uint8_t val)
{
  return HAL_I2C_Mem_Write(hi2c, addr, reg, I2C_MEMADD_SIZE_8BIT, &val, 1, 100);
}

uint8_t MPU6050_Probe(I2C_HandleTypeDef *hi2c)
{
  uint8_t id = 0;
  /* WHO_AM_I 0x68 dönmeli; bazı klonlarda 0x70/0x71 vs olabilir,
     yine de adres cevap veriyorsa kullanılabilir. */
  if (HAL_I2C_IsDeviceReady(hi2c, MPU6050_ADDR_AD0_LOW, 2, 50) == HAL_OK) {
    if (reg_read(hi2c, MPU6050_ADDR_AD0_LOW, MPU6050_REG_WHO_AM_I, &id, 1) == HAL_OK) {
      return 0x68;  /* adres cevapladı, id ne dönerse */
    }
  }
  if (HAL_I2C_IsDeviceReady(hi2c, MPU6050_ADDR_AD0_HIGH, 2, 50) == HAL_OK) {
    if (reg_read(hi2c, MPU6050_ADDR_AD0_HIGH, MPU6050_REG_WHO_AM_I, &id, 1) == HAL_OK) {
      return 0x69;
    }
  }
  return 0;
}

HAL_StatusTypeDef MPU6050_Init(I2C_HandleTypeDef *hi2c, uint8_t addr)
{
  uint16_t i2c_addr = (uint16_t)(addr << 1);
  uint8_t id;

  if (reg_read(hi2c, i2c_addr, MPU6050_REG_WHO_AM_I, &id, 1) != HAL_OK) {
    return HAL_ERROR;
  }
  /* MPU6050 expected 0x68 — bazı klonlarda farklı, sadece comm OK yeter */
  (void)id;

  /* Reset PWR_MGMT_1 = 0 (sleep clear, internal 8MHz osc) */
  if (reg_write(hi2c, i2c_addr, MPU6050_REG_PWR_MGMT_1, 0x00) != HAL_OK) return HAL_ERROR;
  HAL_Delay(100);

  /* SMPLRT_DIV = 49 → 1000/(49+1) = 20 Hz (WISDM ile aynı) */
  if (reg_write(hi2c, i2c_addr, MPU6050_REG_SMPLRT_DIV, 49) != HAL_OK) return HAL_ERROR;

  /* DLPF_CFG=5 (10 Hz bandwidth) */
  if (reg_write(hi2c, i2c_addr, MPU6050_REG_CONFIG, 0x05) != HAL_OK) return HAL_ERROR;

  /* ACCEL_CONFIG: ±4g */
  if (reg_write(hi2c, i2c_addr, MPU6050_REG_ACCEL_CFG, MPU6050_ACCEL_CFG_4G) != HAL_OK) return HAL_ERROR;

  /* GYRO_CONFIG: ±250 dps (default), WISDM gyro kullanmıyor ama sabit kalsın */
  if (reg_write(hi2c, i2c_addr, MPU6050_REG_GYRO_CFG, 0x00) != HAL_OK) return HAL_ERROR;

  return HAL_OK;
}

HAL_StatusTypeDef MPU6050_ReadAccel(I2C_HandleTypeDef *hi2c, uint8_t addr,
                                    MPU6050_AccelSample *out)
{
  uint16_t i2c_addr = (uint16_t)(addr << 1);
  uint8_t raw[6];
  if (reg_read(hi2c, i2c_addr, MPU6050_REG_ACCEL_XOUT, raw, 6) != HAL_OK) {
    return HAL_ERROR;
  }
  int16_t rx = (int16_t)(((uint16_t)raw[0] << 8) | raw[1]);
  int16_t ry = (int16_t)(((uint16_t)raw[2] << 8) | raw[3]);
  int16_t rz = (int16_t)(((uint16_t)raw[4] << 8) | raw[5]);
  float gx = (float)rx / MPU6050_ACCEL_SENS_4G;
  float gy = (float)ry / MPU6050_ACCEL_SENS_4G;
  float gz = (float)rz / MPU6050_ACCEL_SENS_4G;
  out->ax_g = gx; out->ay_g = gy; out->az_g = gz;
  out->ax_ms2 = gx * MPU6050_G_TO_MS2;
  out->ay_ms2 = gy * MPU6050_G_TO_MS2;
  out->az_ms2 = gz * MPU6050_G_TO_MS2;
  return HAL_OK;
}
