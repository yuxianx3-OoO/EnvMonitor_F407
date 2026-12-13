#ifndef GUI_CALIB_H
#define GUI_CALIB_H

#include "bsp_touch.h"
#include <stdbool.h>

typedef void (*GuiCalibDoneCb)(bool saved, const TouchCalib *calib);

void GuiCalib_Start(GuiCalibDoneCb cb);
bool GuiCalib_IsActive(void);
void GuiCalib_Skip(void);

#endif
