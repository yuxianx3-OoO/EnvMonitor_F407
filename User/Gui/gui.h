#ifndef GUI_H
#define GUI_H

#include <stdint.h>

typedef struct
{
    uint32_t total;
    uint32_t free_bytes;
    uint32_t largest;
    uint32_t peak;
    uint8_t frag_pct;
} GuiMemoryStats;

/* Task-context snapshot. total == 0 until the first GUI sample. */
GuiMemoryStats Gui_GetMemoryStats(void);
void Gui_RunTask(void);
void Gui_RequestCalibration(void);
void Gui_NotifyKeyPress(void);

#endif
