#include "gui_trend.h"
#include <stdio.h>
#include <string.h>

#define TREND_POINTS 40U
#define TREND_METRICS 5U

typedef struct
{
    int32_t buf[TREND_POINTS];
    uint8_t head;
    uint8_t count;
} MetricRing;

static MetricRing rings[TREND_METRICS];
static uint8_t active_metric = 2U; /* Default TVOC like mockup */

static lv_obj_t *scr_trend;
static GuiStatusBar sb_trend;
static lv_obj_t *chips[TREND_METRICS];
static lv_obj_t *lbl_cur_val;
static lv_obj_t *lbl_cur_unit;
static lv_obj_t *chart;
static lv_chart_series_t *series;
static lv_obj_t *lbl_min;
static lv_obj_t *lbl_avg;
static lv_obj_t *lbl_max;

static const char *const metric_names[TREND_METRICS] = {"温度", "湿度", "TVOC", "光照", "气压"};
static const char *const metric_units[TREND_METRICS] = {"°C", "%RH", "ppb", "lx", "hPa"};
static const uint32_t metric_colors[TREND_METRICS] = {
    GUI_HEX_TEMP, GUI_HEX_HUM, GUI_HEX_GOOD, GUI_HEX_LIGHT, GUI_HEX_PRESS
};

static void RingPush(MetricRing *r, int32_t v)
{
    r->buf[r->head] = v;
    r->head = (uint8_t)((r->head + 1U) % TREND_POINTS);
    if (r->count < TREND_POINTS) r->count++;
}

static int32_t RingGet(const MetricRing *r, uint8_t chronological_idx)
{
    uint8_t start = (r->count == TREND_POINTS) ? r->head : 0U;
    return r->buf[(start + chronological_idx) % TREND_POINTS];
}

static void FormatMetric(uint8_t m, int32_t val, char *out, size_t cap)
{
    if (m == 2U) /* TVOC ppb integer */
    {
        snprintf(out, cap, "%ld", (long)val);
    }
    else if (m == 3U && val >= 10000) /* Light >= 1000 lx */
    {
        snprintf(out, cap, "%ld", (long)(val / 10));
    }
    else /* fixed x10 */
    {
        int32_t a = val < 0 ? -val : val;
        snprintf(out, cap, "%s%ld.%ld", val < 0 ? "-" : "", (long)(a / 10), (long)(a % 10));
    }
}

static void ChartDrawEventCb(lv_event_t *e)
{
    lv_obj_draw_part_dsc_t *dsc = lv_event_get_draw_part_dsc(e);
    if (dsc->part != LV_PART_ITEMS || !dsc->p1 || !dsc->p2) return;

    lv_obj_t *obj = lv_event_get_target(e);
    lv_draw_mask_line_param_t line_mask_param;
    lv_draw_mask_line_points_init(&line_mask_param, dsc->p1->x, dsc->p1->y,
                                  dsc->p2->x, dsc->p2->y, LV_DRAW_MASK_LINE_SIDE_BOTTOM);
    int16_t line_mask_id = lv_draw_mask_add(&line_mask_param, NULL);

    lv_draw_mask_fade_param_t fade_mask_param;
    lv_coord_t h = lv_obj_get_height(obj);
    lv_area_t obj_coords;
    lv_obj_get_coords(obj, &obj_coords);
    lv_draw_mask_fade_init(&fade_mask_param, &obj_coords, LV_OPA_30, obj_coords.y1 + h / 6,
                           LV_OPA_TRANSP, obj_coords.y2);
    int16_t fade_mask_id = lv_draw_mask_add(&fade_mask_param, NULL);

    lv_draw_rect_dsc_t draw_rect_dsc;
    lv_draw_rect_dsc_init(&draw_rect_dsc);
    draw_rect_dsc.bg_opa = LV_OPA_COVER;
    draw_rect_dsc.bg_color = dsc->line_dsc->color;

    lv_area_t a;
    a.x1 = dsc->p1->x;
    a.x2 = dsc->p2->x - 1;
    a.y1 = LV_MIN(dsc->p1->y, dsc->p2->y);
    a.y2 = obj_coords.y2;
    if (a.x2 >= a.x1)
        lv_draw_rect(dsc->draw_ctx, &draw_rect_dsc, &a);

    lv_draw_mask_free_param(&line_mask_param);
    lv_draw_mask_free_param(&fade_mask_param);
    lv_draw_mask_remove_id(line_mask_id);
    lv_draw_mask_remove_id(fade_mask_id);
}

static void RedrawMetric(void)
{
    if (!scr_trend) return;

    /* Update chip styles */
    for (unsigned i = 0; i < TREND_METRICS; i++)
    {
        bool on = (i == active_metric);
        lv_obj_set_style_bg_color(chips[i],
            lv_color_hex(on ? GUI_HEX_GOOD_BG : GUI_HEX_CARD), 0);
        lv_obj_set_style_border_color(chips[i],
            lv_color_hex(on ? GUI_HEX_PRIMARY : GUI_HEX_BORDER), 0);
        lv_obj_t *lbl = lv_obj_get_child(chips[i], 0);
        if (lbl)
            lv_obj_set_style_text_color(lbl,
                lv_color_hex(on ? GUI_HEX_PRIMARY : GUI_HEX_MUTED), 0);
    }

    lv_color_t col = lv_color_hex(metric_colors[active_metric]);
    lv_obj_set_style_text_color(lbl_cur_val, col, 0);
    GuiTheme_SetLabelTextIfChanged(lbl_cur_unit, metric_units[active_metric]);
    lv_chart_set_series_color(chart, series, col);

    const MetricRing *r = &rings[active_metric];
    if (r->count == 0U)
    {
        GuiTheme_SetLabelTextIfChanged(lbl_cur_val, "---");
        GuiTheme_SetLabelTextIfChanged(lbl_min, "--");
        GuiTheme_SetLabelTextIfChanged(lbl_avg, "--");
        GuiTheme_SetLabelTextIfChanged(lbl_max, "--");
        lv_chart_set_all_value(chart, series, LV_CHART_POINT_NONE);
        lv_chart_refresh(chart);
        return;
    }

    int32_t mn = RingGet(r, 0U);
    int32_t mx = mn;
    int64_t sum = 0;
    for (uint8_t i = 0; i < r->count; i++)
    {
        int32_t v = RingGet(r, i);
        if (v < mn) mn = v;
        if (v > mx) mx = v;
        sum += v;
    }
    int32_t avg = (int32_t)(sum / r->count);
    int32_t latest = RingGet(r, (uint8_t)(r->count - 1U));

    char buf[24];
    FormatMetric(active_metric, latest, buf, sizeof(buf));
    GuiTheme_SetLabelTextIfChanged(lbl_cur_val, buf);
    FormatMetric(active_metric, mn, buf, sizeof(buf));
    GuiTheme_SetLabelTextIfChanged(lbl_min, buf);
    FormatMetric(active_metric, avg, buf, sizeof(buf));
    GuiTheme_SetLabelTextIfChanged(lbl_avg, buf);
    FormatMetric(active_metric, mx, buf, sizeof(buf));
    GuiTheme_SetLabelTextIfChanged(lbl_max, buf);

    /* Normalize points into 0..1000 so int16 lv_coord_t never overflows (e.g. 10132 hPa*10) */
    int32_t span = mx - mn;
    int32_t pad = (span < 10) ? 5 : (span * 15 / 100);
    int32_t lo = mn - pad;
    int32_t hi = mx + pad;
    if (hi <= lo) hi = lo + 10;

    lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_Y, 0, 1000);
    lv_chart_set_all_value(chart, series, LV_CHART_POINT_NONE);

    uint8_t offset = (uint8_t)(TREND_POINTS - r->count);
    for (uint8_t i = 0; i < r->count; i++)
    {
        int32_t v = RingGet(r, i);
        int32_t y = (int32_t)(((int64_t)(v - lo) * 1000) / (hi - lo));
        if (y < 0) y = 0;
        if (y > 1000) y = 1000;
        lv_chart_set_value_by_id(chart, series, (uint16_t)(offset + i), (lv_coord_t)y);
    }
    lv_chart_refresh(chart);
}

static void OnChipClicked(lv_event_t *e)
{
    uint8_t m = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    if (m < TREND_METRICS && m != active_metric)
    {
        active_metric = m;
        RedrawMetric();
    }
}

static lv_obj_t *CreateStatCard(lv_obj_t *parent, lv_coord_t x, const char *title)
{
    lv_obj_t *c = lv_obj_create(parent);
    lv_obj_add_style(c, &gui_style_card, 0);
    lv_obj_set_pos(c, x, 234);
    lv_obj_set_size(c, 70, 40);
    lv_obj_set_style_radius(c, 8, 0);
    lv_obj_clear_flag(c, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *k = lv_label_create(c);
    lv_obj_set_style_text_font(k, &gui_font_cn_12, 0);
    lv_obj_set_style_text_color(k, lv_color_hex(GUI_HEX_MUTED), 0);
    lv_obj_set_pos(k, 8, 4);
    lv_label_set_text(k, title);

    lv_obj_t *v = lv_label_create(c);
    lv_obj_set_style_text_font(v, &gui_font_cn_14, 0);
    lv_obj_set_style_text_color(v, lv_color_hex(GUI_HEX_TEXT), 0);
    lv_obj_set_pos(v, 8, 19);
    lv_label_set_text(v, "--");
    return v;
}

lv_obj_t *GuiTrend_Create(lv_event_cb_t on_nav)
{
    scr_trend = lv_obj_create(NULL);
    lv_obj_add_style(scr_trend, &gui_style_screen, 0);
    lv_obj_clear_flag(scr_trend, LV_OBJ_FLAG_SCROLLABLE);

    GuiTheme_CreateStatusBar(scr_trend, &sb_trend);

    /* Metric selector chips */
    for (unsigned i = 0; i < TREND_METRICS; i++)
    {
        lv_obj_t *btn = lv_btn_create(scr_trend);
        lv_obj_remove_style_all(btn);
        lv_obj_set_pos(btn, (lv_coord_t)(8U + i * 45U), 28);
        lv_obj_set_size(btn, 43, 24);
        lv_obj_set_style_radius(btn, 6, 0);
        lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(btn, 1, 0);
        lv_obj_add_event_cb(btn, OnChipClicked, LV_EVENT_CLICKED, (void *)(uintptr_t)i);

        lv_obj_t *lbl = lv_label_create(btn);
        lv_obj_set_style_text_font(lbl, &gui_font_cn_12, 0);
        lv_label_set_text(lbl, metric_names[i]);
        lv_obj_center(lbl);
        chips[i] = btn;
    }

    lv_obj_t *lbl_sub = lv_label_create(scr_trend);
    lv_obj_set_style_text_font(lbl_sub, &gui_font_cn_12, 0);
    lv_obj_set_style_text_color(lbl_sub, lv_color_hex(GUI_HEX_MUTED), 0);
    lv_obj_set_pos(lbl_sub, 12, 56);
    lv_label_set_text(lbl_sub, "当前 · 近 40 次采样");

    lbl_cur_val = lv_label_create(scr_trend);
    lv_obj_set_style_text_font(lbl_cur_val, &gui_font_num_34, 0);
    lv_obj_set_pos(lbl_cur_val, 12, 70);
    lv_label_set_text(lbl_cur_val, "---");

    lbl_cur_unit = lv_label_create(scr_trend);
    lv_obj_set_style_text_font(lbl_cur_unit, &gui_font_cn_14, 0);
    lv_obj_set_style_text_color(lbl_cur_unit, lv_color_hex(GUI_HEX_MUTED), 0);
    lv_obj_align_to(lbl_cur_unit, lbl_cur_val, LV_ALIGN_OUT_RIGHT_BOTTOM, 6, -4);
    lv_label_set_text(lbl_cur_unit, "ppb");

    /* Chart card */
    lv_obj_t *card = lv_obj_create(scr_trend);
    lv_obj_add_style(card, &gui_style_card, 0);
    lv_obj_set_pos(card, 8, 108);
    lv_obj_set_size(card, 224, 120);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    chart = lv_chart_create(card);
    lv_obj_set_pos(chart, 4, 4);
    lv_obj_set_size(chart, 216, 112);
    lv_chart_set_type(chart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(chart, TREND_POINTS);
    lv_chart_set_div_line_count(chart, 4, 0);
    lv_obj_set_style_bg_opa(chart, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(chart, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(chart, 4, LV_PART_MAIN);
    lv_obj_set_style_line_color(chart, lv_color_hex(GUI_HEX_BORDER), LV_PART_MAIN);
    lv_obj_set_style_line_dash_width(chart, 3, LV_PART_MAIN);
    lv_obj_set_style_line_dash_gap(chart, 3, LV_PART_MAIN);
    lv_obj_set_style_size(chart, 0, LV_PART_INDICATOR);
    lv_obj_set_style_line_width(chart, 2, LV_PART_ITEMS);
    lv_obj_add_event_cb(chart, ChartDrawEventCb, LV_EVENT_DRAW_PART_BEGIN, NULL);

    series = lv_chart_add_series(chart, lv_color_hex(GUI_HEX_GOOD), LV_CHART_AXIS_PRIMARY_Y);

    lbl_min = CreateStatCard(scr_trend, 8, "最低");
    lbl_avg = CreateStatCard(scr_trend, 85, "平均");
    lbl_max = CreateStatCard(scr_trend, 162, "最高");

    GuiTheme_CreateNavBar(scr_trend, GUI_PAGE_TREND, on_nav);
    RedrawMetric();
    return scr_trend;
}

void GuiTrend_ClearRefs(void)
{
    scr_trend = NULL;
    memset(&sb_trend, 0, sizeof(sb_trend));
    memset(chips, 0, sizeof(chips));
    lbl_cur_val = lbl_cur_unit = chart = lbl_min = lbl_avg = lbl_max = NULL;
    series = NULL;
}

void GuiTrend_PushSample(const EnvSample *sample)
{
    if (!sample) return;
    if (sample->valid & 1U)
    {
        RingPush(&rings[0], sample->temperature);
        RingPush(&rings[1], sample->humidity);
    }
    if (sample->valid & 8U)
    {
        RingPush(&rings[2], (int32_t)sample->tvoc);
    }
    if (sample->valid & 2U)
    {
        RingPush(&rings[3], (int32_t)sample->light);
    }
    if (sample->valid & 4U)
    {
        RingPush(&rings[4], (int32_t)((sample->pressure + 5U) / 10U));
    }
}

void GuiTrend_Refresh(const AppDateTime *dt, uint32_t voltage_mv,
                      bool alarm, uint8_t net_status, bool modbus_on)
{
    if (!scr_trend) return;
    GuiTheme_UpdateStatusBar(&sb_trend, dt, voltage_mv, alarm, net_status, modbus_on);
    RedrawMetric();
    lv_obj_align_to(lbl_cur_unit, lbl_cur_val, LV_ALIGN_OUT_RIGHT_BOTTOM, 6, -4);
}

void GuiTrend_TickBlink(void)
{
    GuiTheme_BlinkStatusBar(&sb_trend);
}
