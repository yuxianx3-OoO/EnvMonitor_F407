#ifndef BSP_BH1750_H
#define BSP_BH1750_H

#include "sensor.h"

SensorStatus BH1750_Init(void);
SensorStatus BH1750_Read(SensorSample *sample);

#endif