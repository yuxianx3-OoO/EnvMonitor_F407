#include "gui_theme.h"
#include <stdio.h>
#include <string.h>

lv_style_t gui_style_screen;
lv_style_t gui_style_card;
lv_style_t gui_style_btn_primary;
lv_style_t gui_style_btn_secondary;
lv_style_t gui_style_btn_danger;
lv_style_t gui_style_modal_mask;
lv_style_t gui_style_modal_card;

static lv_obj_t *active_toast;
static lv_timer_t *toast_timer;

static void ToastTimerCb(lv_timer_t *timer)
{
    (void)timer;
    if (active_toast)
    {
        lv_obj_del(active_toast);
        active_toast = NULL;
    }
    if (toast_timer)
    {
        lv_timer_del(toast_timer);
        toast_timer = NULL;
    }
}

void GuiTheme_Init(void)
{
    lv_disp_t *disp = lv_disp_get_default();
    lv_theme_t *th = lv_theme_default_init(
        disp,
        lv_color_hex(GUI_HEX_PRIMARY),
        lv_color_hex(GUI_HEX_HUM),
        false,
        &gui_font_cn_14);
    lv_disp_set_theme(disp, th);

    lv_style_init(&gui_style_screen);
    lv_style_set_bg_color(&gui_style_screen, lv_color_hex(GUI_HEX_BG));
    lv_style_set_bg_opa(&gui_style_screen, LV_OPA_COVER);
    lv_style_set_text_color(&gui_style_screen, lv_color_hex(GUI_HEX_TEXT));
    lv_style_set_text_font(&gui_style_screen, &gui_font_cn_14);
    lv_style_set_pad_all(&gui_style_screen, 0);
    lv_style_set_border_width(&gui_style_screen, 0);

    lv_style_init(&gui_style_card);
    lv_style_set_bg_color(&gui_style_card, lv_color_hex(GUI_HEX_CARD));
    lv_style_set_bg_opa(&gui_style_card, LV_OPA_COVER);
    lv_style_set_radius(&gui_style_card, 10);
    lv_style_set_border_color(&gui_style_card, lv_color_hex(GUI_HEX_BORDER));
    lv_style_set_border_width(&gui_style_card, 1);
    lv_style_set_shadow_width(&gui_style_card, 4);
    lv_style_set_shadow_opa(&gui_style_card, 15);
    lv_style_set_shadow_ofs_y(&gui_style_card, 1);
    lv_style_set_shadow_color(&gui_style_card, lv_color_hex(0x1E2D50U));
    lv_style_set_pad_all(&gui_style_card, 0);

    lv_style_init(&gui_style_btn_primary);
    lv_style_set_bg_color(&gui_style_btn_primary, lv_color_hex(GUI_HEX_PRIMARY));
    lv_style_set_bg_opa(&gui_style_btn_primary, LV_OPA_COVER);
    lv_style_set_text_color(&gui_style_btn_primary, lv_color_hex(0xFFFFFFU));
    lv_style_set_text_font(&gui_style_btn_primary, &gui_font_cn_14);
    lv_style_set_radius(&gui_style_btn_primary, 8);
    lv_style_set_border_width(&gui_style_btn_primary, 0);
    lv_style_set_shadow_width(&gui_style_btn_primary, 0);

    lv_style_init(&gui_style_btn_secondary);
    lv_style_set_bg_color(&gui_style_btn_secondary, lv_color_hex(GUI_HEX_BORDER));
    lv_style_set_bg_opa(&gui_style_btn_secondary, LV_OPA_COVER);
    lv_style_set_text_color(&gui_style_btn_secondary, lv_color_hex(0x4A5468U));
    lv_style_set_text_font(&gui_style_btn_secondary, &gui_font_cn_14);
    lv_style_set_radius(&gui_style_btn_secondary, 8);
    lv_style_set_border_width(&gui_style_btn_secondary, 0);
    lv_style_set_shadow_width(&gui_style_btn_secondary, 0);

    lv_style_init(&gui_style_btn_danger);
    lv_style_set_bg_color(&gui_style_btn_danger, lv_color_hex(GUI_HEX_ALARM));
    lv_style_set_bg_opa(&gui_style_btn_danger, LV_OPA_COVER);
    lv_style_set_text_color(&gui_style_btn_danger, lv_color_hex(0xFFFFFFU));
    lv_style_set_text_font(&gui_style_btn_danger, &gui_font_cn_14);
    lv_style_set_radius(&gui_style_btn_danger, 8);
    lv_style_set_border_width(&gui_style_btn_danger, 0);
    lv_style_set_shadow_width(&gui_style_btn_danger, 0);

    lv_style_init(&gui_style_modal_mask);
    lv_style_set_bg_color(&gui_style_modal_mask, lv_color_hex(0x182032U));
    lv_style_set_bg_opa(&gui_style_modal_mask, LV_OPA_40);
    lv_style_set_border_width(&gui_style_modal_mask, 0);
    lv_style_set_radius(&gui_style_modal_mask, 0);
    lv_style_set_pad_all(&gui_style_modal_mask, 0);

    lv_style_init(&gui_style_modal_card);
    lv_style_set_bg_color(&gui_style_modal_card, lv_color_hex(GUI_HEX_CARD));
    lv_style_set_bg_opa(&gui_style_modal_card, LV_OPA_COVER);
    lv_style_set_radius(&gui_style_modal_card, 14);
    lv_style_set_border_color(&gui_style_modal_card, lv_color_hex(GUI_HEX_BORDER));
    lv_style_set_border_width(&gui_style_modal_card, 1);
    lv_style_set_shadow_width(&gui_style_modal_card, 14);
    lv_style_set_shadow_opa(&gui_style_modal_card, 50);
    lv_style_set_shadow_ofs_y(&gui_style_modal_card, 4);
    lv_style_set_shadow_color(&gui_style_modal_card, lv_color_hex(0x141E3CU));
    lv_style_set_pad_all(&gui_style_modal_card, 0);
}

void GuiTheme_SetLabelTextIfChanged(lv_obj_t *label, const char *text)
{
    if (!label || !text) return;
    const char *cur = lv_label_get_text(label);
    if (!cur || strcmp(cur, text) != 0)
        lv_label_set_text(label, text);
}

void GuiTheme_CreateStatusBar(lv_obj_t *parent, GuiStatusBar *sb)
{
    memset(sb, 0, sizeof(*sb));

    sb->bar = lv_obj_create(parent);
    lv_obj_remove_style_all(sb->bar);
    lv_obj_set_pos(sb->bar, 0, 0);
    lv_obj_set_size(sb->bar, 240, 24);
    lv_obj_clear_flag(sb->bar, LV_OBJ_FLAG_SCROLLABLE);

    sb->lbl_clock = lv_label_create(sb->bar);
    lv_obj_set_style_text_font(sb->lbl_clock, &gui_font_cn_12, 0);
    lv_obj_set_style_text_color(sb->lbl_clock, lv_color_hex(GUI_HEX_TEXT), 0);
    lv_obj_align(sb->lbl_clock, LV_ALIGN_LEFT_MID, 10, 0);
    lv_label_set_text(sb->lbl_clock, "00:00");

    sb->lbl_alarm = lv_label_create(sb->bar);
    lv_obj_set_style_text_font(sb->lbl_alarm, &gui_font_cn_12, 0);
    lv_obj_set_style_text_color(sb->lbl_alarm, lv_color_hex(GUI_HEX_ALARM), 0);
    lv_obj_align(sb->lbl_alarm, LV_ALIGN_LEFT_MID, 52, 0);
    lv_label_set_text(sb->lbl_alarm, "● 报警");
    lv_obj_add_flag(sb->lbl_alarm, LV_OBJ_FLAG_HIDDEN);

    /* Right side cluster: WiFi icon, MB tag, battery text, battery bar */
    sb->bar_bat = lv_bar_create(sb->bar);
    lv_obj_set_size(sb->bar_bat, 18, 9);
    lv_obj_align(sb->bar_bat, LV_ALIGN_RIGHT_MID, -10, 0);
    lv_bar_set_range(sb->bar_bat, 0, 100);
    lv_bar_set_value(sb->bar_bat, 80, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(sb->bar_bat, lv_color_hex(GUI_HEX_BORDER), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(sb->bar_bat, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(sb->bar_bat, lv_color_hex(GUI_HEX_GOOD), LV_PART_MAIN);
    lv_obj_set_style_border_width(sb->bar_bat, 1, LV_PART_MAIN);
    lv_obj_set_style_pad_all(sb->bar_bat, 1, LV_PART_MAIN);
    lv_obj_set_style_radius(sb->bar_bat, 2, LV_PART_MAIN);
    lv_obj_set_style_bg_color(sb->bar_bat, lv_color_hex(GUI_HEX_GOOD), LV_PART_INDICATOR);
    lv_obj_set_style_radius(sb->bar_bat, 1, LV_PART_INDICATOR);

    sb->lbl_bat = lv_label_create(sb->bar);
    lv_obj_set_style_text_font(sb->lbl_bat, &gui_font_cn_12, 0);
    lv_obj_set_style_text_color(sb->lbl_bat, lv_color_hex(GUI_HEX_MUTED), 0);
    lv_obj_align(sb->lbl_bat, LV_ALIGN_RIGHT_MID, -32, 0);
    lv_label_set_text(sb->lbl_bat, "--V");

    sb->lbl_mb = lv_label_create(sb->bar);
    lv_obj_set_style_text_font(sb->lbl_mb, &gui_font_cn_12, 0);
    lv_obj_set_style_text_color(sb->lbl_mb, lv_color_hex(GUI_HEX_DIM), 0);
    lv_obj_set_style_border_color(sb->lbl_mb, lv_color_hex(GUI_HEX_BORDER), 0);
    lv_obj_set_style_border_width(sb->lbl_mb, 1, 0);
    lv_obj_set_style_radius(sb->lbl_mb, 3, 0);
    lv_obj_set_style_pad_hor(sb->lbl_mb, 3, 0);
    lv_obj_align(sb->lbl_mb, LV_ALIGN_RIGHT_MID, -68, 0);
    lv_label_set_text(sb->lbl_mb, "MB");

    sb->lbl_wifi = lv_label_create(sb->bar);
    lv_obj_set_style_text_font(sb->lbl_wifi, &gui_font_cn_14, 0);
    lv_obj_set_style_text_color(sb->lbl_wifi, lv_color_hex(GUI_HEX_DIM), 0);
    lv_obj_align(sb->lbl_wifi, LV_ALIGN_RIGHT_MID, -94, 0);
    lv_label_set_text(sb->lbl_wifi, LV_SYMBOL_WIFI);
}

void GuiTheme_UpdateStatusBar(GuiStatusBar *sb, const AppDateTime *dt, uint32_t voltage_mv,
                              bool alarm, uint8_t net_status, bool modbus_on)
{
    if (!sb || !sb->bar) return;

    char buf[24];
    if (dt)
    {
        snprintf(buf, sizeof(buf), "%02u:%02u", (unsigned)dt->hour, (unsigned)dt->minute);
        GuiTheme_SetLabelTextIfChanged(sb->lbl_clock, buf);
    }

    sb->last_alarm = alarm;
    if (alarm)
    {
        lv_obj_clear_flag(sb->lbl_alarm, LV_OBJ_FLAG_HIDDEN);
    }
    else
    {
        lv_obj_add_flag(sb->lbl_alarm, LV_OBJ_FLAG_HIDDEN);
    }

    /* WiFi icon color: online=primary, wifi=blue, joining=warn, off/retry=dim */
    uint32_t wifi_col = GUI_HEX_DIM;
    if (net_status == 3U) wifi_col = GUI_HEX_PRIMARY;
    else if (net_status == 2U) wifi_col = GUI_HEX_HUM;
    else if (net_status == 1U) wifi_col = GUI_HEX_WARN;
    lv_obj_set_style_text_color(sb->lbl_wifi, lv_color_hex(wifi_col), 0);

    lv_obj_set_style_text_color(sb->lbl_mb,
        lv_color_hex(modbus_on ? GUI_HEX_PRIMARY : GUI_HEX_DIM), 0);
    lv_obj_set_style_border_color(sb->lbl_mb,
        lv_color_hex(modbus_on ? GUI_HEX_PRIMARY : GUI_HEX_BORDER), 0);

    if (voltage_mv > 0U)
    {
        snprintf(buf, sizeof(buf), "%lu.%02luV",
                 (unsigned long)(voltage_mv / 1000U),
                 (unsigned long)((voltage_mv % 1000U) / 10U));
        GuiTheme_SetLabelTextIfChanged(sb->lbl_bat, buf);

        int pct = 0;
        if (voltage_mv >= 4200U) pct = 100;
        else if (voltage_mv > 3000U) pct = (int)((voltage_mv - 3000U) * 100U / 1200U);
        lv_bar_set_value(sb->bar_bat, pct, LV_ANIM_OFF);

        uint32_t bcol = (pct <= 15) ? GUI_HEX_ALARM : (pct <= 30 ? GUI_HEX_WARN : GUI_HEX_GOOD);
        lv_obj_set_style_bg_color(sb->bar_bat, lv_color_hex(bcol), LV_PART_INDICATOR);
        lv_obj_set_style_border_color(sb->bar_bat, lv_color_hex(bcol), LV_PART_MAIN);
    }
}

void GuiTheme_BlinkStatusBar(GuiStatusBar *sb)
{
    if (!sb || !sb->lbl_alarm || !sb->last_alarm) return;
    sb->blink_on = !sb->blink_on;
    lv_obj_set_style_text_opa(sb->lbl_alarm, sb->blink_on ? LV_OPA_COVER : LV_OPA_30, 0);
}

lv_obj_t *GuiTheme_CreateNavBar(lv_obj_t *parent, GuiPageId active, lv_event_cb_t on_nav)
{
    lv_obj_t *nav = lv_obj_create(parent);
    lv_obj_remove_style_all(nav);
    lv_obj_set_pos(nav, 0, 280);
    lv_obj_set_size(nav, 240, 40);
    lv_obj_set_style_bg_color(nav, lv_color_hex(GUI_HEX_CARD), 0);
    lv_obj_set_style_bg_opa(nav, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(nav, lv_color_hex(GUI_HEX_BORDER), 0);
    lv_obj_set_style_border_width(nav, 1, 0);
    lv_obj_set_style_border_side(nav, LV_BORDER_SIDE_TOP, 0);
    lv_obj_clear_flag(nav, LV_OBJ_FLAG_SCROLLABLE);

    static const char *const icons[3] = {LV_SYMBOL_HOME, LV_SYMBOL_CHARGE, LV_SYMBOL_SETTINGS};
    static const char *const names[3] = {"概览", "趋势", "设置"};
    static const GuiPageId ids[3] = {GUI_PAGE_HOME, GUI_PAGE_TREND, GUI_PAGE_SETTINGS};

    GuiPageId eff = (active == GUI_PAGE_INFO) ? GUI_PAGE_SETTINGS : active;

    for (unsigned i = 0; i < 3U; i++)
    {
        bool on = (eff == ids[i]);
        lv_obj_t *btn = lv_btn_create(nav);
        lv_obj_remove_style_all(btn);
        lv_obj_set_pos(btn, (lv_coord_t)(i * 80U), 0);
        lv_obj_set_size(btn, 80, 39);
        lv_obj_set_style_bg_color(btn, lv_color_hex(GUI_HEX_GOOD_BG), LV_STATE_PRESSED);
        lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, LV_STATE_PRESSED);
        lv_obj_add_event_cb(btn, on_nav, LV_EVENT_CLICKED, (void *)(uintptr_t)ids[i]);

        if (on)
        {
            lv_obj_t *ind = lv_obj_create(btn);
            lv_obj_remove_style_all(ind);
            lv_obj_set_size(ind, 28, 2);
            lv_obj_align(ind, LV_ALIGN_TOP_MID, 0, 0);
            lv_obj_set_style_bg_color(ind, lv_color_hex(GUI_HEX_PRIMARY), 0);
            lv_obj_set_style_bg_opa(ind, LV_OPA_COVER, 0);
            lv_obj_clear_flag(ind, LV_OBJ_FLAG_CLICKABLE);
        }

        lv_color_t col = lv_color_hex(on ? GUI_HEX_PRIMARY : GUI_HEX_DIM);

        lv_obj_t *ic = lv_label_create(btn);
        lv_obj_set_style_text_font(ic, &gui_font_cn_14, 0);
        lv_obj_set_style_text_color(ic, col, 0);
        lv_label_set_text(ic, icons[i]);
        lv_obj_align(ic, LV_ALIGN_TOP_MID, 0, 5);

        lv_obj_t *tx = lv_label_create(btn);
        lv_obj_set_style_text_font(tx, &gui_font_cn_12, 0);
        lv_obj_set_style_text_color(tx, col, 0);
        lv_label_set_text(tx, names[i]);
        lv_obj_align(tx, LV_ALIGN_BOTTOM_MID, 0, -4);
    }

    return nav;
}

void GuiTheme_ShowToast(const char *text, bool is_error)
{
    if (active_toast)
    {
        lv_obj_del(active_toast);
        active_toast = NULL;
    }
    if (toast_timer)
    {
        lv_timer_del(toast_timer);
        toast_timer = NULL;
    }

    active_toast = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(active_toast);
    lv_obj_set_style_bg_color(active_toast,
        lv_color_hex(is_error ? GUI_HEX_ALARM : GUI_HEX_TEXT), 0);
    lv_obj_set_style_bg_opa(active_toast, LV_OPA_90, 0);
    lv_obj_set_style_radius(active_toast, 14, 0);
    lv_obj_set_style_pad_hor(active_toast, 14, 0);
    lv_obj_set_style_pad_ver(active_toast, 6, 0);
    lv_obj_set_size(active_toast, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_align(active_toast, LV_ALIGN_BOTTOM_MID, 0, -52);
    lv_obj_clear_flag(active_toast, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *lbl = lv_label_create(active_toast);
    lv_obj_set_style_text_font(lbl, &gui_font_cn_12, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(0xFFFFFFU), 0);
    lv_label_set_text(lbl, text);

    toast_timer = lv_timer_create(ToastTimerCb, 1600, NULL);
    lv_timer_set_repeat_count(toast_timer, 1);
}
