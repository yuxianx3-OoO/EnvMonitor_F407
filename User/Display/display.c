#include "display.h"
#include "main.h"
#include "fonts.h"
#include "cmsis_os.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#define LCD_COMMAND (*(volatile uint16_t *)0x6C000000UL)
#define LCD_DATA (*(volatile uint16_t *)0x6C000080UL)
#define WIDTH 240
#define HEIGHT 320
#define BACKGROUND 0x0841U
#define FOREGROUND 0xFFFFU

static uint16_t controller;
static uint32_t frame_ms;
static char previous[5][64];
static DMA_HandleTypeDef fill_dma;
static uint16_t fill_color;
static int dma_ready;
static bool backlight_on;

void Display_SetWindow(unsigned left, unsigned top, unsigned right, unsigned bottom)
{
    LCD_COMMAND = 0x2A;
    LCD_DATA = left >> 8;
    LCD_DATA = left & 255U;
    LCD_DATA = right >> 8;
    LCD_DATA = right & 255U;
    LCD_COMMAND = 0x2B;
    LCD_DATA = top >> 8;
    LCD_DATA = top & 255U;
    LCD_DATA = bottom >> 8;
    LCD_DATA = bottom & 255U;
    LCD_COMMAND = 0x2C;
}

volatile uint16_t *Display_DataReg(void)
{
    return (volatile uint16_t *)0x6C000080UL;
}

void Display_SetBacklight(bool on)
{
    backlight_on = on;
    HAL_GPIO_WritePin(LCD_BL_GPIO_Port, LCD_BL_Pin, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

bool Display_IsBacklightOn(void)
{
    return backlight_on;
}

static void Window(unsigned left, unsigned top, unsigned right, unsigned bottom)
{
    Display_SetWindow(left, top, right, bottom);
}

static void Fill(unsigned left, unsigned top, unsigned width, unsigned height, uint16_t color)
{
    if (controller != 0x9341 || left >= WIDTH || top >= HEIGHT || !width || !height)
        return;
    if (width > WIDTH - left) width = WIDTH - left;
    if (height > HEIGHT - top) height = HEIGHT - top;
    Window(left, top, left + width - 1, top + height - 1);
    unsigned remaining = width * height;
    if (dma_ready && remaining >= 512)
    {
        fill_color = color;
        while (remaining)
        {
            unsigned count = remaining > 65535U ? 65535U : remaining;
            if (HAL_DMA_Start(&fill_dma, (uint32_t)&fill_color, (uint32_t)&LCD_DATA, count) != HAL_OK ||
                HAL_DMA_PollForTransfer(&fill_dma, HAL_DMA_FULL_TRANSFER, 50) != HAL_OK)
            {
                HAL_DMA_Abort(&fill_dma);
                dma_ready = 0;
                Window(left, top, left + width - 1, top + height - 1);
                remaining = width * height;
                break;
            }
            remaining -= count;
        }
    }
    for (; remaining; remaining--)
        LCD_DATA = color;
}

void Display_Line(int start_x, int start_y, int end_x, int end_y, uint16_t color)
{
    if ((unsigned)start_x >= WIDTH || (unsigned)end_x >= WIDTH ||
        (unsigned)start_y >= HEIGHT || (unsigned)end_y >= HEIGHT)
        return;
    int dx = abs(end_x - start_x), dy = -abs(end_y - start_y);
    int step_x = start_x < end_x ? 1 : -1, step_y = start_y < end_y ? 1 : -1;
    int error = dx + dy;
    for (;;)
    {
        Fill(start_x, start_y, 1, 1, color);
        if (start_x == end_x && start_y == end_y) break;
        int twice = 2 * error;
        if (twice >= dy) { error += dy; start_x += step_x; }
        if (twice <= dx) { error += dx; start_y += step_y; }
    }
}

static void Glyph(unsigned left, unsigned top, unsigned char letter, uint16_t ink)
{
    if (letter < 32 || letter > 126) letter = '?';
    const uint8_t *bits = Font12.table + (letter - 32U) * 12U;
    Window(left, top, left + 6, top + 11);
    for (unsigned row = 0; row < 12; row++)
        for (unsigned col = 0; col < 7; col++)
            LCD_DATA = bits[row] & (0x80U >> col) ? ink : BACKGROUND;
}

uint16_t Display_Id(void) { return controller; }
uint32_t Display_FrameMs(void) { return frame_ms; }

void Display_Init(void)
{
    LCD_COMMAND = 0xD3;
    (void)LCD_DATA;
    (void)LCD_DATA;
    controller = (LCD_DATA & 255U) << 8;
    controller |= LCD_DATA & 255U;
    if (controller != 0x9341) return;
    /* Enable FSMC extended mode on NE4 so reads stay slow while writes use faster timing */
    FSMC_Bank1->BTCR[6] |= FSMC_BCR1_EXTMOD;
    FSMC_Bank1E->BWTR[6] = (2U << FSMC_BWTR1_ADDSET_Pos) |
                           (8U << FSMC_BWTR1_DATAST_Pos) |
                           (0U << FSMC_BWTR1_ACCMOD_Pos);
    fill_dma.Instance = DMA2_Stream1;
    fill_dma.Init.Channel = DMA_CHANNEL_0;
    fill_dma.Init.Direction = DMA_MEMORY_TO_MEMORY;
    fill_dma.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD;
    fill_dma.Init.MemDataAlignment = DMA_MDATAALIGN_HALFWORD;
    fill_dma.Init.Mode = DMA_NORMAL;
    fill_dma.Init.FIFOMode = DMA_FIFOMODE_ENABLE;
    fill_dma.Init.FIFOThreshold = DMA_FIFO_THRESHOLD_FULL;
    dma_ready = HAL_DMA_Init(&fill_dma) == HAL_OK;
    LCD_COMMAND = 0x01;
    HAL_Delay(10);
    LCD_COMMAND = 0x11;
    HAL_Delay(120);
    LCD_COMMAND = 0x3A;
    LCD_DATA = 0x55;
    LCD_COMMAND = 0x36;
    LCD_DATA = 0x48;
    LCD_COMMAND = 0x29;
    uint32_t start = HAL_GetTick();
    Fill(0, 0, WIDTH, HEIGHT, BACKGROUND);
    frame_ms = HAL_GetTick() - start;
    const char title[] = "ENVIRONMENT MONITOR";
    for (unsigned col = 0; title[col]; col++) Glyph(8 + 7 * col, 8, title[col], 0x07FF);
    Display_Line(8, 28, 230, 28, 0x07FF);
    Display_Ota(OTA_IDLE, 0, 0);
    Display_SetBacklight(true);
}

void Display_SensorLine(unsigned row, const char *line)
{
    if (controller != 0x9341 || row >= 5) return;
    unsigned length = strcspn(line, "\r\n");
    if (length > 63) length = 63;
    unsigned old_length = strlen(previous[row]);
    for (unsigned col = 0; col < length || col < old_length; col++)
    {
        char letter = col < length ? line[col] : ' ';
        if (col >= old_length || previous[row][col] != letter)
            Glyph(8 + (col % 32) * 7, 44 + row * 44 + (col / 32) * 14, letter, FOREGROUND);
    }
    memcpy(previous[row], line, length);
    previous[row][length] = 0;
}

void Display_Progress(unsigned percent)
{
    if (percent > 100) percent = 100;
    Fill(10, 285, percent * 2, 12, 0x07E0);
    Fill(10 + percent * 2, 285, (100 - percent) * 2, 12, 0x4208);
}

void Display_Test(void)
{
    const uint16_t colors[] = {0xF800, 0x07E0, 0x001F};
    for (unsigned index = 0; index < 3; index++)
    {
        Fill(0, 0, WIDTH, HEIGHT, colors[index]);
        osDelay(200);
    }
    Fill(0, 0, WIDTH, HEIGHT, BACKGROUND);
    Display_Line(120, 100, 230, 140, FOREGROUND);
    Display_Line(120, 100, 160, 210, FOREGROUND);
    Display_Line(120, 100, 80, 210, FOREGROUND);
    Display_Line(120, 100, 10, 140, FOREGROUND);
    for (unsigned percent = 0; percent <= 100; percent += 2)
    {
        Display_Ota(OTA_DOWNLOADING, percent, 0);
        osDelay(10);
    }
    Display_Ota(OTA_VERIFYING, 100, 0);
    osDelay(400);
    Display_Ota(OTA_FAILED, 100, 1);
    osDelay(400);
    Display_Ota(OTA_ROLLBACK, 0, 0);
    osDelay(400);
    Fill(0, 28, WIDTH, HEIGHT - 28, BACKGROUND);
    memset(previous, 0, sizeof(previous));
    const char title[] = "ENVIRONMENT MONITOR";
    for (unsigned col = 0; title[col]; col++) Glyph(8 + 7 * col, 8, title[col], 0x07FF);
    Display_Line(8, 28, 230, 28, 0x07FF);
    Display_Ota(OTA_IDLE, 0, 0);
}

void Display_Ota(OtaScreen state, unsigned percent, unsigned error)
{
    static const char *const names[] = {"IDLE", "DOWNLOADING", "VERIFYING", "ROLLBACK", "FAILED"};
    if (controller != 0x9341 || (unsigned)state >= sizeof(names) / sizeof(names[0])) return;
    if (percent > 100U) percent = 100U;
    char text[32];
    if (state == OTA_FAILED)
        snprintf(text, sizeof(text), "OTA %-12s error %u", names[state], error);
    else
        snprintf(text, sizeof(text), "OTA %-12s %3u%%", names[state], percent);
    size_t length = strlen(text);
    for (unsigned col = 0; col < 31; col++)
        Glyph(8 + 7 * col, 266, col < length ? text[col] : ' ', FOREGROUND);
    Display_Progress(percent);
}
