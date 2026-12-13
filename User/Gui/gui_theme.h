#ifndef GUI_THEME_H
#define GUI_THEME_H

#include "lvgl.h"
#include "app_bridge.h"
#include "gui_fonts.h"
#include <stdbool.h>
#include <stdint.h>

/* Light theme palette (matches approved mockup) */
#define GUI_HEX_BG        0xF2F4F8U
#define GUI_HEX_CARD      0xFFFFFFU
#define GUI_HEX_BORDER    0xE3E7EFU
#define GUI_HEX_TEXT      0x1B2333U
#define GUI_HEX_MUTED     0x6B7489U
#define GUI_HEX_DIM       0xA0A8B8U
#define GUI_HEX_PRIMARY   0x0D9488U
#define GUI_HEX_TEMP      0xF26B2CU
#define GUI_HEX_HUM       0x2F86EBU
#define GUI_HEX_LIGHT     0xE0A100U
#define GUI_HEX_PRESS     0x7C5CF0U
#define GUI_HEX_GOOD      0x13A86FU
#define GUI_HEX_WARN      0xE0A100U
#define GUI_HEX_ALARM     0xE5484DU
#define GUI_HEX_GOOD_BG   0xE3F6F3U
#define GUI_HEX_WARN_BG   0xFEF7E0U
#define GUI_HEX_ALARM_BG  0xFDEBECU

typedef enum
{
    GUI_PAGE_HOME = 0,
    GUI_PAGE_TREND = 1,
    GUI_PAGE_SETTINGS = 2,
    GUI_PAGE_INFO = 3
} GuiPageId;

typedef struct
{
    lv_obj_t *bar;
    lv_obj_t *lbl_clock;
    lv_obj_t *lbl_alarm;
    lv_obj_t *lbl_wifi;
    lv_obj_t *lbl_mb;
    lv_obj_t *lbl_bat;
    lv_obj_t *bar_bat;
    bool last_alarm;
    bool blink_on;
} GuiStatusBar;

extern lv_style_t gui_style_screen;
extern lv_style_t gui_style_card;
extern lv_style_t gui_style_btn_primary;
extern lv_style_t gui_style_btn_secondary;
extern lv_style_t gui_style_btn_danger;
extern lv_style_t gui_style_modal_mask;
extern lv_style_t gui_style_modal_card;

void GuiTheme_Init(void);
void GuiTheme_CreateStatusBar(lv_obj_t *parent, GuiStatusBar *sb);
void GuiTheme_UpdateStatusBar(GuiStatusBar *sb, const AppDateTime *dt, uint32_t voltage_mv,
                              bool alarm, uint8_t net_status, bool modbus_on);
void GuiTheme_BlinkStatusBar(GuiStatusBar *sb);
lv_obj_t *GuiTheme_CreateNavBar(lv_obj_t *parent, GuiPageId active, lv_event_cb_t on_nav);
void GuiTheme_ShowToast(const char *text, bool is_error);
void GuiTheme_SetLabelTextIfChanged(lv_obj_t *label, const char *text);

#endif
