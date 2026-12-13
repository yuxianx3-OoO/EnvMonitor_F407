#ifndef APP_BRIDGE_H
#define APP_BRIDGE_H

#include "bsp_settings.h"
#include "env_sample.h"
#include <stdbool.h>
#include <stdint.h>

typedef enum
{
    CFG_OP_SAVE_CONFIG = 0,
    CFG_OP_SET_DATETIME,
    CFG_OP_RESET_DEFAULTS,
    CFG_OP_REQUEST_OTA,
    CFG_OP_REBOOT
} CfgOpType;

typedef struct
{
    uint16_t year;   /* 2020..2099 */
    uint8_t month;   /* 1..12 */
    uint8_t day;     /* 1..31 */
    uint8_t hour;    /* 0..23 */
    uint8_t minute;  /* 0..59 */
} AppDateTime;

typedef struct
{
    CfgOpType op;
    AppConfig config;
    AppDateTime dt;
} CfgRequest;

typedef struct
{
    CfgOpType op;
    bool ok;
} CfgResult;

typedef struct
{
    uint32_t uptime_ms;
    uint32_t free_heap_bytes;
    uint32_t modbus_frames;
    uint32_t modbus_errors;
    uint8_t cpu_percent;
    uint8_t modbus_enabled;
    uint8_t net_status;
    uint8_t ota_status;
    uint8_t ota_percent;
    uint8_t fw_version;
    uint8_t sensor_aht10;   /* 0=err, 1=ok */
    uint8_t sensor_bh1750;  /* 0=err, 1=ok */
    uint8_t sensor_bmp280;  /* 0=err, 1=ok */
    uint8_t sensor_ags10;   /* 0=err, 1=ok, 2=warming/cal */
    uint8_t nor_ok;         /* 0=err, 1=ok */
    uint8_t esp_ok;         /* 0=off, 1=ok, 2=joining */
} AppSystemInfo;

/* Implemented in freertos.c */
bool AppBridge_SubmitConfig(const CfgRequest *req);
bool AppBridge_PollConfigResult(CfgResult *res);
void AppBridge_GetSystemInfo(AppSystemInfo *info);
void AppBridge_GetDateTime(AppDateTime *dt);
void AppBridge_MarkDisplayHealth(void);
bool AppBridge_PollDisplaySample(EnvSample *sample);
bool AppBridge_TakeLcdTestRequest(void);

#endif
