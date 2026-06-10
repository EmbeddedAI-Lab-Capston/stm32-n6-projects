#ifndef BME280_H
#define BME280_H

#include "stm32n6xx_hal.h"

#define BME280_I2C_ADDR  (0x76 << 1)

typedef struct {
    float temperature;  /* °C  */
    float humidity;     /* %   */
    float pressure;     /* hPa */
} BME280_Data;

HAL_StatusTypeDef BME280_Init(I2C_HandleTypeDef *hi2c);
HAL_StatusTypeDef BME280_Read(I2C_HandleTypeDef *hi2c, BME280_Data *out);

#endif /* BME280_H */
