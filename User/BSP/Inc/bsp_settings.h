#ifndef BSP_SETTINGS_H
#define BSP_SETTINGS_H

#include <stdbool.h>
#include <stdint.h>

uint32_t Settings_LoadLevel(uint32_t fallback);
bool Settings_SaveLevel(uint32_t level);
uint16_t Settings_LoadThreshold(void);
bool Settings_SaveThreshold(uint16_t threshold);

#endif
