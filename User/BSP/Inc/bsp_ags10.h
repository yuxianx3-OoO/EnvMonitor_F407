#ifndef BSP_AGS10_H
#define BSP_AGS10_H

#include "main.h"

HAL_StatusTypeDef AGS10_StartRead(void);
HAL_StatusTypeDef AGS10_GetTvoc(uint32_t *ppb);

#endif