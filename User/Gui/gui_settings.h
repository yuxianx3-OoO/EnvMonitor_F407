#ifndef GUI_SETTINGS_H
#define GUI_SETTINGS_H

#include "gui_theme.h"

typedef void (*GuiSettingsActionCb)(void);
typedef void (*GuiSettingsSubmitCb)(const CfgRequest *req);

typedef struct
{
    lv_event_cb_t on_nav;
    GuiSettingsActionCb on_open_info;
    GuiSettingsActionCb on_open_calib;
    GuiSettingsSubmitCb on_submit;
} GuiSettingsCallbacks;

lv_obj_t *GuiSettings_Create(const GuiSettingsCallbacks *cbs);
void GuiSettings_ClearRefs(void);
void GuiSettings_Update(const AppConfig *cfg, const AppDateTime *dt, uint32_t voltage_mv,
                        bool alarm, uint8_t net_status, bool modbus_on, uint8_t fw_ver);
void GuiSettings_TickBlink(void);
void GuiSettings_CloseModal(void);

#endif
