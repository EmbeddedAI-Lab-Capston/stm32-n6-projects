#ifndef MPU6050_H
#define MPU6050_H

#include "stm32n6xx_hal.h"

/* MPU6050 I2C 7-bit adres = 0x68 (AD0 GND). 0x69 = AD0 3.3V.
   Bus default scan'de iki adresi de denemek lazım. */
#define MPU6050_ADDR_AD0_LOW    (0x68 << 1)
#define MPU6050_ADDR_AD0_HIGH   (0x69 << 1)

/* Register map */
#define MPU6050_REG_PWR_MGMT_1   0x6B
#define MPU6050_REG_SMPLRT_DIV   0x19
#define MPU6050_REG_CONFIG       0x1A
#define MPU6050_REG_ACCEL_CFG    0x1C
#define MPU6050_REG_GYRO_CFG     0x1B
#define MPU6050_REG_ACCEL_XOUT   0x3B
#define MPU6050_REG_WHO_AM_I     0x75
#define MPU6050_WHOAMI_EXPECTED  0x68

/* Accel sensitivity: ±4g full-scale → 8192 LSB/g.
   WISDM training notebook bu ölçeği kullanır. */
#define MPU6050_ACCEL_SENS_4G    8192.0f
#define MPU6050_ACCEL_CFG_4G     0x08
/* Gyro full-scale ±250 dps → 131 LSB/(deg/s). WISDM kullanmıyor ama sabit. */
#define MPU6050_GYRO_SENS_250    131.0f
#define MPU6050_G_TO_MS2         9.80665f

typedef struct {
  float ax_g, ay_g, az_g;     /* g cinsinden */
  float ax_ms2, ay_ms2, az_ms2;
} MPU6050_AccelSample;

/* Init verilen bus üzerinden: WHO_AM_I check, reset, PWR_MGMT_1=0, 20 Hz sample
   rate (SMPLRT_DIV=49), DLPF 10 Hz, ±4g accel, ±250 dps gyro. */
HAL_StatusTypeDef MPU6050_Init(I2C_HandleTypeDef *hi2c, uint8_t addr);

/* Sadece accel (6 byte) oku. Hem g hem m/s² doldurur (WISDM m/s² ister). */
HAL_StatusTypeDef MPU6050_ReadAccel(I2C_HandleTypeDef *hi2c, uint8_t addr,
                                    MPU6050_AccelSample *out);

/* Bus üzerinde MPU6050 ara (0x68/0x69), bulduğu ilk adresi dön (0 = bulunamadı). */
uint8_t MPU6050_Probe(I2C_HandleTypeDef *hi2c);

#endif /* MPU6050_H */
