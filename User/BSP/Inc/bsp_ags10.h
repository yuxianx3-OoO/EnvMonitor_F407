#ifndef BSP_AGS10_H
#define BSP_AGS10_H

#include "main.h"
#include <stdbool.h>
#include <stdint.h>

HAL_StatusTypeDef AGS10_StartRead(void);
HAL_StatusTypeDef AGS10_GetTvoc(uint32_t *ppb);
HAL_StatusTypeDef AGS10_GetTvocRaw(uint32_t *ppb, uint8_t raw_frame[5]);
HAL_StatusTypeDef AGS10_ReadResistance(uint32_t *ohms_x100);
HAL_StatusTypeDef AGS10_ZeroCalibrate(bool factory_reset);
HAL_StatusTypeDef AGS10_SetZeroResistance(uint16_t ohms_x100);

#endif
