#ifndef BSP_SETTINGS_H
#define BSP_SETTINGS_H

#include "bsp_touch.h"
#include <stdbool.h>
#include <stdint.h>

#define SETTINGS_TVOC_MIN      50U
#define SETTINGS_TVOC_MAX      2000U
#define SETTINGS_TVOC_DEFAULT  500U
#define SETTINGS_LOG_DEFAULT   3U
#define SETTINGS_MB_ADDR_DEF   1U
#define SETTINGS_MB_BAUD_DEF   9600U
#define SETTINGS_SCREEN_DEF_S  60U

typedef struct
{
    uint16_t tvoc_threshold;
    uint8_t log_level;
    uint8_t modbus_address;
    uint32_t modbus_baud;
    uint16_t screen_timeout_s;
    uint16_t ags_zero_r0;   /* 0=factory default, 1..65534=custom R0 in 0.1 kOhm */
    TouchCalib touch_calib;
} AppConfig;

void Settings_Defaults(AppConfig *cfg);
void Settings_Get(AppConfig *cfg);
bool Settings_Put(const AppConfig *cfg);
bool Settings_ResetDefaults(void);

/* Backward-compatible helpers */
uint32_t Settings_LoadLevel(uint32_t fallback);
bool Settings_SaveLevel(uint32_t level);
uint16_t Settings_LoadThreshold(void);
bool Settings_SaveThreshold(uint16_t threshold);

#endif
