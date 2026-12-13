#include "gui_calib.h"
#include "gui_theme.h"
#include "lv_port_indev.h"
#include <stdio.h>

static const int16_t target_x[4] = {30, 210, 210, 30};
static const int16_t target_y[4] = {30, 30, 290, 290};

static lv_obj_t *scr_calib;
static lv_obj_t *lbl_step;
static lv_obj_t *lbl_hint;
static lv_obj_t *cross_h;
static lv_obj_t *cross_v;
static lv_obj_t *ring;
static lv_timer_t *poll_timer;

static GuiCalibDoneCb done_cb;
static uint16_t raw_x[4], raw_y[4];
static uint8_t step;
static bool wait_release;
static uint8_t stable_count;
static uint32_t acc_x, acc_y;

static void PlaceCrosshair(uint8_t idx)
{
    int16_t x = target_x[idx];
    int16_t y = target_y[idx];
    lv_obj_set_pos(ring, x - 11, y - 11);
    lv_obj_set_pos(cross_h, x - 14, y - 1);
    lv_obj_set_pos(cross_v, x - 1, y - 14);

    char buf[32];
    snprintf(buf, sizeof(buf), "第 %u / 4 点", (unsigned)(idx + 1U));
    lv_label_set_text(lbl_step, buf);
}

static void Finish(bool saved, const TouchCalib *calib)
{
    if (poll_timer)
    {
        lv_timer_del(poll_timer);
        poll_timer = NULL;
    }
    LV_PortIndev_SetCalibrationMode(false);
    GuiCalibDoneCb cb = done_cb;
    done_cb = NULL;

    lv_obj_t *old = scr_calib;
    scr_calib = NULL;
    if (cb) cb(saved, calib);
    if (old) lv_obj_del_async(old);
}

static void PollCb(lv_timer_t *t)
{
    (void)t;
    uint16_t rx = 0, ry = 0;
    bool pressed = Touch_ReadRaw(&rx, &ry);

    if (wait_release)
    {
        if (!Touch_IsPressed())
        {
            wait_release = false;
            stable_count = 0;
            acc_x = acc_y = 0;
        }
        return;
    }

    if (pressed)
    {
        acc_x += rx;
        acc_y += ry;
        stable_count++;
        if (stable_count >= 4U)
        {
            raw_x[step] = (uint16_t)(acc_x / stable_count);
            raw_y[step] = (uint16_t)(acc_y / stable_count);
            step++;
            wait_release = true;
            stable_count = 0;
            acc_x = acc_y = 0;

            if (step < 4U)
            {
                PlaceCrosshair(step);
                lv_label_set_text(lbl_hint, "请依次点击屏幕上的红色十字");
                lv_obj_set_style_text_color(lbl_hint, lv_color_hex(GUI_HEX_MUTED), 0);
            }
            else
            {
                TouchCalib cal;
                if (Touch_ComputeCalib(raw_x, raw_y, target_x, target_y, &cal))
                {
                    Touch_SetCalib(&cal);
                    Finish(true, &cal);
                }
                else
                {
                    step = 0;
                    PlaceCrosshair(0);
                    lv_label_set_text(lbl_hint, "校准失败，请重试");
                    lv_obj_set_style_text_color(lbl_hint, lv_color_hex(GUI_HEX_ALARM), 0);
                }
            }
        }
    }
    else
    {
        stable_count = 0;
        acc_x = acc_y = 0;
    }
}

void GuiCalib_Start(GuiCalibDoneCb cb)
{
    if (scr_calib) return;

    done_cb = cb;
    step = 0;
    wait_release = Touch_IsPressed();
    stable_count = 0;
    acc_x = acc_y = 0;

    LV_PortIndev_SetCalibrationMode(true);

    scr_calib = lv_obj_create(NULL);
    lv_obj_add_style(scr_calib, &gui_style_screen, 0);
    lv_obj_clear_flag(scr_calib, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(scr_calib);
    lv_obj_set_style_text_font(title, &gui_font_cn_16, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(GUI_HEX_TEXT), 0);
    lv_label_set_text(title, "触摸屏校准");
    lv_obj_align(title, LV_ALIGN_CENTER, 0, -34);

    lbl_hint = lv_label_create(scr_calib);
    lv_obj_set_style_text_font(lbl_hint, &gui_font_cn_12, 0);
    lv_obj_set_style_text_color(lbl_hint, lv_color_hex(GUI_HEX_MUTED), 0);
    lv_label_set_text(lbl_hint, "请依次点击屏幕上的红色十字");
    lv_obj_align(lbl_hint, LV_ALIGN_CENTER, 0, -6);

    lbl_step = lv_label_create(scr_calib);
    lv_obj_set_style_text_font(lbl_step, &gui_font_cn_14, 0);
    lv_obj_set_style_text_color(lbl_step, lv_color_hex(GUI_HEX_PRIMARY), 0);
    lv_obj_align(lbl_step, LV_ALIGN_CENTER, 0, 20);

    lv_obj_t *skip = lv_label_create(scr_calib);
    lv_obj_set_style_text_font(skip, &gui_font_cn_12, 0);
    lv_obj_set_style_text_color(skip, lv_color_hex(GUI_HEX_DIM), 0);
    lv_label_set_text(skip, "按 KEY0 跳过");
    lv_obj_align(skip, LV_ALIGN_CENTER, 0, 48);

    ring = lv_obj_create(scr_calib);
    lv_obj_remove_style_all(ring);
    lv_obj_set_size(ring, 22, 22);
    lv_obj_set_style_radius(ring, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_color(ring, lv_color_hex(GUI_HEX_ALARM), 0);
    lv_obj_set_style_border_width(ring, 2, 0);

    cross_h = lv_obj_create(scr_calib);
    lv_obj_remove_style_all(cross_h);
    lv_obj_set_size(cross_h, 28, 2);
    lv_obj_set_style_bg_color(cross_h, lv_color_hex(GUI_HEX_ALARM), 0);
    lv_obj_set_style_bg_opa(cross_h, LV_OPA_COVER, 0);

    cross_v = lv_obj_create(scr_calib);
    lv_obj_remove_style_all(cross_v);
    lv_obj_set_size(cross_v, 2, 28);
    lv_obj_set_style_bg_color(cross_v, lv_color_hex(GUI_HEX_ALARM), 0);
    lv_obj_set_style_bg_opa(cross_v, LV_OPA_COVER, 0);

    PlaceCrosshair(0);
    lv_scr_load(scr_calib);

    poll_timer = lv_timer_create(PollCb, 20, NULL);
}

bool GuiCalib_IsActive(void)
{
    return scr_calib != NULL;
}

void GuiCalib_Skip(void)
{
    if (scr_calib)
        Finish(false, NULL);
}
