#ifndef GUI_INFO_H
#define GUI_INFO_H

#include "gui_theme.h"

lv_obj_t *GuiInfo_Create(lv_event_cb_t on_nav, lv_event_cb_t on_back);
void GuiInfo_ClearRefs(void);
void GuiInfo_Update(const AppSystemInfo *info, const AppDateTime *dt,
                    uint32_t voltage_mv, bool alarm);
void GuiInfo_TickBlink(void);

#endif
