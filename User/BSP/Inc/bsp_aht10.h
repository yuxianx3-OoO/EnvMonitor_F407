#ifndef BSP_AHT10_H
#define BSP_AHT10_H

#include "sensor.h"
#include <stdbool.h>
#include <stdint.h>

extern const SensorDriver AHT10_Driver;

bool BSP_AHT10_Read(int32_t *temperature_x10, uint32_t *humidity_x10);

#endif