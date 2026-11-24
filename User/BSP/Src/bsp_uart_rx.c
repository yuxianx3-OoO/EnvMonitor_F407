#include "bsp_uart_rx.h"
#include "ring_buffer.h"
#include "usart.h"

#define DMA_RX_SIZE 64U

static uint8_t dma_buffer[DMA_RX_SIZE]; // 第一层：硬件 DMA 专用的 64 字节循环接收区
static uint16_t read_pos;               // 记录上一次从 dma_buffer 搬走到哪里了
static RingBuffer rx_ring;              // 第二层：供上层任务读取的 256 字节软件环形队列
// 启动 USART1 的“DMA 接收 + 空闲中断（IDLE）”模式
bool BSP_UartRx_Start(void)
{
    return HAL_UARTEx_ReceiveToIdle_DMA(&huart1, dma_buffer, DMA_RX_SIZE) == HAL_OK;
}
//read_pos 是上次搬运结束的位置，write_pos 是 DMA 刚刚写到的最新位置
uint16_t BSP_UartRx_Collect(void)
{
    uint16_t write_pos = (DMA_RX_SIZE - __HAL_DMA_GET_COUNTER(huart1.hdmarx))
                         % DMA_RX_SIZE;
    uint16_t copied = 0;

    while (read_pos != write_pos)
    {
        if (RingBuffer_Write(&rx_ring, dma_buffer[read_pos]))
        {
            copied++;
        }
        read_pos = (read_pos + 1U) % DMA_RX_SIZE;
    }

    return copied;// 返回本次搬运了多少字节
}

bool BSP_UartRx_Pop(uint8_t *byte)
{
    return RingBuffer_Read(&rx_ring, byte);
}

uint32_t BSP_UartRx_OverflowCount(void)
{
    return rx_ring.overflow_count;
}