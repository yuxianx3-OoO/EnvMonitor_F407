#ifndef GUI_TREND_H
#define GUI_TREND_H

#include "gui_theme.h"

lv_obj_t *GuiTrend_Create(lv_event_cb_t on_nav);
void GuiTrend_ClearRefs(void);
void GuiTrend_PushSample(const EnvSample *sample);
void GuiTrend_Refresh(const AppDateTime *dt, uint32_t voltage_mv,
                      bool alarm, uint8_t net_status, bool modbus_on);
void GuiTrend_TickBlink(void);

#endif
