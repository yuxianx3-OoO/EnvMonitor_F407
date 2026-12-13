#include "lv_port_disp.h"
#include "display.h"
#include "main.h"

#define DISP_BUF_LINES 40U

/* Double partial draw buffers in main SRAM (DMA2 cannot access CCMRAM) */
static lv_color_t buf_a[DISPLAY_WIDTH * DISP_BUF_LINES] __attribute__((aligned(4)));
static lv_color_t buf_b[DISPLAY_WIDTH * DISP_BUF_LINES] __attribute__((aligned(4)));

static lv_disp_draw_buf_t draw_buf;
static lv_disp_drv_t disp_drv;
static DMA_HandleTypeDef flush_dma;
static bool dma_enabled;
static volatile bool dma_busy;
static const uint16_t *volatile pending_src;
static volatile uint32_t pending_count;

static void StartNextChunk(void)
{
    uint32_t count = pending_count;
    if (count == 0U)
    {
        dma_busy = false;
        lv_disp_flush_ready(&disp_drv);
        return;
    }
    if (count > 65535U) count = 65535U;
    const uint16_t *src = pending_src;
    pending_src += count;
    pending_count -= count;
    if (HAL_DMA_Start_IT(&flush_dma, (uint32_t)src, (uint32_t)Display_DataReg(), count) != HAL_OK)
    {
        /* Fallback to CPU push if DMA fails to start */
        volatile uint16_t *reg = Display_DataReg();
        for (uint32_t i = 0; i < count; i++) *reg = src[i];
        while (pending_count > 0U)
        {
            *reg = *pending_src++;
            pending_count--;
        }
        dma_busy = false;
        lv_disp_flush_ready(&disp_drv);
    }
}

static void FlushDmaCplt(DMA_HandleTypeDef *hdma)
{
    (void)hdma;
    StartNextChunk();
}

static void FlushDmaError(DMA_HandleTypeDef *hdma)
{
    (void)hdma;
    dma_enabled = false;
    dma_busy = false;
    pending_count = 0U;
    lv_disp_flush_ready(&disp_drv);
}

void DMA2_Stream3_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&flush_dma);
}

static void DispFlush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_p)
{
    if (Display_Id() != 0x9341U || area->x2 < 0 || area->y2 < 0 ||
        area->x1 >= (lv_coord_t)DISPLAY_WIDTH || area->y1 >= (lv_coord_t)DISPLAY_HEIGHT)
    {
        lv_disp_flush_ready(drv);
        return;
    }

    uint32_t width = (uint32_t)(area->x2 - area->x1 + 1);
    uint32_t height = (uint32_t)(area->y2 - area->y1 + 1);
    uint32_t count = width * height;

    Display_SetWindow((unsigned)area->x1, (unsigned)area->y1,
                      (unsigned)area->x2, (unsigned)area->y2);

    if (dma_enabled && count >= 64U)
    {
        dma_busy = true;
        pending_src = (const uint16_t *)color_p;
        pending_count = count;
        StartNextChunk();
    }
    else
    {
        const uint16_t *src = (const uint16_t *)color_p;
        volatile uint16_t *reg = Display_DataReg();
        while (count--) *reg = *src++;
        lv_disp_flush_ready(drv);
    }
}

void LV_PortDisp_WaitFlush(void)
{
    while (dma_busy) {}
}

void LV_PortDisp_Init(void)
{
    __HAL_RCC_DMA2_CLK_ENABLE();

    flush_dma.Instance = DMA2_Stream3;
    flush_dma.Init.Channel = DMA_CHANNEL_0;
    flush_dma.Init.Direction = DMA_MEMORY_TO_MEMORY;
    flush_dma.Init.PeriphInc = DMA_PINC_ENABLE;
    flush_dma.Init.MemInc = DMA_MINC_DISABLE;
    flush_dma.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD;
    flush_dma.Init.MemDataAlignment = DMA_MDATAALIGN_HALFWORD;
    flush_dma.Init.Mode = DMA_NORMAL;
    flush_dma.Init.Priority = DMA_PRIORITY_HIGH;
    flush_dma.Init.FIFOMode = DMA_FIFOMODE_ENABLE;
    flush_dma.Init.FIFOThreshold = DMA_FIFO_THRESHOLD_FULL;
    flush_dma.Init.MemBurst = DMA_MBURST_SINGLE;
    flush_dma.Init.PeriphBurst = DMA_PBURST_SINGLE;

    if (HAL_DMA_Init(&flush_dma) == HAL_OK)
    {
        HAL_DMA_RegisterCallback(&flush_dma, HAL_DMA_XFER_CPLT_CB_ID, FlushDmaCplt);
        HAL_DMA_RegisterCallback(&flush_dma, HAL_DMA_XFER_ERROR_CB_ID, FlushDmaError);
        HAL_NVIC_SetPriority(DMA2_Stream3_IRQn, 6, 0);
        HAL_NVIC_EnableIRQ(DMA2_Stream3_IRQn);
        dma_enabled = true;
    }

    lv_disp_draw_buf_init(&draw_buf, buf_a, buf_b, DISPLAY_WIDTH * DISP_BUF_LINES);

    lv_disp_drv_init(&disp_drv);
    disp_drv.hor_res = DISPLAY_WIDTH;
    disp_drv.ver_res = DISPLAY_HEIGHT;
    disp_drv.flush_cb = DispFlush;
    disp_drv.draw_buf = &draw_buf;
    lv_disp_drv_register(&disp_drv);
}
