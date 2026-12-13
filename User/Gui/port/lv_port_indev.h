#ifndef LV_PORT_INDEV_H
#define LV_PORT_INDEV_H

#include "lvgl.h"
#include <stdbool.h>
#include <stdint.h>

void LV_PortIndev_Init(void);
uint32_t LV_PortIndev_LastActivityTick(void);
void LV_PortIndev_ResetActivity(void);
void LV_PortIndev_SetCalibrationMode(bool enable);

#endif
