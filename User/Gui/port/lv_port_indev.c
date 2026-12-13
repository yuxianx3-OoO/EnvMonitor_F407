#include "lv_port_indev.h"
#include "bsp_touch.h"
#include "display.h"
#include "main.h"

static lv_indev_drv_t indev_drv;
static lv_point_t last_point;
static uint32_t last_activity_tick;
static bool wake_absorb;
static bool calib_mode;

static void TouchReadCb(lv_indev_drv_t *drv, lv_indev_data_t *data)
{
    (void)drv;

    if (calib_mode)
    {
        /* Calibration page polls Touch_ReadRaw() directly */
        data->point = last_point;
        data->state = LV_INDEV_STATE_REL;
        return;
    }

    int16_t x = 0, y = 0;
    if (Touch_ReadScreen(&x, &y))
    {
        last_activity_tick = HAL_GetTick();

        if (!Display_IsBacklightOn())
        {
            /* Wake screen and absorb the wake press so nothing is clicked accidentally */
            Display_SetBacklight(true);
            wake_absorb = true;
            data->point = last_point;
            data->state = LV_INDEV_STATE_REL;
            return;
        }
        if (wake_absorb)
        {
            data->point = last_point;
            data->state = LV_INDEV_STATE_REL;
            return;
        }

        last_point.x = x;
        last_point.y = y;
        data->point = last_point;
        data->state = LV_INDEV_STATE_PR;
    }
    else
    {
        wake_absorb = false;
        data->point = last_point;
        data->state = LV_INDEV_STATE_REL;
    }
}

void LV_PortIndev_Init(void)
{
    Touch_Init();
    last_activity_tick = HAL_GetTick();

    lv_indev_drv_init(&indev_drv);
    indev_drv.type = LV_INDEV_TYPE_POINTER;
    indev_drv.read_cb = TouchReadCb;
    lv_indev_drv_register(&indev_drv);
}

uint32_t LV_PortIndev_LastActivityTick(void)
{
    return last_activity_tick;
}

void LV_PortIndev_ResetActivity(void)
{
    last_activity_tick = HAL_GetTick();
}

void LV_PortIndev_SetCalibrationMode(bool enable)
{
    calib_mode = enable;
}
