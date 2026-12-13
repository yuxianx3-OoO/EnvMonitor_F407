#include "gui_settings.h"
#include "env_config.h"
#include <stdio.h>
#include <string.h>

static lv_obj_t *scr_set;
static GuiStatusBar sb_set;
static GuiSettingsCallbacks callbacks;
static AppConfig cur_cfg;
static AppDateTime cur_dt;
static uint8_t cur_net_status;

/* Dynamic value labels in settings list */
static lv_obj_t *val_thr;
static lv_obj_t *val_mb_addr;
static lv_obj_t *val_mb_baud;
static lv_obj_t *dot_wifi;
static lv_obj_t *val_wifi;
static lv_obj_t *val_log;
static lv_obj_t *val_scr;
static lv_obj_t *val_date;
static lv_obj_t *val_ota;

/* Active modal state */
static lv_obj_t *modal_mask;
static int32_t edit_val;
static lv_obj_t *edit_lbl_big;
static lv_obj_t *edit_slider;
static lv_obj_t *edit_roller;
static lv_obj_t *dt_rollers[5]; /* Y, M, D, H, Min */

static const uint32_t baud_table[5] = {4800U, 9600U, 19200U, 38400U, 115200U};
static const uint16_t scr_table[4] = {0U, 30U, 60U, 300U};
static const char *const log_names[4] = {"OFF", "ERROR", "WARN", "INFO"};

typedef enum
{
    ITEM_THR = 0,
    ITEM_MB_ADDR,
    ITEM_MB_BAUD,
    ITEM_WIFI,
    ITEM_LOG,
    ITEM_SCR,
    ITEM_TIME,
    ITEM_CALIB,
    ITEM_INFO,
    ITEM_OTA,
    ITEM_RESET,
    ITEM_REBOOT
} SettingItemId;

static const char *NetStatusText(uint8_t st, uint32_t *col)
{
    switch (st)
    {
    case 1U: *col = GUI_HEX_WARN;    return "连接中";
    case 2U: *col = GUI_HEX_HUM;     return "已连WiFi";
    case 3U: *col = GUI_HEX_GOOD;    return "已在线";
    case 4U: *col = GUI_HEX_ALARM;   return "重试中";
    default: *col = GUI_HEX_DIM;     return "未配置";
    }
}

void GuiSettings_CloseModal(void)
{
    if (modal_mask)
    {
        lv_obj_del(modal_mask);
        modal_mask = NULL;
    }
    edit_lbl_big = NULL;
    edit_slider = NULL;
    edit_roller = NULL;
    memset(dt_rollers, 0, sizeof(dt_rollers));
}

static void OnCancelModal(lv_event_t *e)
{
    (void)e;
    GuiSettings_CloseModal();
}

static lv_obj_t *BeginModal(lv_coord_t w, lv_coord_t h, const char *title, const char *subtitle)
{
    GuiSettings_CloseModal();

    modal_mask = lv_obj_create(lv_layer_top());
    lv_obj_add_style(modal_mask, &gui_style_modal_mask, 0);
    lv_obj_set_pos(modal_mask, 0, 0);
    lv_obj_set_size(modal_mask, 240, 320);
    lv_obj_clear_flag(modal_mask, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *box = lv_obj_create(modal_mask);
    lv_obj_add_style(box, &gui_style_modal_card, 0);
    lv_obj_set_size(box, w, h);
    lv_obj_center(box);
    lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *t = lv_label_create(box);
    lv_obj_set_style_text_font(t, &gui_font_cn_14, 0);
    lv_obj_set_style_text_color(t, lv_color_hex(GUI_HEX_TEXT), 0);
    lv_obj_set_pos(t, 14, 12);
    lv_label_set_text(t, title);

    if (subtitle)
    {
        lv_obj_t *s = lv_label_create(box);
        lv_obj_set_style_text_font(s, &gui_font_cn_12, 0);
        lv_obj_set_style_text_color(s, lv_color_hex(GUI_HEX_MUTED), 0);
        lv_obj_set_pos(s, 14, 31);
        lv_label_set_text(s, subtitle);
    }
    return box;
}

static void AddModalButtons(lv_obj_t *box, lv_coord_t w, lv_coord_t y,
                            const char *ok_text, bool danger, lv_event_cb_t on_ok)
{
    lv_coord_t bw = (w - 36) / 2;

    lv_obj_t *btn_c = lv_btn_create(box);
    lv_obj_add_style(btn_c, &gui_style_btn_secondary, 0);
    lv_obj_set_pos(btn_c, 14, y);
    lv_obj_set_size(btn_c, bw, 32);
    lv_obj_add_event_cb(btn_c, OnCancelModal, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lc = lv_label_create(btn_c);
    lv_label_set_text(lc, "取消");
    lv_obj_center(lc);

    lv_obj_t *btn_o = lv_btn_create(box);
    lv_obj_add_style(btn_o, danger ? &gui_style_btn_danger : &gui_style_btn_primary, 0);
    lv_obj_set_pos(btn_o, 22 + bw, y);
    lv_obj_set_size(btn_o, bw, 32);
    lv_obj_add_event_cb(btn_o, on_ok, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lo = lv_label_create(btn_o);
    lv_label_set_text(lo, ok_text);
    lv_obj_center(lo);
}

/* ---------- Modal 1: TVOC Threshold ---------- */
static void SyncThrDisplay(void)
{
    char buf[16];
    snprintf(buf, sizeof(buf), "%ld", (long)edit_val);
    if (edit_lbl_big) lv_label_set_text(edit_lbl_big, buf);
    if (edit_slider) lv_slider_set_value(edit_slider, edit_val, LV_ANIM_OFF);
}

static void OnThrStep(lv_event_t *e)
{
    int delta = (int)(intptr_t)lv_event_get_user_data(e);
    edit_val += delta;
    if (edit_val < (int32_t)SETTINGS_TVOC_MIN) edit_val = SETTINGS_TVOC_MIN;
    if (edit_val > (int32_t)SETTINGS_TVOC_MAX) edit_val = SETTINGS_TVOC_MAX;
    SyncThrDisplay();
}

static void OnThrSlider(lv_event_t *e)
{
    (void)e;
    int32_t v = lv_slider_get_value(edit_slider);
    v = ((v + 5) / 10) * 10;
    if (v < (int32_t)SETTINGS_TVOC_MIN) v = SETTINGS_TVOC_MIN;
    if (v > (int32_t)SETTINGS_TVOC_MAX) v = SETTINGS_TVOC_MAX;
    edit_val = v;
    SyncThrDisplay();
}

static void OnThrSave(lv_event_t *e)
{
    (void)e;
    CfgRequest req;
    memset(&req, 0, sizeof(req));
    req.op = CFG_OP_SAVE_CONFIG;
    req.config = cur_cfg;
    req.config.tvoc_threshold = (uint16_t)edit_val;
    GuiSettings_CloseModal();
    if (callbacks.on_submit) callbacks.on_submit(&req);
}

static void OpenThrModal(void)
{
    edit_val = cur_cfg.tvoc_threshold;
    lv_obj_t *box = BeginModal(214, 202, "TVOC 报警阈值", "超过此值报警且 LED 闪烁");

    edit_lbl_big = lv_label_create(box);
    lv_obj_set_style_text_font(edit_lbl_big, &gui_font_num_34, 0);
    lv_obj_set_style_text_color(edit_lbl_big, lv_color_hex(GUI_HEX_PRIMARY), 0);
    lv_obj_align(edit_lbl_big, LV_ALIGN_TOP_MID, -12, 52);

    lv_obj_t *u = lv_label_create(box);
    lv_obj_set_style_text_font(u, &gui_font_cn_12, 0);
    lv_obj_set_style_text_color(u, lv_color_hex(GUI_HEX_MUTED), 0);
    lv_label_set_text(u, "ppb");
    lv_obj_set_pos(u, 148, 74);

    lv_obj_t *btn_dec = lv_btn_create(box);
    lv_obj_add_style(btn_dec, &gui_style_btn_secondary, 0);
    lv_obj_set_pos(btn_dec, 12, 102);
    lv_obj_set_size(btn_dec, 32, 28);
    lv_obj_add_event_cb(btn_dec, OnThrStep, LV_EVENT_CLICKED, (void *)(intptr_t)-10);
    lv_obj_add_event_cb(btn_dec, OnThrStep, LV_EVENT_LONG_PRESSED_REPEAT, (void *)(intptr_t)-50);
    lv_obj_t *ld = lv_label_create(btn_dec);
    lv_label_set_text(ld, "−");
    lv_obj_center(ld);

    edit_slider = lv_slider_create(box);
    lv_obj_set_pos(edit_slider, 52, 113);
    lv_obj_set_size(edit_slider, 110, 6);
    lv_slider_set_range(edit_slider, SETTINGS_TVOC_MIN, SETTINGS_TVOC_MAX);
    lv_obj_set_style_bg_color(edit_slider, lv_color_hex(GUI_HEX_BORDER), LV_PART_MAIN);
    lv_obj_set_style_bg_color(edit_slider, lv_color_hex(GUI_HEX_PRIMARY), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(edit_slider, lv_color_hex(0xFFFFFFU), LV_PART_KNOB);
    lv_obj_set_style_border_color(edit_slider, lv_color_hex(GUI_HEX_PRIMARY), LV_PART_KNOB);
    lv_obj_set_style_border_width(edit_slider, 2, LV_PART_KNOB);
    lv_obj_set_style_pad_all(edit_slider, 4, LV_PART_KNOB);
    lv_obj_add_event_cb(edit_slider, OnThrSlider, LV_EVENT_VALUE_CHANGED, NULL);

    lv_obj_t *btn_inc = lv_btn_create(box);
    lv_obj_add_style(btn_inc, &gui_style_btn_secondary, 0);
    lv_obj_set_pos(btn_inc, 170, 102);
    lv_obj_set_size(btn_inc, 32, 28);
    lv_obj_add_event_cb(btn_inc, OnThrStep, LV_EVENT_CLICKED, (void *)(intptr_t)10);
    lv_obj_add_event_cb(btn_inc, OnThrStep, LV_EVENT_LONG_PRESSED_REPEAT, (void *)(intptr_t)50);
    lv_obj_t *li = lv_label_create(btn_inc);
    lv_label_set_text(li, "＋");
    lv_obj_center(li);

    lv_obj_t *hint = lv_label_create(box);
    lv_obj_set_style_text_font(hint, &gui_font_cn_12, 0);
    lv_obj_set_style_text_color(hint, lv_color_hex(GUI_HEX_DIM), 0);
    lv_label_set_text(hint, "范围 50 ~ 2000 · 步进 10");
    lv_obj_align(hint, LV_ALIGN_TOP_MID, 0, 136);

    AddModalButtons(box, 214, 158, "保存", false, OnThrSave);
    SyncThrDisplay();
}

/* ---------- Modal 2: Modbus Address ---------- */
static void SyncAddrDisplay(void)
{
    char buf[16];
    snprintf(buf, sizeof(buf), "%ld", (long)edit_val);
    if (edit_lbl_big) lv_label_set_text(edit_lbl_big, buf);
}

static void OnAddrStep(lv_event_t *e)
{
    int delta = (int)(intptr_t)lv_event_get_user_data(e);
    edit_val += delta;
    if (edit_val < 1) edit_val = 1;
    if (edit_val > 247) edit_val = 247;
    SyncAddrDisplay();
}

static void OnAddrSave(lv_event_t *e)
{
    (void)e;
    CfgRequest req;
    memset(&req, 0, sizeof(req));
    req.op = CFG_OP_SAVE_CONFIG;
    req.config = cur_cfg;
    req.config.modbus_address = (uint8_t)edit_val;
    GuiSettings_CloseModal();
    if (callbacks.on_submit) callbacks.on_submit(&req);
}

static void OpenAddrModal(void)
{
    edit_val = cur_cfg.modbus_address;
    lv_obj_t *box = BeginModal(214, 188, "Modbus 从站地址", "范围 1 ~ 247");

    edit_lbl_big = lv_label_create(box);
    lv_obj_set_style_text_font(edit_lbl_big, &gui_font_num_34, 0);
    lv_obj_set_style_text_color(edit_lbl_big, lv_color_hex(GUI_HEX_PRIMARY), 0);
    lv_obj_align(edit_lbl_big, LV_ALIGN_TOP_MID, 0, 52);

    static const int deltas[4] = {-10, -1, 1, 10};
    static const char *const tags[4] = {"-10", "-1", "+1", "+10"};
    for (unsigned i = 0; i < 4U; i++)
    {
        lv_obj_t *b = lv_btn_create(box);
        lv_obj_add_style(b, &gui_style_btn_secondary, 0);
        lv_obj_set_pos(b, (lv_coord_t)(12U + i * 48U), 100);
        lv_obj_set_size(b, 44, 30);
        lv_obj_add_event_cb(b, OnAddrStep, LV_EVENT_CLICKED, (void *)(intptr_t)deltas[i]);
        lv_obj_add_event_cb(b, OnAddrStep, LV_EVENT_LONG_PRESSED_REPEAT, (void *)(intptr_t)deltas[i]);
        lv_obj_t *l = lv_label_create(b);
        lv_obj_set_style_text_font(l, &gui_font_cn_12, 0);
        lv_label_set_text(l, tags[i]);
        lv_obj_center(l);
    }

    AddModalButtons(box, 214, 144, "保存", false, OnAddrSave);
    SyncAddrDisplay();
}

/* ---------- Modal 3/4/5: Roller Picker (Baud / Log / Screen Timeout) ---------- */
static SettingItemId roller_item;

static void OnRollerSave(lv_event_t *e)
{
    (void)e;
    if (!edit_roller) return;
    uint16_t sel = lv_roller_get_selected(edit_roller);
    CfgRequest req;
    memset(&req, 0, sizeof(req));
    req.op = CFG_OP_SAVE_CONFIG;
    req.config = cur_cfg;

    if (roller_item == ITEM_MB_BAUD && sel < 5U)
        req.config.modbus_baud = baud_table[sel];
    else if (roller_item == ITEM_LOG && sel < 4U)
        req.config.log_level = (uint8_t)sel;
    else if (roller_item == ITEM_SCR && sel < 4U)
        req.config.screen_timeout_s = scr_table[sel];

    GuiSettings_CloseModal();
    if (callbacks.on_submit) callbacks.on_submit(&req);
}

static void OpenRollerModal(SettingItemId item, const char *title, const char *opts, uint16_t cur_idx)
{
    roller_item = item;
    lv_obj_t *box = BeginModal(210, 204, title, NULL);

    edit_roller = lv_roller_create(box);
    lv_roller_set_options(edit_roller, opts, LV_ROLLER_MODE_NORMAL);
    lv_roller_set_visible_row_count(edit_roller, 3);
    lv_roller_set_selected(edit_roller, cur_idx, LV_ANIM_OFF);
    lv_obj_set_pos(edit_roller, 20, 42);
    lv_obj_set_size(edit_roller, 170, 104);
    lv_obj_set_style_text_font(edit_roller, &gui_font_cn_14, 0);
    lv_obj_set_style_bg_color(edit_roller, lv_color_hex(GUI_HEX_GOOD_BG), LV_PART_SELECTED);
    lv_obj_set_style_text_color(edit_roller, lv_color_hex(GUI_HEX_PRIMARY), LV_PART_SELECTED);
    lv_obj_set_style_border_color(edit_roller, lv_color_hex(GUI_HEX_BORDER), LV_PART_MAIN);

    AddModalButtons(box, 210, 158, "保存", false, OnRollerSave);
}

/* ---------- Modal 6: Date & Time ---------- */
static void OnDateTimeSave(lv_event_t *e)
{
    (void)e;
    CfgRequest req;
    memset(&req, 0, sizeof(req));
    req.op = CFG_OP_SET_DATETIME;
    req.dt.year   = (uint16_t)(2024U + lv_roller_get_selected(dt_rollers[0]));
    req.dt.month  = (uint8_t)(1U + lv_roller_get_selected(dt_rollers[1]));
    req.dt.day    = (uint8_t)(1U + lv_roller_get_selected(dt_rollers[2]));
    req.dt.hour   = (uint8_t)lv_roller_get_selected(dt_rollers[3]);
    req.dt.minute = (uint8_t)lv_roller_get_selected(dt_rollers[4]);
    GuiSettings_CloseModal();
    if (callbacks.on_submit) callbacks.on_submit(&req);
}

static lv_obj_t *MakeSmallRoller(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w,
                                 const char *opts, uint16_t sel)
{
    lv_obj_t *r = lv_roller_create(parent);
    lv_roller_set_options(r, opts, LV_ROLLER_MODE_NORMAL);
    lv_roller_set_visible_row_count(r, 3);
    lv_roller_set_selected(r, sel, LV_ANIM_OFF);
    lv_obj_set_pos(r, x, y);
    lv_obj_set_size(r, w, 66);
    lv_obj_set_style_text_font(r, &gui_font_cn_12, 0);
    lv_obj_set_style_bg_color(r, lv_color_hex(GUI_HEX_GOOD_BG), LV_PART_SELECTED);
    lv_obj_set_style_text_color(r, lv_color_hex(GUI_HEX_PRIMARY), LV_PART_SELECTED);
    lv_obj_set_style_border_color(r, lv_color_hex(GUI_HEX_BORDER), LV_PART_MAIN);
    lv_obj_set_style_pad_all(r, 2, 0);
    return r;
}

static void OpenDateTimeModal(void)
{
    lv_obj_t *box = BeginModal(220, 232, "设置日期时间", NULL);

    static const char *years = "2024\n2025\n2026\n2027\n2028\n2029\n2030";
    static const char *months = "01\n02\n03\n04\n05\n06\n07\n08\n09\n10\n11\n12";
    static const char *days =
        "01\n02\n03\n04\n05\n06\n07\n08\n09\n10\n11\n12\n13\n14\n15\n"
        "16\n17\n18\n19\n20\n21\n22\n23\n24\n25\n26\n27\n28\n29\n30\n31";
    static const char *hours =
        "00\n01\n02\n03\n04\n05\n06\n07\n08\n09\n10\n11\n"
        "12\n13\n14\n15\n16\n17\n18\n19\n20\n21\n22\n23";
    static const char *mins =
        "00\n01\n02\n03\n04\n05\n06\n07\n08\n09\n10\n11\n12\n13\n14\n"
        "15\n16\n17\n18\n19\n20\n21\n22\n23\n24\n25\n26\n27\n28\n29\n"
        "30\n31\n32\n33\n34\n35\n36\n37\n38\n39\n40\n41\n42\n43\n44\n"
        "45\n46\n47\n48\n49\n50\n51\n52\n53\n54\n55\n56\n57\n58\n59";

    uint16_t yi = (cur_dt.year >= 2024U && cur_dt.year <= 2030U) ? (uint16_t)(cur_dt.year - 2024U) : 2U;
    uint16_t mi = (cur_dt.month >= 1U && cur_dt.month <= 12U) ? (uint16_t)(cur_dt.month - 1U) : 0U;
    uint16_t di = (cur_dt.day >= 1U && cur_dt.day <= 31U) ? (uint16_t)(cur_dt.day - 1U) : 0U;
    uint16_t hi = (cur_dt.hour <= 23U) ? cur_dt.hour : 0U;
    uint16_t ni = (cur_dt.minute <= 59U) ? cur_dt.minute : 0U;

    dt_rollers[0] = MakeSmallRoller(box, 12,  38, 72, years,  yi);
    dt_rollers[1] = MakeSmallRoller(box, 92,  38, 54, months, mi);
    dt_rollers[2] = MakeSmallRoller(box, 154, 38, 54, days,   di);

    dt_rollers[3] = MakeSmallRoller(box, 36,  112, 62, hours, hi);
    lv_obj_t *colon = lv_label_create(box);
    lv_obj_set_style_text_font(colon, &gui_font_cn_16, 0);
    lv_label_set_text(colon, ":");
    lv_obj_set_pos(colon, 106, 134);
    dt_rollers[4] = MakeSmallRoller(box, 122, 112, 62, mins,  ni);

    AddModalButtons(box, 220, 188, "保存", false, OnDateTimeSave);
}

/* ---------- Modal 7: WiFi / MQTT Status ---------- */
static void OpenWifiModal(void)
{
    lv_obj_t *box = BeginModal(214, 196, "WiFi / MQTT 状态", NULL);
    uint32_t col;
    const char *st = NetStatusText(cur_net_status, &col);

    char info_txt[160];
    snprintf(info_txt, sizeof(info_txt),
             "当前状态：%s\n设备编号：%s\nMQTT：%s:%u\nHTTP：%s:%u",
             st,
             ENV_DEVICE_ID,
             ENV_MQTT_HOST[0] ? ENV_MQTT_HOST : "未配置", (unsigned)ENV_MQTT_PORT,
             ENV_HTTP_HOST[0] ? ENV_HTTP_HOST : "未配置", (unsigned)ENV_HTTP_PORT);

    lv_obj_t *lbl = lv_label_create(box);
    lv_obj_set_style_text_font(lbl, &gui_font_cn_12, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(GUI_HEX_MUTED), 0);
    lv_obj_set_style_text_line_space(lbl, 6, 0);
    lv_obj_set_pos(lbl, 14, 42);
    lv_obj_set_width(lbl, 186);
    lv_label_set_text(lbl, info_txt);

    lv_obj_t *btn_ok = lv_btn_create(box);
    lv_obj_add_style(btn_ok, &gui_style_btn_primary, 0);
    lv_obj_set_pos(btn_ok, 14, 152);
    lv_obj_set_size(btn_ok, 186, 32);
    lv_obj_add_event_cb(btn_ok, OnCancelModal, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lo = lv_label_create(btn_ok);
    lv_label_set_text(lo, "确定");
    lv_obj_center(lo);
}

/* ---------- Modal 8: Confirm Action (OTA / Reset / Reboot) ---------- */
static CfgOpType pending_confirm_op;

static void OnConfirmAction(lv_event_t *e)
{
    (void)e;
    CfgRequest req;
    memset(&req, 0, sizeof(req));
    req.op = pending_confirm_op;
    GuiSettings_CloseModal();
    if (callbacks.on_submit) callbacks.on_submit(&req);
}

static void OpenConfirmModal(const char *title, const char *msg, bool danger, CfgOpType op)
{
    pending_confirm_op = op;
    lv_obj_t *box = BeginModal(212, 154, title, NULL);

    lv_obj_t *lbl = lv_label_create(box);
    lv_obj_set_style_text_font(lbl, &gui_font_cn_12, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(GUI_HEX_MUTED), 0);
    lv_obj_set_pos(lbl, 14, 44);
    lv_obj_set_width(lbl, 184);
    lv_label_set_text(lbl, msg);

    AddModalButtons(box, 212, 110, "确定", danger, OnConfirmAction);
}

/* ---------- List Row Dispatcher ---------- */
static void OnItemClicked(lv_event_t *e)
{
    SettingItemId id = (SettingItemId)(uintptr_t)lv_event_get_user_data(e);
    switch (id)
    {
    case ITEM_THR:
        OpenThrModal();
        break;
    case ITEM_MB_ADDR:
        OpenAddrModal();
        break;
    case ITEM_MB_BAUD:
    {
        uint16_t sel = 1U;
        for (uint16_t i = 0; i < 5U; i++)
            if (baud_table[i] == cur_cfg.modbus_baud) sel = i;
        OpenRollerModal(ITEM_MB_BAUD, "Modbus 波特率", "4800\n9600\n19200\n38400\n115200", sel);
        break;
    }
    case ITEM_WIFI:
        OpenWifiModal();
        break;
    case ITEM_LOG:
        OpenRollerModal(ITEM_LOG, "日志输出等级", "OFF\nERROR\nWARN\nINFO", cur_cfg.log_level);
        break;
    case ITEM_SCR:
    {
        uint16_t sel = 2U;
        for (uint16_t i = 0; i < 4U; i++)
            if (scr_table[i] == cur_cfg.screen_timeout_s) sel = i;
        OpenRollerModal(ITEM_SCR, "自动息屏时间", "永不息屏\n30 秒\n60 秒\n300 秒", sel);
        break;
    }
    case ITEM_TIME:
        OpenDateTimeModal();
        break;
    case ITEM_CALIB:
        if (callbacks.on_open_calib) callbacks.on_open_calib();
        break;
    case ITEM_INFO:
        if (callbacks.on_open_info) callbacks.on_open_info();
        break;
    case ITEM_OTA:
        OpenConfirmModal("固件升级", "确定开始检查并下载新固件？", false, CFG_OP_REQUEST_OTA);
        break;
    case ITEM_RESET:
        OpenConfirmModal("恢复默认", "确定将所有配置恢复为默认值？", true, CFG_OP_RESET_DEFAULTS);
        break;
    case ITEM_REBOOT:
        OpenConfirmModal("重启设备", "确定立即重启系统？", true, CFG_OP_REBOOT);
        break;
    default:
        break;
    }
}

static lv_obj_t *CreateSection(lv_obj_t *scroll, const char *title)
{
    lv_obj_t *sec = lv_label_create(scroll);
    lv_obj_set_style_text_font(sec, &gui_font_cn_12, 0);
    lv_obj_set_style_text_color(sec, lv_color_hex(GUI_HEX_DIM), 0);
    lv_obj_set_style_pad_top(sec, 6, 0);
    lv_obj_set_style_pad_left(sec, 4, 0);
    lv_label_set_text(sec, title);

    lv_obj_t *grp = lv_obj_create(scroll);
    lv_obj_add_style(grp, &gui_style_card, 0);
    lv_obj_set_width(grp, 224);
    lv_obj_set_height(grp, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(grp, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(grp, 0, 0);
    lv_obj_clear_flag(grp, LV_OBJ_FLAG_SCROLLABLE);
    return grp;
}

static lv_obj_t *AddRow(lv_obj_t *grp, const char *label, SettingItemId id,
                        bool divider, uint32_t val_col, lv_obj_t **out_dot)
{
    lv_obj_t *row = lv_btn_create(grp);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, 222, 34);
    lv_obj_set_style_bg_color(row, lv_color_hex(GUI_HEX_GOOD_BG), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, LV_STATE_PRESSED);
    if (divider)
    {
        lv_obj_set_style_border_color(row, lv_color_hex(GUI_HEX_BORDER), 0);
        lv_obj_set_style_border_width(row, 1, 0);
        lv_obj_set_style_border_side(row, LV_BORDER_SIDE_BOTTOM, 0);
    }
    lv_obj_add_event_cb(row, OnItemClicked, LV_EVENT_CLICKED, (void *)(uintptr_t)id);

    lv_obj_t *k = lv_label_create(row);
    lv_obj_set_style_text_font(k, &gui_font_cn_12, 0);
    lv_obj_set_style_text_color(k, lv_color_hex(GUI_HEX_TEXT), 0);
    lv_label_set_text(k, label);
    lv_obj_align(k, LV_ALIGN_LEFT_MID, 10, 0);

    lv_obj_t *chev = lv_label_create(row);
    lv_obj_set_style_text_font(chev, &gui_font_cn_14, 0);
    lv_obj_set_style_text_color(chev, lv_color_hex(GUI_HEX_DIM), 0);
    lv_label_set_text(chev, LV_SYMBOL_RIGHT);
    lv_obj_align(chev, LV_ALIGN_RIGHT_MID, -8, 0);

    lv_obj_t *v = lv_label_create(row);
    lv_obj_set_style_text_font(v, &gui_font_cn_12, 0);
    lv_obj_set_style_text_color(v, lv_color_hex(val_col), 0);
    lv_label_set_text(v, "");
    lv_obj_align(v, LV_ALIGN_RIGHT_MID, -22, 0);

    if (out_dot)
    {
        lv_obj_t *dot = lv_obj_create(row);
        lv_obj_remove_style_all(dot);
        lv_obj_set_size(dot, 6, 6);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(dot, lv_color_hex(GUI_HEX_DIM), 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        lv_obj_align(dot, LV_ALIGN_RIGHT_MID, -74, 0);
        *out_dot = dot;
    }

    return v;
}

lv_obj_t *GuiSettings_Create(const GuiSettingsCallbacks *cbs)
{
    if (cbs) callbacks = *cbs;

    scr_set = lv_obj_create(NULL);
    lv_obj_add_style(scr_set, &gui_style_screen, 0);
    lv_obj_clear_flag(scr_set, LV_OBJ_FLAG_SCROLLABLE);

    GuiTheme_CreateStatusBar(scr_set, &sb_set);

    lv_obj_t *hdr = lv_label_create(scr_set);
    lv_obj_set_style_text_font(hdr, &gui_font_cn_16, 0);
    lv_obj_set_style_text_color(hdr, lv_color_hex(GUI_HEX_TEXT), 0);
    lv_obj_set_pos(hdr, 12, 26);
    lv_label_set_text(hdr, "设置");

    /* Scrollable container */
    lv_obj_t *scroll = lv_obj_create(scr_set);
    lv_obj_remove_style_all(scroll);
    lv_obj_set_pos(scroll, 8, 50);
    lv_obj_set_size(scroll, 224, 228);
    lv_obj_set_flex_flow(scroll, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(scroll, 4, 0);
    lv_obj_set_style_pad_bottom(scroll, 10, 0);
    lv_obj_set_scroll_dir(scroll, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(scroll, LV_SCROLLBAR_MODE_AUTO);

    lv_obj_t *g_alarm = CreateSection(scroll, "报警");
    val_thr = AddRow(g_alarm, "TVOC 报警阈值", ITEM_THR, false, GUI_HEX_PRIMARY, NULL);

    lv_obj_t *g_comm = CreateSection(scroll, "通信");
    val_mb_addr = AddRow(g_comm, "Modbus 地址", ITEM_MB_ADDR, true, GUI_HEX_MUTED, NULL);
    val_mb_baud = AddRow(g_comm, "Modbus 波特率", ITEM_MB_BAUD, true, GUI_HEX_MUTED, NULL);
    val_wifi    = AddRow(g_comm, "WiFi / MQTT", ITEM_WIFI, false, GUI_HEX_MUTED, &dot_wifi);

    lv_obj_t *g_sys = CreateSection(scroll, "系统");
    val_log  = AddRow(g_sys, "日志等级", ITEM_LOG, true, GUI_HEX_MUTED, NULL);
    val_scr  = AddRow(g_sys, "自动息屏", ITEM_SCR, true, GUI_HEX_MUTED, NULL);
    val_date = AddRow(g_sys, "日期时间", ITEM_TIME, true, GUI_HEX_MUTED, NULL);
    (void)AddRow(g_sys, "触摸校准", ITEM_CALIB, true, GUI_HEX_MUTED, NULL);
    (void)AddRow(g_sys, "设备信息", ITEM_INFO, false, GUI_HEX_MUTED, NULL);

    lv_obj_t *g_maint = CreateSection(scroll, "维护");
    val_ota = AddRow(g_maint, "固件升级", ITEM_OTA, true, GUI_HEX_MUTED, NULL);
    (void)AddRow(g_maint, "恢复默认", ITEM_RESET, true, GUI_HEX_ALARM, NULL);
    (void)AddRow(g_maint, "重启设备", ITEM_REBOOT, false, GUI_HEX_ALARM, NULL);

    GuiTheme_CreateNavBar(scr_set, GUI_PAGE_SETTINGS, callbacks.on_nav);
    return scr_set;
}

void GuiSettings_ClearRefs(void)
{
    GuiSettings_CloseModal();
    scr_set = NULL;
    memset(&sb_set, 0, sizeof(sb_set));
    val_thr = val_mb_addr = val_mb_baud = dot_wifi = val_wifi = NULL;
    val_log = val_scr = val_date = val_ota = NULL;
}

void GuiSettings_Update(const AppConfig *cfg, const AppDateTime *dt, uint32_t voltage_mv,
                        bool alarm, uint8_t net_status, bool modbus_on, uint8_t fw_ver)
{
    if (!scr_set || !cfg) return;
    cur_cfg = *cfg;
    if (dt) cur_dt = *dt;
    cur_net_status = net_status;

    GuiTheme_UpdateStatusBar(&sb_set, dt, voltage_mv, alarm, net_status, modbus_on);

    char buf[32];
    snprintf(buf, sizeof(buf), "%u ppb", (unsigned)cfg->tvoc_threshold);
    GuiTheme_SetLabelTextIfChanged(val_thr, buf);

    snprintf(buf, sizeof(buf), "%u", (unsigned)cfg->modbus_address);
    GuiTheme_SetLabelTextIfChanged(val_mb_addr, buf);

    snprintf(buf, sizeof(buf), "%lu", (unsigned long)cfg->modbus_baud);
    GuiTheme_SetLabelTextIfChanged(val_mb_baud, buf);

    uint32_t wcol;
    const char *wtxt = NetStatusText(net_status, &wcol);
    lv_obj_set_style_bg_color(dot_wifi, lv_color_hex(wcol), 0);
    GuiTheme_SetLabelTextIfChanged(val_wifi, wtxt);

    uint8_t lv = cfg->log_level < 4U ? cfg->log_level : 3U;
    GuiTheme_SetLabelTextIfChanged(val_log, log_names[lv]);

    if (cfg->screen_timeout_s == 0U)
        GuiTheme_SetLabelTextIfChanged(val_scr, "关闭");
    else
    {
        snprintf(buf, sizeof(buf), "%u 秒", (unsigned)cfg->screen_timeout_s);
        GuiTheme_SetLabelTextIfChanged(val_scr, buf);
    }

    if (dt)
    {
        snprintf(buf, sizeof(buf), "%04u-%02u-%02u",
                 (unsigned)dt->year, (unsigned)dt->month, (unsigned)dt->day);
        GuiTheme_SetLabelTextIfChanged(val_date, buf);
    }

    snprintf(buf, sizeof(buf), "v%u", (unsigned)fw_ver);
    GuiTheme_SetLabelTextIfChanged(val_ota, buf);
}

void GuiSettings_TickBlink(void)
{
    GuiTheme_BlinkStatusBar(&sb_set);
}
