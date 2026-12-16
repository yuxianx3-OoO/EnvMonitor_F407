#include "gui_info.h"
#include <stdio.h>
#include <string.h>

static lv_obj_t *scr_info;
static GuiStatusBar sb_info;

static lv_obj_t *lbl_fw;
static lv_obj_t *lbl_uptime;
static lv_obj_t *lbl_cpu_heap;
static lv_obj_t *lbl_mb_stats;

static lv_obj_t *dots[6];
static lv_obj_t *subs[6];

static lv_obj_t *AddKvRow(lv_obj_t *parent, lv_coord_t y, const char *key)
{
    lv_obj_t *k = lv_label_create(parent);
    lv_obj_set_style_text_font(k, &gui_font_cn_12, 0);
    lv_obj_set_style_text_color(k, lv_color_hex(GUI_HEX_MUTED), 0);
    lv_obj_set_pos(k, 10, y);
    lv_label_set_text(k, key);

    lv_obj_t *v = lv_label_create(parent);
    lv_obj_set_style_text_font(v, &gui_font_cn_12, 0);
    lv_obj_set_style_text_color(v, lv_color_hex(GUI_HEX_TEXT), 0);
    lv_obj_align(v, LV_ALIGN_TOP_RIGHT, -10, y);
    lv_label_set_text(v, "--");
    return v;
}

static void SetPeripState(unsigned idx, const char *base_label, uint8_t state)
{
    uint32_t col = GUI_HEX_ALARM;
    char buf[32];
    if (state == 1U)
    {
        col = GUI_HEX_GOOD;
        snprintf(buf, sizeof(buf), "%s · 正常", base_label);
    }
    else if (state == 2U)
    {
        col = GUI_HEX_WARN;
        snprintf(buf, sizeof(buf), "%s · 预热中", base_label);
    }
    else
    {
        snprintf(buf, sizeof(buf), "%s · 离线", base_label);
    }
    lv_obj_set_style_bg_color(dots[idx], lv_color_hex(col), 0);
    GuiTheme_SetLabelTextIfChanged(subs[idx], buf);
}

lv_obj_t *GuiInfo_Create(lv_event_cb_t on_nav, lv_event_cb_t on_back)
{
    scr_info = lv_obj_create(NULL);
    lv_obj_add_style(scr_info, &gui_style_screen, 0);
    lv_obj_clear_flag(scr_info, LV_OBJ_FLAG_SCROLLABLE);

    GuiTheme_CreateStatusBar(scr_info, &sb_info);

    /* Header with Back button */
    lv_obj_t *btn_back = lv_btn_create(scr_info);
    lv_obj_remove_style_all(btn_back);
    lv_obj_set_pos(btn_back, 4, 24);
    lv_obj_set_size(btn_back, 120, 28);
    lv_obj_add_event_cb(btn_back, on_back, LV_EVENT_CLICKED, NULL);

    lv_obj_t *ic = lv_label_create(btn_back);
    lv_obj_set_style_text_font(ic, &gui_font_cn_14, 0);
    lv_obj_set_style_text_color(ic, lv_color_hex(GUI_HEX_TEXT), 0);
    lv_label_set_text(ic, LV_SYMBOL_LEFT);
    lv_obj_align(ic, LV_ALIGN_LEFT_MID, 8, 0);

    lv_obj_t *hdr = lv_label_create(btn_back);
    lv_obj_set_style_text_font(hdr, &gui_font_cn_16, 0);
    lv_obj_set_style_text_color(hdr, lv_color_hex(GUI_HEX_TEXT), 0);
    lv_label_set_text(hdr, "设备信息");
    lv_obj_align(hdr, LV_ALIGN_LEFT_MID, 26, 0);

    /* System summary card */
    lv_obj_t *card = lv_obj_create(scr_info);
    lv_obj_add_style(card, &gui_style_card, 0);
    lv_obj_set_pos(card, 8, 55);
    lv_obj_set_size(card, 224, 92);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    lbl_fw       = AddKvRow(card, 8,  "固件版本");
    lbl_uptime   = AddKvRow(card, 29, "运行时间");
    lbl_cpu_heap = AddKvRow(card, 50, "CPU / 剩余堆");
    lbl_mb_stats = AddKvRow(card, 71, "Modbus 帧");

    lv_obj_t *sec = lv_label_create(scr_info);
    lv_obj_set_style_text_font(sec, &gui_font_cn_12, 0);
    lv_obj_set_style_text_color(sec, lv_color_hex(GUI_HEX_DIM), 0);
    lv_obj_set_pos(sec, 12, 152);
    lv_label_set_text(sec, "传感器与外设状态");

    static const char *const names[6] = {"AHT10", "BH1750", "BMP280", "AGS10", "W25Q128", "RMII PHY"};
    static const char *const roles[6] = {"温湿度", "光照", "气压", "TVOC", "存储", "网络"};

    for (unsigned i = 0; i < 6U; i++)
    {
        lv_coord_t col = (lv_coord_t)(i & 1U);
        lv_coord_t row = (lv_coord_t)(i >> 1U);
        lv_obj_t *c = lv_obj_create(scr_info);
        lv_obj_add_style(c, &gui_style_card, 0);
        lv_obj_set_style_radius(c, 8, 0);
        lv_obj_set_pos(c, (lv_coord_t)(8 + col * 114), (lv_coord_t)(169 + row * 36));
        lv_obj_set_size(c, 110, 32);
        lv_obj_clear_flag(c, LV_OBJ_FLAG_SCROLLABLE);

        dots[i] = lv_obj_create(c);
        lv_obj_remove_style_all(dots[i]);
        lv_obj_set_pos(dots[i], 8, 13);
        lv_obj_set_size(dots[i], 6, 6);
        lv_obj_set_style_radius(dots[i], LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(dots[i], lv_color_hex(GUI_HEX_DIM), 0);
        lv_obj_set_style_bg_opa(dots[i], LV_OPA_COVER, 0);

        lv_obj_t *n = lv_label_create(c);
        lv_obj_set_style_text_font(n, &gui_font_cn_12, 0);
        lv_obj_set_style_text_color(n, lv_color_hex(GUI_HEX_TEXT), 0);
        lv_obj_set_pos(n, 19, 3);
        lv_label_set_text(n, names[i]);

        subs[i] = lv_label_create(c);
        lv_obj_set_style_text_font(subs[i], &gui_font_cn_12, 0);
        lv_obj_set_style_text_color(subs[i], lv_color_hex(GUI_HEX_DIM), 0);
        lv_obj_set_pos(subs[i], 19, 16);
        lv_label_set_text(subs[i], roles[i]);
    }

    GuiTheme_CreateNavBar(scr_info, GUI_PAGE_INFO, on_nav);
    return scr_info;
}

void GuiInfo_ClearRefs(void)
{
    scr_info = NULL;
    memset(&sb_info, 0, sizeof(sb_info));
    lbl_fw = lbl_uptime = lbl_cpu_heap = lbl_mb_stats = NULL;
    memset(dots, 0, sizeof(dots));
    memset(subs, 0, sizeof(subs));
}

void GuiInfo_Update(const AppSystemInfo *info, const AppDateTime *dt,
                    uint32_t voltage_mv, bool alarm)
{
    if (!scr_info || !info) return;

    GuiTheme_UpdateStatusBar(&sb_info, dt, voltage_mv, alarm,
                             info->net_status, info->modbus_enabled != 0U);

    char buf[40];
    snprintf(buf, sizeof(buf), "v%u · A 槽", (unsigned)info->fw_version);
    GuiTheme_SetLabelTextIfChanged(lbl_fw, buf);

    uint32_t sec = info->uptime_ms / 1000U;
    uint32_t days = sec / 86400U;
    uint32_t hrs = (sec % 86400U) / 3600U;
    uint32_t mins = (sec % 3600U) / 60U;
    uint32_t s = sec % 60U;
    snprintf(buf, sizeof(buf), "%lud %02lu:%02lu:%02lu",
             (unsigned long)days, (unsigned long)hrs,
             (unsigned long)mins, (unsigned long)s);
    GuiTheme_SetLabelTextIfChanged(lbl_uptime, buf);

    uint32_t kb10 = (info->free_heap_bytes * 10U) / 1024U;
    snprintf(buf, sizeof(buf), "%u%% / %lu.%lu KB",
             (unsigned)info->cpu_percent,
             (unsigned long)(kb10 / 10U), (unsigned long)(kb10 % 10U));
    GuiTheme_SetLabelTextIfChanged(lbl_cpu_heap, buf);

    snprintf(buf, sizeof(buf), "%lu · 错误 %lu",
             (unsigned long)info->modbus_frames,
             (unsigned long)info->modbus_errors);
    GuiTheme_SetLabelTextIfChanged(lbl_mb_stats, buf);

    SetPeripState(0, "温湿度", info->sensor_aht10);
    SetPeripState(1, "光照", info->sensor_bh1750);
    SetPeripState(2, "气压", info->sensor_bmp280);
    SetPeripState(3, "TVOC", info->sensor_ags10);
    SetPeripState(4, "存储", info->nor_ok);
    SetPeripState(5, "网络", info->eth_ok);
}

void GuiInfo_TickBlink(void)
{
    GuiTheme_BlinkStatusBar(&sb_info);
}
