#include "bsp_modbus.h"
#include "main.h"
#include "modbus_rtu.h"
#include <string.h>

static UART_HandleTypeDef uart;
static uint8_t incoming[256], pending[256];
static volatile unsigned used, pending_size;
static volatile bool discard;
static volatile uint32_t last_byte;
static uint32_t frame_cycles, invalid_gap_cycles;
static uint32_t active_baud = 9600U;
static uint8_t active_address = 1U;
static volatile uint32_t stat_frames;
static volatile uint32_t stat_errors;

bool Modbus_Enabled(void) { return uart.Instance != NULL; }
uint32_t Modbus_GetBaud(void) { return active_baud; }
uint8_t Modbus_GetAddress(void) { return active_address; }
void Modbus_GetStats(uint32_t *frames, uint32_t *errors)
{
    if (frames) *frames = stat_frames;
    if (errors) *errors = stat_errors;
}

bool Modbus_Enable(void)
{
    if (Modbus_Enabled()) return true;
    return Modbus_Configure(active_baud, active_address);
}

bool Modbus_Configure(uint32_t baud, uint8_t address)
{
    if ((baud != 4800U && baud != 9600U && baud != 19200U && baud != 38400U && baud != 115200U) ||
        address < 1 || address > 247) return false;
    HAL_NVIC_DisableIRQ(USART6_IRQn);
    if (Modbus_Enabled()) HAL_UART_DeInit(&uart);
    used = pending_size = 0;
    discard = false;
    frame_cycles = (SystemCoreClock / 1000000U) *
                   (baud > 19200U ? 1750U : (38500000U + baud - 1U) / baud);
    invalid_gap_cycles = (SystemCoreClock / 1000000U) *
                         (baud > 19200U ? 750U : (16500000U + baud - 1U) / baud);
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_USART6_CLK_ENABLE();
    GPIO_InitTypeDef pins = {
        .Pin = GPIO_PIN_6 | GPIO_PIN_7, .Mode = GPIO_MODE_AF_PP,
        .Pull = GPIO_PULLUP, .Speed = GPIO_SPEED_FREQ_HIGH, .Alternate = GPIO_AF8_USART6
    };
    HAL_GPIO_Init(GPIOC, &pins);
    uart.Instance = USART6;
    uart.Init.BaudRate = baud;
    uart.Init.WordLength = UART_WORDLENGTH_8B;
    uart.Init.StopBits = UART_STOPBITS_2;
    uart.Init.Mode = UART_MODE_TX_RX;
    uart.Init.OverSampling = UART_OVERSAMPLING_16;
    if (HAL_UART_Init(&uart) != HAL_OK)
    {
        uart.Instance = NULL;
        return false;
    }
    __HAL_UART_CLEAR_OREFLAG(&uart);
    active_baud = baud;
    active_address = address;
    Modbus_SetAddress(address);
    HAL_NVIC_ClearPendingIRQ(USART6_IRQn);
    HAL_NVIC_SetPriority(USART6_IRQn, 6, 0);
    HAL_NVIC_EnableIRQ(USART6_IRQn);
    __HAL_UART_ENABLE_IT(&uart, UART_IT_RXNE);
    return true;
}

static void EndFrame(void)
{
    if (used && !pending_size && !discard)
    {
        memcpy(pending, incoming, used);
        pending_size = used;
    }
    else if (used && discard)
    {
        stat_errors++;
    }
    used = 0;
    discard = false;
}

void USART6_IRQHandler(void)
{
    uint32_t status = USART6->SR;
    uint8_t byte = USART6->DR;
    uint32_t now = DWT->CYCCNT;
    uint32_t gap = now - last_byte;
    uint32_t character_cycles = (SystemCoreClock / uart.Init.BaudRate) * 11U;
    if (used && gap >= frame_cycles + character_cycles) EndFrame();
    else if (used && gap > invalid_gap_cycles + character_cycles) discard = true;
    last_byte = now;
    if (status & (USART_SR_ORE | USART_SR_FE | USART_SR_NE | USART_SR_PE)) discard = true;
    if (used < sizeof(incoming)) incoming[used++] = byte;
    else discard = true;
}

void Modbus_Service(void)
{
    if (!Modbus_Enabled()) return;
    static uint8_t request[256];
    uint8_t reply[32];
    HAL_NVIC_DisableIRQ(USART6_IRQn);
    if (used && DWT->CYCCNT - last_byte >= frame_cycles)
        EndFrame();
    unsigned length = pending_size;
    if (length) memcpy(request, pending, length);
    pending_size = 0;
    HAL_NVIC_EnableIRQ(USART6_IRQn);
    if (length)
    {
        length = Modbus_Reply(request, length, reply, Battery_Millivolts());
        if (length)
        {
            stat_frames++;
            HAL_UART_Transmit(&uart, reply, length, 100);
        }
    }
}
