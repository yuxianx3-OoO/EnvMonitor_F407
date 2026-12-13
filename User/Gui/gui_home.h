#ifndef GUI_HOME_H
#define GUI_HOME_H

#include "gui_theme.h"

lv_obj_t *GuiHome_Create(lv_event_cb_t on_nav);
void GuiHome_ClearRefs(void);
void GuiHome_Update(const EnvSample *sample, bool have_sample, uint16_t tvoc_threshold,
                    const AppDateTime *dt, uint8_t net_status, bool modbus_on);
void GuiHome_TickBlink(void);
void GuiHome_OnSensorSample(const EnvSample *sample);

#endif
