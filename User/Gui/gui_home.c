#include "gui_home.h"
#include <stdio.h>
#include <string.h>

static lv_obj_t *scr_home;
static GuiStatusBar sb_home;

static lv_obj_t *card_tvoc;
static lv_obj_t *arc_tvoc;
static lv_obj_t *lbl_tvoc_val;
static lv_obj_t *badge_tvoc;
static lv_obj_t *lbl_tvoc_badge;
static lv_obj_t *lbl_tvoc_thr;
static lv_obj_t *bar_tvoc;

static lv_obj_t *lbl_temp_val;
static lv_obj_t *lbl_temp_range;
static lv_obj_t *lbl_hum_val;
static lv_obj_t *lbl_hum_sub;
static lv_obj_t *lbl_lx_val;
static lv_obj_t *lbl_pa_val;

static bool have_temp_minmax;
static int32_t temp_min_x10;
static int32_t temp_max_x10;
static uint8_t last_tvoc_level = 0xFFU;

static void CreateAccentCard(lv_obj_t *parent, lv_coord_t x, lv_coord_t y,
                             const char *title, uint32_t accent_hex,
                             const char *unit, lv_obj_t **out_val, lv_obj_t **out_sub)
{
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_add_style(card, &gui_style_card, 0);
    lv_obj_set_pos(card, x, y);
    lv_obj_set_size(card, 108, 74);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *bar = lv_obj_create(card);
    lv_obj_remove_style_all(bar);
    lv_obj_set_pos(bar, 0, 10);
    lv_obj_set_size(bar, 3, 18);
    lv_obj_set_style_bg_color(bar, lv_color_hex(accent_hex), 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(bar, 2, 0);

    lv_obj_t *lbl_t = lv_label_create(card);
    lv_obj_set_style_text_font(lbl_t, &gui_font_cn_12, 0);
    lv_obj_set_style_text_color(lbl_t, lv_color_hex(GUI_HEX_MUTED), 0);
    lv_obj_set_pos(lbl_t, 10, 8);
    lv_label_set_text(lbl_t, title);

    lv_obj_t *val = lv_label_create(card);
    lv_obj_set_style_text_font(val, &gui_font_num_22, 0);
    lv_obj_set_style_text_color(val, lv_color_hex(GUI_HEX_TEXT), 0);
    lv_obj_set_pos(val, 10, 27);
    lv_label_set_text(val, "--.-");

    lv_obj_t *u = lv_label_create(card);
    lv_obj_set_style_text_font(u, &gui_font_cn_12, 0);
    lv_obj_set_style_text_color(u, lv_color_hex(GUI_HEX_MUTED), 0);
    lv_label_set_text(u, unit);
    lv_obj_align(u, LV_ALIGN_TOP_RIGHT, -8, 35);

    lv_obj_t *sub = lv_label_create(card);
    lv_obj_set_style_text_font(sub, &gui_font_cn_12, 0);
    lv_obj_set_style_text_color(sub, lv_color_hex(GUI_HEX_DIM), 0);
    lv_obj_set_pos(sub, 10, 54);
    lv_label_set_text(sub, "--");

    *out_val = val;
    *out_sub = sub;
}

static void CreateSmallCard(lv_obj_t *parent, lv_coord_t x, lv_coord_t y,
                            const char *title, uint32_t dot_hex,
                            const char *unit, lv_obj_t **out_val)
{
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_add_style(card, &gui_style_card, 0);
    lv_obj_set_pos(card, x, y);
    lv_obj_set_size(card, 108, 50);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *dot = lv_obj_create(card);
    lv_obj_remove_style_all(dot);
    lv_obj_set_pos(dot, 10, 10);
    lv_obj_set_size(dot, 6, 6);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(dot, lv_color_hex(dot_hex), 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);

    lv_obj_t *lbl_t = lv_label_create(card);
    lv_obj_set_style_text_font(lbl_t, &gui_font_cn_12, 0);
    lv_obj_set_style_text_color(lbl_t, lv_color_hex(GUI_HEX_MUTED), 0);
    lv_obj_set_pos(lbl_t, 20, 6);
    lv_label_set_text(lbl_t, title);

    lv_obj_t *val = lv_label_create(card);
    lv_obj_set_style_text_font(val, &gui_font_num_22, 0);
    lv_obj_set_style_text_color(val, lv_color_hex(GUI_HEX_TEXT), 0);
    lv_obj_set_pos(val, 10, 22);
    lv_label_set_text(val, "--");

    lv_obj_t *u = lv_label_create(card);
    lv_obj_set_style_text_font(u, &gui_font_cn_12, 0);
    lv_obj_set_style_text_color(u, lv_color_hex(GUI_HEX_MUTED), 0);
    lv_label_set_text(u, unit);
    lv_obj_align(u, LV_ALIGN_BOTTOM_RIGHT, -8, -6);

    *out_val = val;
}

lv_obj_t *GuiHome_Create(lv_event_cb_t on_nav)
{
    scr_home = lv_obj_create(NULL);
    lv_obj_add_style(scr_home, &gui_style_screen, 0);
    lv_obj_clear_flag(scr_home, LV_OBJ_FLAG_SCROLLABLE);

    GuiTheme_CreateStatusBar(scr_home, &sb_home);

    /* TVOC Hero Card */
    card_tvoc = lv_obj_create(scr_home);
    lv_obj_add_style(card_tvoc, &gui_style_card, 0);
    lv_obj_set_pos(card_tvoc, 8, 28);
    lv_obj_set_size(card_tvoc, 224, 108);
    lv_obj_clear_flag(card_tvoc, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(card_tvoc, lv_color_hex(GUI_HEX_GOOD_BG), 0);
    lv_obj_set_style_bg_grad_color(card_tvoc, lv_color_hex(GUI_HEX_CARD), 0);
    lv_obj_set_style_bg_grad_dir(card_tvoc, LV_GRAD_DIR_HOR, 0);
    lv_obj_set_style_bg_main_stop(card_tvoc, 0, 0);
    lv_obj_set_style_bg_grad_stop(card_tvoc, 175, 0);

    arc_tvoc = lv_arc_create(card_tvoc);
    lv_obj_set_pos(arc_tvoc, 8, 8);
    lv_obj_set_size(arc_tvoc, 92, 92);
    lv_arc_set_rotation(arc_tvoc, 135);
    lv_arc_set_bg_angles(arc_tvoc, 0, 270);
    lv_arc_set_range(arc_tvoc, 0, 800);
    lv_arc_set_value(arc_tvoc, 0);
    lv_obj_remove_style(arc_tvoc, NULL, LV_PART_KNOB);
    lv_obj_clear_flag(arc_tvoc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(arc_tvoc, 8, LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc_tvoc, 8, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(arc_tvoc, lv_color_hex(GUI_HEX_BORDER), LV_PART_MAIN);
    lv_obj_set_style_arc_color(arc_tvoc, lv_color_hex(GUI_HEX_GOOD), LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(arc_tvoc, true, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(arc_tvoc, true, LV_PART_INDICATOR);

    lbl_tvoc_val = lv_label_create(arc_tvoc);
    lv_obj_set_style_text_font(lbl_tvoc_val, &gui_font_num_34, 0);
    lv_obj_set_style_text_color(lbl_tvoc_val, lv_color_hex(GUI_HEX_TEXT), 0);
    lv_label_set_text(lbl_tvoc_val, "---");
    lv_obj_align(lbl_tvoc_val, LV_ALIGN_CENTER, 0, -4);

    lv_obj_t *lbl_ppb = lv_label_create(arc_tvoc);
    lv_obj_set_style_text_font(lbl_ppb, &gui_font_cn_12, 0);
    lv_obj_set_style_text_color(lbl_ppb, lv_color_hex(GUI_HEX_MUTED), 0);
    lv_label_set_text(lbl_ppb, "ppb");
    lv_obj_align(lbl_ppb, LV_ALIGN_CENTER, 0, 20);

    lv_obj_t *lbl_aq = lv_label_create(card_tvoc);
    lv_obj_set_style_text_font(lbl_aq, &gui_font_cn_12, 0);
    lv_obj_set_style_text_color(lbl_aq, lv_color_hex(GUI_HEX_MUTED), 0);
    lv_obj_set_pos(lbl_aq, 108, 10);
    lv_label_set_text(lbl_aq, "空气质量 · TVOC");

    badge_tvoc = lv_obj_create(card_tvoc);
    lv_obj_remove_style_all(badge_tvoc);
    lv_obj_set_pos(badge_tvoc, 108, 29);
    lv_obj_set_size(badge_tvoc, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_radius(badge_tvoc, 8, 0);
    lv_obj_set_style_pad_hor(badge_tvoc, 10, 0);
    lv_obj_set_style_pad_ver(badge_tvoc, 2, 0);
    lv_obj_set_style_bg_color(badge_tvoc, lv_color_hex(GUI_HEX_WARN_BG), 0);
    lv_obj_set_style_bg_opa(badge_tvoc, LV_OPA_COVER, 0);

    lbl_tvoc_badge = lv_label_create(badge_tvoc);
    lv_obj_set_style_text_font(lbl_tvoc_badge, &gui_font_cn_14, 0);
    lv_obj_set_style_text_color(lbl_tvoc_badge, lv_color_hex(GUI_HEX_WARN), 0);
    lv_label_set_text(lbl_tvoc_badge, "预热中");

    lv_obj_t *lbl_th_k = lv_label_create(card_tvoc);
    lv_obj_set_style_text_font(lbl_th_k, &gui_font_cn_12, 0);
    lv_obj_set_style_text_color(lbl_th_k, lv_color_hex(GUI_HEX_MUTED), 0);
    lv_obj_set_pos(lbl_th_k, 108, 57);
    lv_label_set_text(lbl_th_k, "报警阈值");

    lbl_tvoc_thr = lv_label_create(card_tvoc);
    lv_obj_set_style_text_font(lbl_tvoc_thr, &gui_font_cn_12, 0);
    lv_obj_set_style_text_color(lbl_tvoc_thr, lv_color_hex(GUI_HEX_TEXT), 0);
    lv_obj_align(lbl_tvoc_thr, LV_ALIGN_TOP_RIGHT, -10, 57);
    lv_label_set_text(lbl_tvoc_thr, "500 ppb");

    bar_tvoc = lv_bar_create(card_tvoc);
    lv_obj_set_pos(bar_tvoc, 108, 76);
    lv_obj_set_size(bar_tvoc, 106, 5);
    lv_bar_set_range(bar_tvoc, 0, 100);
    lv_bar_set_value(bar_tvoc, 0, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(bar_tvoc, lv_color_hex(GUI_HEX_BORDER), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(bar_tvoc, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(bar_tvoc, 3, LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar_tvoc, lv_color_hex(GUI_HEX_GOOD), LV_PART_INDICATOR);
    lv_obj_set_style_radius(bar_tvoc, 3, LV_PART_INDICATOR);

    lv_obj_t *lbl_hint = lv_label_create(card_tvoc);
    lv_obj_set_style_text_font(lbl_hint, &gui_font_cn_12, 0);
    lv_obj_set_style_text_color(lbl_hint, lv_color_hex(GUI_HEX_DIM), 0);
    lv_obj_set_pos(lbl_hint, 108, 86);
    lv_label_set_text(lbl_hint, "相对值 · 2.5s");

    /* Temperature & Humidity Big Cards */
    CreateAccentCard(scr_home, 8, 142, "温度", GUI_HEX_TEMP, "°C", &lbl_temp_val, &lbl_temp_range);
    CreateAccentCard(scr_home, 124, 142, "相对湿度", GUI_HEX_HUM, "%RH", &lbl_hum_val, &lbl_hum_sub);

    /* Light & Pressure Small Cards */
    CreateSmallCard(scr_home, 8, 222, "光照", GUI_HEX_LIGHT, "lx", &lbl_lx_val);
    CreateSmallCard(scr_home, 124, 222, "气压", GUI_HEX_PRESS, "hPa", &lbl_pa_val);

    GuiTheme_CreateNavBar(scr_home, GUI_PAGE_HOME, on_nav);
    last_tvoc_level = 0xFFU;
    return scr_home;
}

void GuiHome_ClearRefs(void)
{
    scr_home = NULL;
    memset(&sb_home, 0, sizeof(sb_home));
    card_tvoc = arc_tvoc = lbl_tvoc_val = badge_tvoc = lbl_tvoc_badge = NULL;
    lbl_tvoc_thr = bar_tvoc = lbl_temp_val = lbl_temp_range = NULL;
    lbl_hum_val = lbl_hum_sub = lbl_lx_val = lbl_pa_val = NULL;
    last_tvoc_level = 0xFFU;
}

void GuiHome_OnSensorSample(const EnvSample *sample)
{
    if (!sample) return;
    if (sample->valid & 1U)
    {
        if (!have_temp_minmax)
        {
            temp_min_x10 = temp_max_x10 = sample->temperature;
            have_temp_minmax = true;
        }
        else
        {
            if (sample->temperature < temp_min_x10) temp_min_x10 = sample->temperature;
            if (sample->temperature > temp_max_x10) temp_max_x10 = sample->temperature;
        }
    }
}

void GuiHome_Update(const EnvSample *sample, bool have_sample, uint16_t tvoc_threshold,
                    const AppDateTime *dt, uint8_t net_status, bool modbus_on)
{
    if (!scr_home) return;

    char buf[32];
    if (tvoc_threshold < 50U) tvoc_threshold = 50U;

    bool tvoc_valid = have_sample && ((sample->valid & 8U) != 0U);
    bool alarm = tvoc_valid && (sample->tvoc > tvoc_threshold);

    GuiTheme_UpdateStatusBar(&sb_home, dt, have_sample ? sample->voltage : 0U,
                             alarm, net_status, modbus_on);

    snprintf(buf, sizeof(buf), "%u ppb", (unsigned)tvoc_threshold);
    GuiTheme_SetLabelTextIfChanged(lbl_tvoc_thr, buf);

    /* TVOC hero card */
    uint8_t lvl = 4U; /* 0=优(<100), 1=良(100~300), 2=偏高(300~thr), 3=超标(>thr), 4=预热/离线 */
    if (tvoc_valid)
    {
        snprintf(buf, sizeof(buf), "%lu", (unsigned long)sample->tvoc);
        GuiTheme_SetLabelTextIfChanged(lbl_tvoc_val, buf);

        int32_t max_arc = (int32_t)tvoc_threshold * 16 / 10;
        if (max_arc < 100) max_arc = 100;
        lv_arc_set_range(arc_tvoc, 0, max_arc);
        int32_t clamped = (sample->tvoc > (uint32_t)max_arc) ? max_arc : (int32_t)sample->tvoc;
        lv_arc_set_value(arc_tvoc, clamped);

        uint32_t pct = (sample->tvoc * 100U) / tvoc_threshold;
        if (pct > 100U) pct = 100U;
        lv_bar_set_value(bar_tvoc, (int32_t)pct, LV_ANIM_OFF);

        uint32_t hi_warn = (tvoc_threshold > 300U) ? 300U : ((uint32_t)tvoc_threshold * 6U / 10U);
        uint32_t good_lim = (hi_warn > 100U) ? 100U : (hi_warn / 2U);
        if (sample->tvoc > tvoc_threshold) lvl = 3U;
        else if (sample->tvoc > hi_warn) lvl = 2U;
        else if (sample->tvoc >= good_lim) lvl = 1U;
        else lvl = 0U;
    }
    else
    {
        GuiTheme_SetLabelTextIfChanged(lbl_tvoc_val, "---");
        lv_arc_set_value(arc_tvoc, 0);
        lv_bar_set_value(bar_tvoc, 0, LV_ANIM_OFF);
        bool warming = have_sample && (strstr(sample->lines[3], "warming") != NULL);
        GuiTheme_SetLabelTextIfChanged(lbl_tvoc_badge, warming ? "预热中" : "离线");
    }

    if (lvl != last_tvoc_level)
    {
        last_tvoc_level = lvl;
        uint32_t col = GUI_HEX_GOOD;
        uint32_t badge_bg = GUI_HEX_GOOD_BG;
        uint32_t card_grad = GUI_HEX_GOOD_BG;
        uint32_t card_bdr = GUI_HEX_BORDER;
        const char *tag = "优";

        if (lvl == 1U)
        {
            col = GUI_HEX_PRIMARY;
            badge_bg = GUI_HEX_GOOD_BG;
            card_grad = GUI_HEX_GOOD_BG;
            tag = "良";
        }
        else if (lvl == 2U)
        {
            col = GUI_HEX_WARN;
            badge_bg = GUI_HEX_WARN_BG;
            card_grad = GUI_HEX_WARN_BG;
            tag = "偏高";
        }
        else if (lvl == 3U)
        {
            col = GUI_HEX_ALARM;
            badge_bg = GUI_HEX_ALARM_BG;
            card_grad = GUI_HEX_ALARM_BG;
            card_bdr = GUI_HEX_ALARM;
            tag = "超标";
        }
        else if (lvl == 4U)
        {
            col = GUI_HEX_WARN;
            badge_bg = GUI_HEX_WARN_BG;
            card_grad = GUI_HEX_CARD;
            tag = NULL;
        }

        lv_obj_set_style_arc_color(arc_tvoc, lv_color_hex(col), LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(bar_tvoc, lv_color_hex(col), LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(badge_tvoc, lv_color_hex(badge_bg), 0);
        lv_obj_set_style_text_color(lbl_tvoc_badge, lv_color_hex(col), 0);
        lv_obj_set_style_bg_color(card_tvoc, lv_color_hex(card_grad), 0);
        lv_obj_set_style_border_color(card_tvoc, lv_color_hex(card_bdr), 0);
        if (tag) GuiTheme_SetLabelTextIfChanged(lbl_tvoc_badge, tag);
    }

    /* Temperature & Humidity */
    if (have_sample && (sample->valid & 1U))
    {
        int32_t t = sample->temperature;
        int32_t t_abs = t < 0 ? -t : t;
        snprintf(buf, sizeof(buf), "%s%ld.%ld", t < 0 ? "-" : "", (long)(t_abs / 10), (long)(t_abs % 10));
        GuiTheme_SetLabelTextIfChanged(lbl_temp_val, buf);

        if (have_temp_minmax)
        {
            int32_t mn = temp_min_x10 < 0 ? -temp_min_x10 : temp_min_x10;
            int32_t mx = temp_max_x10 < 0 ? -temp_max_x10 : temp_max_x10;
            snprintf(buf, sizeof(buf), "%s%ld.%ld ~ %s%ld.%ld",
                     temp_min_x10 < 0 ? "-" : "", (long)(mn / 10), (long)(mn % 10),
                     temp_max_x10 < 0 ? "-" : "", (long)(mx / 10), (long)(mx % 10));
            GuiTheme_SetLabelTextIfChanged(lbl_temp_range, buf);
        }

        int32_t h = sample->humidity;
        snprintf(buf, sizeof(buf), "%ld.%ld", (long)(h / 10), (long)(h % 10));
        GuiTheme_SetLabelTextIfChanged(lbl_hum_val, buf);

        const char *comfort = "舒适";
        if (h < 400) comfort = "偏干";
        else if (h > 650) comfort = "偏湿";
        GuiTheme_SetLabelTextIfChanged(lbl_hum_sub, comfort);
    }
    else
    {
        GuiTheme_SetLabelTextIfChanged(lbl_temp_val, "--.-");
        GuiTheme_SetLabelTextIfChanged(lbl_hum_val, "--.-");
        GuiTheme_SetLabelTextIfChanged(lbl_hum_sub, "离线");
    }

    /* Light */
    if (have_sample && (sample->valid & 2U))
    {
        if (sample->light >= 10000U)
            snprintf(buf, sizeof(buf), "%lu", (unsigned long)(sample->light / 10U));
        else
            snprintf(buf, sizeof(buf), "%lu.%lu",
                     (unsigned long)(sample->light / 10U),
                     (unsigned long)(sample->light % 10U));
        GuiTheme_SetLabelTextIfChanged(lbl_lx_val, buf);
    }
    else
    {
        GuiTheme_SetLabelTextIfChanged(lbl_lx_val, "--");
    }

    /* Pressure (Pa -> hPa x10) */
    if (have_sample && (sample->valid & 4U))
    {
        uint32_t hpa_x10 = (sample->pressure + 5U) / 10U;
        snprintf(buf, sizeof(buf), "%lu.%lu",
                 (unsigned long)(hpa_x10 / 10U),
                 (unsigned long)(hpa_x10 % 10U));
        GuiTheme_SetLabelTextIfChanged(lbl_pa_val, buf);
    }
    else
    {
        GuiTheme_SetLabelTextIfChanged(lbl_pa_val, "--");
    }
}

void GuiHome_TickBlink(void)
{
    GuiTheme_BlinkStatusBar(&sb_home);
}
