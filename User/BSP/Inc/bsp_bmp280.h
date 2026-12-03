#ifndef BSP_BMP280_H
#define BSP_BMP280_H

#include "sensor.h"

SensorStatus BMP280_Init(void);
SensorStatus BMP280_Read(int32_t *temp_x100, uint32_t *pressure_pa);

#endif