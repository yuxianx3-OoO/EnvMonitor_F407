#include "gui.h"
#include "gui_theme.h"
#include "gui_home.h"
#include "gui_trend.h"
#include "gui_settings.h"
#include "gui_info.h"
#include "gui_calib.h"
#include "lv_port_disp.h"
#include "lv_port_indev.h"
#include "app_bridge.h"
#include "display.h"
#include "main.h"
#include "cmsis_os.h"
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

static lv_obj_t *current_scr;
static GuiPageId active_page = GUI_PAGE_HOME;
static AppConfig live_cfg;
static EnvSample latest_sample;
static bool have_sample;

static lv_obj_t *saving_mask;
static lv_obj_t *ota_mask;
static lv_obj_t *ota_lbl_title;
static lv_obj_t *ota_lbl_pct;
static lv_obj_t *ota_bar;
static uint8_t last_ota_state;

static atomic_uint flag_req_calib;
static atomic_uint flag_key_press;
static GuiMemoryStats memory_stats;

/* Only the display task may walk the LVGL allocator. */
static void SampleGuiMemory(void)
{
    lv_mem_monitor_t mon;
    lv_mem_monitor(&mon);
    uint32_t used = mon.total_size - mon.free_size;
    taskENTER_CRITICAL();
    memory_stats.total = mon.total_size;
    memory_stats.free_bytes = mon.free_size;
    memory_stats.largest = mon.free_biggest_size;
    memory_stats.frag_pct = mon.frag_pct;
    if (used > memory_stats.peak) memory_stats.peak = used;
    if (mon.max_used > memory_stats.peak) memory_stats.peak = mon.max_used;
    taskEXIT_CRITICAL();
}

GuiMemoryStats Gui_GetMemoryStats(void)
{
    taskENTER_CRITICAL();
    GuiMemoryStats snapshot = memory_stats;
    taskEXIT_CRITICAL();
    return snapshot;
}

static void LoadPage(GuiPageId id, bool anim);
static void StartCalibrationFlow(void);
static void OnNavClicked(lv_event_t *e);
static void OnInfoBack(lv_event_t *e);
static void OnOpenInfo(void);
static void OnSubmitConfig(const CfgRequest *req);

static void ClearPageRefs(void)
{
    GuiHome_ClearRefs();
    GuiTrend_ClearRefs();
    GuiSettings_ClearRefs();
    GuiInfo_ClearRefs();
}

static lv_obj_t *CreatePage(GuiPageId id)
{
    switch (id)
    {
    case GUI_PAGE_HOME:
        return GuiHome_Create(OnNavClicked);
    case GUI_PAGE_TREND:
        return GuiTrend_Create(OnNavClicked);
    case GUI_PAGE_SETTINGS:
    {
        GuiSettingsCallbacks cbs = {
            .on_nav = OnNavClicked,
            .on_open_info = OnOpenInfo,
            .on_open_calib = StartCalibrationFlow,
            .on_submit = OnSubmitConfig
        };
        return GuiSettings_Create(&cbs);
    }
    case GUI_PAGE_INFO:
        return GuiInfo_Create(OnNavClicked, OnInfoBack);
    default:
        return NULL;
    }
}

void Gui_RequestCalibration(void)
{
    atomic_store(&flag_req_calib, 1U);
}

void Gui_NotifyKeyPress(void)
{
    atomic_store(&flag_key_press, 1U);
}

static bool IsTvocAlarm(void)
{
    return have_sample && ((latest_sample.valid & 8U) != 0U) &&
           (latest_sample.tvoc > live_cfg.tvoc_threshold);
}

static void RefreshActivePage(void)
{
    AppDateTime dt;
    AppSystemInfo info;
    AppBridge_GetDateTime(&dt);
    AppBridge_GetSystemInfo(&info);

    bool alarm = IsTvocAlarm();
    uint32_t mv = have_sample ? latest_sample.voltage : Battery_Millivolts();

    switch (active_page)
    {
    case GUI_PAGE_HOME:
        GuiHome_Update(&latest_sample, have_sample, live_cfg.tvoc_threshold,
                       &dt, info.net_status, info.modbus_enabled != 0U);
        break;
    case GUI_PAGE_TREND:
        GuiTrend_Refresh(&dt, mv, alarm, info.net_status, info.modbus_enabled != 0U);
        break;
    case GUI_PAGE_SETTINGS:
        GuiSettings_Update(&live_cfg, &dt, mv, alarm, info.net_status,
                           info.modbus_enabled != 0U, info.fw_version);
        break;
    case GUI_PAGE_INFO:
        GuiInfo_Update(&info, &dt, mv, alarm);
        break;
    default:
        break;
    }
}

static void LoadPage(GuiPageId id, bool anim)
{
    if ((unsigned)id >= 4U) return;
    GuiSettings_CloseModal();

    lv_obj_t *prev = current_scr;
    ClearPageRefs();
    active_page = id;
    current_scr = CreatePage(id);
    if (!current_scr) return;

    RefreshActivePage();
    if (anim && prev)
    {
        lv_scr_load_anim(current_scr, LV_SCR_LOAD_ANIM_FADE_ON, 120, 0, true);
    }
    else
    {
        lv_scr_load(current_scr);
        if (prev) lv_obj_del_async(prev);
    }
}

static void OnNavClicked(lv_event_t *e)
{
    GuiPageId target = (GuiPageId)(uintptr_t)lv_event_get_user_data(e);
    if (target != active_page)
        LoadPage(target, true);
}

static void OnInfoBack(lv_event_t *e)
{
    (void)e;
    LoadPage(GUI_PAGE_SETTINGS, true);
}

static void OnOpenInfo(void)
{
    LoadPage(GUI_PAGE_INFO, true);
}

static void ShowSavingOverlay(const char *msg)
{
    if (saving_mask) lv_obj_del(saving_mask);
    saving_mask = lv_obj_create(lv_layer_top());
    lv_obj_add_style(saving_mask, &gui_style_modal_mask, 0);
    lv_obj_set_size(saving_mask, 240, 320);
    lv_obj_clear_flag(saving_mask, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *box = lv_obj_create(saving_mask);
    lv_obj_add_style(box, &gui_style_modal_card, 0);
    lv_obj_set_size(box, 160, 64);
    lv_obj_center(box);
    lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *lbl = lv_label_create(box);
    lv_obj_set_style_text_font(lbl, &gui_font_cn_14, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(GUI_HEX_TEXT), 0);
    lv_label_set_text(lbl, msg);
    lv_obj_center(lbl);
}

static void HideSavingOverlay(void)
{
    if (saving_mask)
    {
        lv_obj_del(saving_mask);
        saving_mask = NULL;
    }
}

static void OnSubmitConfig(const CfgRequest *req)
{
    if (!req) return;
    if (req->op == CFG_OP_SAVE_CONFIG || req->op == CFG_OP_RESET_DEFAULTS)
        ShowSavingOverlay("保存中…");
    if (!AppBridge_SubmitConfig(req))
    {
        HideSavingOverlay();
        GuiTheme_ShowToast("保存失败", true);
    }
}

static void OnCalibFinished(bool saved, const TouchCalib *calib)
{
    LoadPage(active_page, false);
    if (saved && calib)
    {
        CfgRequest req;
        memset(&req, 0, sizeof(req));
        req.op = CFG_OP_SAVE_CONFIG;
        Settings_Get(&req.config);
        req.config.touch_calib = *calib;
        live_cfg = req.config;
        ShowSavingOverlay("保存中…");
        if (!AppBridge_SubmitConfig(&req))
        {
            HideSavingOverlay();
            GuiTheme_ShowToast("保存失败", true);
        }
    }
}

static void StartCalibrationFlow(void)
{
    if (GuiCalib_IsActive()) return;
    GuiSettings_CloseModal();
    lv_obj_t *prev = current_scr;
    current_scr = NULL;
    ClearPageRefs();
    Display_SetBacklight(true);
    LV_PortIndev_ResetActivity();
    GuiCalib_Start(OnCalibFinished);
    if (prev) lv_obj_del_async(prev);
}

static void UpdateOtaOverlay(uint8_t status, uint8_t pct)
{
    /* EnvUpdate states: 0=IDLE, 1=WAIT, 2=RECEIVE, 3=VERIFY, 4=FAILED, 5=TRIAL */
    bool active = (status == 1U || status == 2U || status == 3U || status == 4U);
    if (!active)
    {
        if (ota_mask)
        {
            lv_obj_del(ota_mask);
            ota_mask = NULL;
            ota_lbl_title = NULL;
            ota_lbl_pct = NULL;
            ota_bar = NULL;
        }
        last_ota_state = status;
        return;
    }

    if (!Display_IsBacklightOn())
    {
        Display_SetBacklight(true);
        LV_PortIndev_ResetActivity();
    }

    if (!ota_mask)
    {
        ota_mask = lv_obj_create(lv_layer_top());
        lv_obj_add_style(ota_mask, &gui_style_modal_mask, 0);
        lv_obj_set_size(ota_mask, 240, 320);
        lv_obj_clear_flag(ota_mask, LV_OBJ_FLAG_SCROLLABLE);

        lv_obj_t *box = lv_obj_create(ota_mask);
        lv_obj_add_style(box, &gui_style_modal_card, 0);
        lv_obj_set_size(box, 208, 124);
        lv_obj_center(box);
        lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);

        ota_lbl_title = lv_label_create(box);
        lv_obj_set_style_text_font(ota_lbl_title, &gui_font_cn_14, 0);
        lv_obj_set_style_text_color(ota_lbl_title, lv_color_hex(GUI_HEX_TEXT), 0);
        lv_obj_align(ota_lbl_title, LV_ALIGN_TOP_MID, 0, 16);

        ota_bar = lv_bar_create(box);
        lv_obj_set_size(ota_bar, 176, 10);
        lv_obj_align(ota_bar, LV_ALIGN_CENTER, 0, 2);
        lv_bar_set_range(ota_bar, 0, 100);
        lv_obj_set_style_bg_color(ota_bar, lv_color_hex(GUI_HEX_BORDER), LV_PART_MAIN);
        lv_obj_set_style_bg_color(ota_bar, lv_color_hex(GUI_HEX_PRIMARY), LV_PART_INDICATOR);

        ota_lbl_pct = lv_label_create(box);
        lv_obj_set_style_text_font(ota_lbl_pct, &gui_font_cn_12, 0);
        lv_obj_set_style_text_color(ota_lbl_pct, lv_color_hex(GUI_HEX_MUTED), 0);
        lv_obj_align(ota_lbl_pct, LV_ALIGN_BOTTOM_MID, 0, -16);
    }

    const char *title = "正在下载固件";
    uint32_t col = GUI_HEX_PRIMARY;
    if (status == 3U) title = "正在校验固件";
    else if (status == 4U) { title = "升级失败"; col = GUI_HEX_ALARM; }

    GuiTheme_SetLabelTextIfChanged(ota_lbl_title, title);
    lv_obj_set_style_bg_color(ota_bar, lv_color_hex(col), LV_PART_INDICATOR);
    lv_bar_set_value(ota_bar, pct > 100U ? 100 : (int32_t)pct, LV_ANIM_OFF);

    char buf[32];
    if (status == 4U)
        snprintf(buf, sizeof(buf), "请检查网络或配置");
    else
        snprintf(buf, sizeof(buf), "%u%% · 请勿断电", (unsigned)pct);
    GuiTheme_SetLabelTextIfChanged(ota_lbl_pct, buf);
    last_ota_state = status;
}

static void ShowSplashScreen(void)
{
    lv_obj_t *splash = lv_obj_create(NULL);
    lv_obj_add_style(splash, &gui_style_screen, 0);
    lv_obj_clear_flag(splash, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *badge = lv_obj_create(splash);
    lv_obj_remove_style_all(badge);
    lv_obj_set_size(badge, 56, 56);
    lv_obj_set_style_radius(badge, 16, 0);
    lv_obj_set_style_bg_color(badge, lv_color_hex(GUI_HEX_PRIMARY), 0);
    lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
    lv_obj_align(badge, LV_ALIGN_CENTER, 0, -48);

    lv_obj_t *ic = lv_label_create(badge);
    lv_obj_set_style_text_font(ic, &gui_font_cn_14, 0);
    lv_obj_set_style_text_color(ic, lv_color_hex(0xFFFFFFU), 0);
    lv_label_set_text(ic, LV_SYMBOL_HOME);
    lv_obj_center(ic);

    lv_obj_t *title = lv_label_create(splash);
    lv_obj_set_style_text_font(title, &gui_font_cn_16, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(GUI_HEX_TEXT), 0);
    lv_label_set_text(title, "环境监测终端");
    lv_obj_align(title, LV_ALIGN_CENTER, 0, 4);

    lv_obj_t *sub = lv_label_create(splash);
    lv_obj_set_style_text_font(sub, &gui_font_cn_12, 0);
    lv_obj_set_style_text_color(sub, lv_color_hex(GUI_HEX_MUTED), 0);
    lv_label_set_text(sub, "正在初始化传感器…");
    lv_obj_align(sub, LV_ALIGN_CENTER, 0, 30);

    lv_obj_t *bar = lv_bar_create(splash);
    lv_obj_set_size(bar, 140, 6);
    lv_obj_align(bar, LV_ALIGN_CENTER, 0, 56);
    lv_bar_set_range(bar, 0, 100);
    lv_obj_set_style_bg_color(bar, lv_color_hex(GUI_HEX_BORDER), LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar, lv_color_hex(GUI_HEX_PRIMARY), LV_PART_INDICATOR);

    lv_scr_load(splash);

    uint32_t start = HAL_GetTick();
    while (HAL_GetTick() - start < 900U)
    {
        uint32_t pct = (HAL_GetTick() - start) * 100U / 900U;
        lv_bar_set_value(bar, (int32_t)pct, LV_ANIM_OFF);
        lv_timer_handler();
        AppBridge_MarkDisplayHealth();
        osDelay(10);
    }
    lv_bar_set_value(bar, 100, LV_ANIM_OFF);
    lv_timer_handler();
    osDelay(60);
    current_scr = splash;
}

void Gui_RunTask(void)
{
    lv_init();
    LV_PortDisp_Init();
    LV_PortIndev_Init();
    GuiTheme_Init();

    Settings_Get(&live_cfg);
    if (live_cfg.touch_calib.valid)
        Touch_SetCalib(&live_cfg.touch_calib);

    bool force_calib = (HAL_GPIO_ReadPin(KEY0_GPIO_Port, KEY0_Pin) == GPIO_PIN_RESET);

    ShowSplashScreen();

    if (force_calib || !Touch_IsCalibrated())
    {
        active_page = GUI_PAGE_HOME;
        StartCalibrationFlow();
    }
    else
    {
        LoadPage(GUI_PAGE_HOME, false);
    }

    SampleGuiMemory();
    uint32_t last_periodic = HAL_GetTick();
    uint32_t last_health = HAL_GetTick();

    for (;;)
    {
        uint32_t now = HAL_GetTick();

        /* 1. Handle external key wake / calibration triggers */
        if (atomic_exchange(&flag_key_press, 0U))
        {
            LV_PortIndev_ResetActivity();
            if (!Display_IsBacklightOn())
                Display_SetBacklight(true);
            else if (GuiCalib_IsActive())
                GuiCalib_Skip();
        }
        if (atomic_exchange(&flag_req_calib, 0U))
        {
            StartCalibrationFlow();
        }

        /* 2. Handle serial lcdtest safely */
        if (AppBridge_TakeLcdTestRequest())
        {
            LV_PortDisp_WaitFlush();
            Display_SetBacklight(true);
            Display_Test();
            lv_obj_invalidate(lv_scr_act());
        }

        /* 3. Drain new sensor samples from displayQueue */
        EnvSample incoming;
        bool got_sample = false;
        while (AppBridge_PollDisplaySample(&incoming))
        {
            latest_sample = incoming;
            have_sample = true;
            got_sample = true;
            GuiHome_OnSensorSample(&latest_sample);
            GuiTrend_PushSample(&latest_sample);
        }
        if (got_sample)
        {
            if (IsTvocAlarm() && !Display_IsBacklightOn())
            {
                Display_SetBacklight(true);
                LV_PortIndev_ResetActivity();
            }
            if (!GuiCalib_IsActive())
                RefreshActivePage();
        }

        /* 4. Drain config worker results */
        CfgResult res;
        while (AppBridge_PollConfigResult(&res))
        {
            HideSavingOverlay();
            Settings_Get(&live_cfg);
            if (res.op == CFG_OP_SAVE_CONFIG)
                GuiTheme_ShowToast(res.ok ? "✓ 已保存到 Flash" : "保存失败", !res.ok);
            else if (res.op == CFG_OP_SET_DATETIME)
                GuiTheme_ShowToast(res.ok ? "✓ 时间已更新" : "保存失败", !res.ok);
            else if (res.op == CFG_OP_RESET_DEFAULTS)
                GuiTheme_ShowToast(res.ok ? "✓ 已恢复默认" : "保存失败", !res.ok);
            else if (res.op == CFG_OP_REQUEST_OTA)
                GuiTheme_ShowToast(res.ok ? "已提交升级任务" : "OTA 未配置或不可用", !res.ok);
            if (!GuiCalib_IsActive())
                RefreshActivePage();
        }

        /* 5. Periodic 500 ms updates (clock, alarm blink, OTA overlay, auto-sleep) */
        if (now - last_periodic >= 500U)
        {
            last_periodic = now;
            SampleGuiMemory();

            if (!GuiCalib_IsActive())
            {
                RefreshActivePage();
                if (IsTvocAlarm())
                {
                    HAL_GPIO_TogglePin(LED1_GPIO_Port, LED1_Pin);
                    if (active_page == GUI_PAGE_HOME) GuiHome_TickBlink();
                    else if (active_page == GUI_PAGE_TREND) GuiTrend_TickBlink();
                    else if (active_page == GUI_PAGE_SETTINGS) GuiSettings_TickBlink();
                    else if (active_page == GUI_PAGE_INFO) GuiInfo_TickBlink();
                }
            }

            AppSystemInfo sys;
            AppBridge_GetSystemInfo(&sys);
            UpdateOtaOverlay(sys.ota_status, sys.ota_percent);

            /* Auto screen off timeout */
            if (live_cfg.screen_timeout_s > 0U &&
                Display_IsBacklightOn() &&
                !GuiCalib_IsActive() &&
                !IsTvocAlarm() &&
                ota_mask == NULL)
            {
                uint32_t idle_ms = now - LV_PortIndev_LastActivityTick();
                if (idle_ms >= (uint32_t)live_cfg.screen_timeout_s * 1000U)
                    Display_SetBacklight(false);
            }
        }

        /* 6. Report display health for watchdog */
        if (now - last_health >= 1000U)
        {
            last_health = now;
            AppBridge_MarkDisplayHealth();
        }

        lv_timer_handler();
        osDelay(5);
    }
}
