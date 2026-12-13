#include "bsp_touch.h"
#include "display.h"
#include "main.h"
#include <math.h>

#define XPT_CMD_RDX 0xD0U
#define XPT_CMD_RDY 0x90U
#define TOUCH_SAMPLES 5U

static TouchCalib active_calib;

static void DelayUs(uint32_t us)
{
    uint32_t start = DWT->CYCCNT;
    uint32_t ticks = us * (SystemCoreClock / 1000000U);
    while ((DWT->CYCCNT - start) < ticks) {}
}

static inline void SetSck(bool hi)  { HAL_GPIO_WritePin(TOUCH_SCK_PORT, TOUCH_SCK_PIN, hi ? GPIO_PIN_SET : GPIO_PIN_RESET); }
static inline void SetMosi(bool hi) { HAL_GPIO_WritePin(TOUCH_MOSI_PORT, TOUCH_MOSI_PIN, hi ? GPIO_PIN_SET : GPIO_PIN_RESET); }
static inline void SetCs(bool hi)   { HAL_GPIO_WritePin(TOUCH_CS_PORT, TOUCH_CS_PIN, hi ? GPIO_PIN_SET : GPIO_PIN_RESET); }
static inline bool GetMiso(void)    { return HAL_GPIO_ReadPin(TOUCH_MISO_PORT, TOUCH_MISO_PIN) == GPIO_PIN_SET; }

static void WriteByte(uint8_t cmd)
{
    for (unsigned bit = 0; bit < 8U; bit++)
    {
        SetMosi((cmd & 0x80U) != 0U);
        cmd <<= 1;
        SetSck(false);
        DelayUs(1);
        SetSck(true);
        DelayUs(1);
    }
}

static uint16_t ReadChannel(uint8_t cmd)
{
    uint16_t value = 0U;
    SetSck(false);
    SetMosi(false);
    SetCs(false);
    WriteByte(cmd);
    DelayUs(6);
    /* Wait 1 clock for BUSY */
    SetSck(false);
    DelayUs(1);
    SetSck(true);
    DelayUs(1);
    SetSck(false);

    for (unsigned bit = 0; bit < 12U; bit++)
    {
        value <<= 1;
        SetSck(false);
        DelayUs(1);
        SetSck(true);
        if (GetMiso()) value |= 1U;
        DelayUs(1);
    }
    /* 4 trailing clocks to finish cycle and return to PENIRQ-enabled power-down */
    for (unsigned bit = 0; bit < 4U; bit++)
    {
        SetSck(false);
        DelayUs(1);
        SetSck(true);
        DelayUs(1);
    }
    SetSck(false);
    SetCs(true);
    return value & 0x0FFFU;
}

static void SortU16(uint16_t *arr, unsigned n)
{
    for (unsigned i = 1; i < n; i++)
    {
        uint16_t key = arr[i];
        unsigned j = i;
        while (j > 0 && arr[j - 1] > key)
        {
            arr[j] = arr[j - 1];
            j--;
        }
        arr[j] = key;
    }
}

void Touch_Init(void)
{
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOF_CLK_ENABLE();

    GPIO_InitTypeDef io = {0};

    /* T_SCK (PB0) */
    io.Pin = TOUCH_SCK_PIN;
    io.Mode = GPIO_MODE_OUTPUT_PP;
    io.Pull = GPIO_NOPULL;
    io.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(TOUCH_SCK_PORT, &io);

    /* T_MOSI (PF11) */
    io.Pin = TOUCH_MOSI_PIN;
    HAL_GPIO_Init(TOUCH_MOSI_PORT, &io);

    /* T_CS (PC13) */
    io.Pin = TOUCH_CS_PIN;
    HAL_GPIO_Init(TOUCH_CS_PORT, &io);

    /* T_PEN (PB1) & T_MISO (PB2) */
    io.Pin = TOUCH_PEN_PIN;
    io.Mode = GPIO_MODE_INPUT;
    io.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(TOUCH_PEN_PORT, &io);

    io.Pin = TOUCH_MISO_PIN;
    HAL_GPIO_Init(TOUCH_MISO_PORT, &io);

    SetCs(true);
    SetSck(false);
    SetMosi(false);

    /* Default fallback affine mapping for 240x320 portrait (marked uncalibrated) */
    active_calib.ax = (int32_t)(-0.064 * 65536.0);
    active_calib.bx = 0;
    active_calib.cx = 250 * 65536;
    active_calib.ay = 0;
    active_calib.by = (int32_t)(-0.088 * 65536.0);
    active_calib.cy = 335 * 65536;
    active_calib.valid = 0U;

    /* Prime XPT2046 so PENIRQ is enabled */
    (void)ReadChannel(XPT_CMD_RDX);
}

bool Touch_IsPressed(void)
{
    return HAL_GPIO_ReadPin(TOUCH_PEN_PORT, TOUCH_PEN_PIN) == GPIO_PIN_RESET;
}

bool Touch_ReadRaw(uint16_t *raw_x, uint16_t *raw_y)
{
    if (!Touch_IsPressed()) return false;

    uint16_t xs[TOUCH_SAMPLES];
    uint16_t ys[TOUCH_SAMPLES];
    for (unsigned i = 0; i < TOUCH_SAMPLES; i++)
    {
        xs[i] = ReadChannel(XPT_CMD_RDX);
        ys[i] = ReadChannel(XPT_CMD_RDY);
    }
    if (!Touch_IsPressed()) return false;

    SortU16(xs, TOUCH_SAMPLES);
    SortU16(ys, TOUCH_SAMPLES);

    /* Reject noisy release spikes */
    if ((xs[3] - xs[1]) > 100U || (ys[3] - ys[1]) > 100U) return false;

    uint32_t x_avg = ((uint32_t)xs[1] + xs[2] + xs[3] + 1U) / 3U;
    uint32_t y_avg = ((uint32_t)ys[1] + ys[2] + ys[3] + 1U) / 3U;
    if (x_avg < 40U || x_avg > 4055U || y_avg < 40U || y_avg > 4055U) return false;

    if (raw_x) *raw_x = (uint16_t)x_avg;
    if (raw_y) *raw_y = (uint16_t)y_avg;
    return true;
}

bool Touch_ReadScreen(int16_t *x, int16_t *y)
{
    uint16_t rx, ry;
    if (!Touch_ReadRaw(&rx, &ry)) return false;

    int64_t sx = ((int64_t)active_calib.ax * rx + (int64_t)active_calib.bx * ry + active_calib.cx) >> 16;
    int64_t sy = ((int64_t)active_calib.ay * rx + (int64_t)active_calib.by * ry + active_calib.cy) >> 16;

    if (sx < 0) sx = 0;
    if (sx >= (int64_t)DISPLAY_WIDTH) sx = (int64_t)DISPLAY_WIDTH - 1;
    if (sy < 0) sy = 0;
    if (sy >= (int64_t)DISPLAY_HEIGHT) sy = (int64_t)DISPLAY_HEIGHT - 1;

    if (x) *x = (int16_t)sx;
    if (y) *y = (int16_t)sy;
    return true;
}

void Touch_SetCalib(const TouchCalib *calib)
{
    if (calib && calib->valid)
        active_calib = *calib;
}

void Touch_GetCalib(TouchCalib *calib)
{
    if (calib) *calib = active_calib;
}

bool Touch_IsCalibrated(void)
{
    return active_calib.valid != 0U;
}

static bool Solve3x3(double m[3][3], double rhs[3], double out[3])
{
    double a[3][4];
    for (int r = 0; r < 3; r++)
    {
        for (int c = 0; c < 3; c++) a[r][c] = m[r][c];
        a[r][3] = rhs[r];
    }

    for (int col = 0; col < 3; col++)
    {
        int pivot = col;
        double best = fabs(a[col][col]);
        for (int r = col + 1; r < 3; r++)
        {
            double v = fabs(a[r][col]);
            if (v > best) { best = v; pivot = r; }
        }
        if (best < 1e-6) return false;
        if (pivot != col)
        {
            for (int c = col; c < 4; c++)
            {
                double tmp = a[col][c];
                a[col][c] = a[pivot][c];
                a[pivot][c] = tmp;
            }
        }
        double inv = 1.0 / a[col][col];
        for (int c = col; c < 4; c++) a[col][c] *= inv;
        for (int r = 0; r < 3; r++)
        {
            if (r == col) continue;
            double f = a[r][col];
            for (int c = col; c < 4; c++) a[r][c] -= f * a[col][c];
        }
    }
    for (int i = 0; i < 3; i++) out[i] = a[i][3];
    return true;
}

bool Touch_ComputeCalib(const uint16_t raw_x[4], const uint16_t raw_y[4],
                        const int16_t scr_x[4], const int16_t scr_y[4],
                        TouchCalib *out)
{
    if (!out) return false;
    double ata[3][3] = {{0}};
    double atbx[3] = {0}, atby[3] = {0};

    for (unsigned i = 0; i < 4U; i++)
    {
        double row[3] = {(double)raw_x[i], (double)raw_y[i], 1.0};
        for (int r = 0; r < 3; r++)
        {
            atbx[r] += row[r] * (double)scr_x[i];
            atby[r] += row[r] * (double)scr_y[i];
            for (int c = 0; c < 3; c++)
                ata[r][c] += row[r] * row[c];
        }
    }

    double kx[3], ky[3];
    if (!Solve3x3(ata, atbx, kx) || !Solve3x3(ata, atby, ky))
        return false;

    /* Validate residual error at all 4 calibration corners */
    for (unsigned i = 0; i < 4U; i++)
    {
        double px = kx[0] * raw_x[i] + kx[1] * raw_y[i] + kx[2];
        double py = ky[0] * raw_x[i] + ky[1] * raw_y[i] + ky[2];
        if (fabs(px - scr_x[i]) > 24.0 || fabs(py - scr_y[i]) > 24.0)
            return false;
    }

    out->ax = (int32_t)llround(kx[0] * 65536.0);
    out->bx = (int32_t)llround(kx[1] * 65536.0);
    out->cx = (int32_t)llround(kx[2] * 65536.0);
    out->ay = (int32_t)llround(ky[0] * 65536.0);
    out->by = (int32_t)llround(ky[1] * 65536.0);
    out->cy = (int32_t)llround(ky[2] * 65536.0);
    out->valid = 1U;
    return true;
}
