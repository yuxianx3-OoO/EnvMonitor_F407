#include "bsp_esp.h"
#include "cmsis_os.h"
#include "main.h"
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

static UART_HandleTypeDef uart;
static uint8_t buffer[2048];
static atomic_uint write_pos, read_pos, lost;
static char input[256];
static size_t used;
static bool truncated;
extern osMessageQueueId_t espCommandQueueHandle;

static bool Init(void)
{
    if (uart.Instance) return true;
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_USART2_CLK_ENABLE();
    GPIO_InitTypeDef pins = {
        .Pin = GPIO_PIN_2 | GPIO_PIN_3, .Mode = GPIO_MODE_AF_PP,
        .Pull = GPIO_PULLUP, .Speed = GPIO_SPEED_FREQ_HIGH, .Alternate = GPIO_AF7_USART2
    };
    HAL_GPIO_Init(GPIOA, &pins);
    uart.Instance = USART2;
    uart.Init.BaudRate = 115200;
    uart.Init.WordLength = UART_WORDLENGTH_8B;
    uart.Init.StopBits = UART_STOPBITS_1;
    uart.Init.Mode = UART_MODE_TX_RX;
    uart.Init.OverSampling = UART_OVERSAMPLING_16;
    if (HAL_UART_Init(&uart) != HAL_OK)
    {
        uart.Instance = NULL;
        return false;
    }
    __HAL_UART_CLEAR_OREFLAG(&uart);
    HAL_NVIC_SetPriority(USART2_IRQn, 6, 0);
    HAL_NVIC_EnableIRQ(USART2_IRQn);
    __HAL_UART_ENABLE_IT(&uart, UART_IT_RXNE);
    return true;
}

void USART2_IRQHandler(void)
{
    uint32_t status = USART2->SR;
    uint8_t byte = USART2->DR;
    unsigned position = write_pos;
    unsigned next = (position + 1U) % sizeof(buffer);
    if (next == read_pos || (status & (USART_SR_ORE | USART_SR_FE | USART_SR_NE)))
        lost++;
    else if (status & USART_SR_RXNE)
    {
        buffer[position] = byte;
        write_pos = next;
    }
}

static bool Byte(uint8_t *byte, uint32_t start, uint32_t timeout)
{
    do
    {
        unsigned position = read_pos;
        if (position != write_pos)
        {
            *byte = buffer[position];
            read_pos = (position + 1U) % sizeof(buffer);
            return true;
        }
        if (!timeout) break;
        osDelay(1);
    } while (HAL_GetTick() - start < timeout);
    return false;
}

bool Esp_ReadLine(char *line, size_t size, uint32_t timeout)
{
    uint32_t start = HAL_GetTick();
    uint8_t byte;
    while (HAL_GetTick() - start <= timeout && Byte(&byte, start, timeout))
    {
        if (byte == '\r') continue;
        if (byte == '\n' || (byte == '>' && !used))
        {
            if (byte == '>') input[used++] = '>';
            bool complete = used && used < size && !truncated;
            if (complete)
            {
                memcpy(line, input, used);
                line[used] = 0;
            }
            used = 0;
            truncated = false;
            if (complete) return true;
        }
        else if (used < sizeof(input) && (used || byte != ' '))
            input[used++] = byte;
        else if (used == sizeof(input)) truncated = true;
    }
    return false;
}

static bool Transmit(const void *data, size_t size)
{
    return Init() && HAL_UART_Transmit(&uart, (const uint8_t *)data, size, 300) == HAL_OK;
}

static bool Start(const char *command)
{
    char line[256];
    int length = snprintf(line, sizeof(line), "%s\r\n", command);
    return length > 0 && (size_t)length < sizeof(line) && Transmit(line, length);
}

static bool Await(const char *expected, uint32_t timeout, unsigned previous)
{
    char line[256];
    uint32_t start = HAL_GetTick();
    while (HAL_GetTick() - start < timeout && lost == previous)
    {
        if (!Esp_ReadLine(line, sizeof(line), 20)) continue;
        Esp_OnLine(line);
        if (!strcmp(line, expected)) return lost == previous;
        if (!strcmp(line, "ERROR") || !strcmp(line, "FAIL") ||
            !strcmp(line, "SEND FAIL") || !strncmp(line, "+MQTTPUB:FAIL", 13))
            return false;
    }
    return false;
}

bool Esp_Command(const char *command, const char *expected, uint32_t timeout)
{
    unsigned previous = lost;
    return Start(command) && Await(expected, timeout, previous);
}

bool Esp_Send(const char *command, const void *data, size_t size, const char *expected)
{
    unsigned previous = lost;
    return Esp_Command(command, ">", 3000) && Transmit(data, size) &&
           Await(expected, 10000, previous);
}

bool Esp_Receive(void *data, size_t capacity, size_t *received)
{
    char command[40];
    snprintf(command, sizeof(command), "AT+CIPRECVDATA=%u", (unsigned)capacity);
    unsigned previous = lost;
    if (!Start(command)) return false;
    const char prefix[] = "+CIPRECVDATA:";
    char header[96];
    size_t length = 0;
    uint32_t start = HAL_GetTick();
    uint8_t byte;
    while (HAL_GetTick() - start < 2000U && Byte(&byte, start, 2000U))
    {
        if (byte == '\r') continue;
        if (byte == '\n')
        {
            header[length] = 0;
            if (!strcmp(header, "ERROR")) return false;
            Esp_OnLine(header);
            length = 0;
            continue;
        }
        if (byte == ',' && length > sizeof(prefix) - 1U &&
            !memcmp(header, prefix, sizeof(prefix) - 1U))
        {
            size_t count = 0;
            for (size_t index = sizeof(prefix) - 1U; index < length; index++)
            {
                if (header[index] < '0' || header[index] > '9') return false;
                count = count * 10U + (unsigned)(header[index] - '0');
                if (count > capacity) return false;
            }
            for (size_t index = 0; index < count; index++)
                if (!Byte((uint8_t *)data + index, start, 2000U)) return false;
            *received = count;
            return Await("OK", 1000, previous);
        }
        if (length < sizeof(header) - 1U) header[length++] = (char)byte;
    }
    return false;
}

bool Esp_CheckAt(void)
{
    return Esp_Command("AT", "OK", 500);
}

bool Esp_Queue(const EspRequest *request)
{
    return osMessageQueuePut(espCommandQueueHandle, request, 0, 0) == osOK;
}
//从消息队列中取出 AT 命令请求，执行命令，进行失败重试，并通过回调函数通知执行结果
void Esp_Service(void)
{
    EspRequest request;
    if (osMessageQueueGet(espCommandQueueHandle, &request, NULL, 0) != osOK) return;
    bool success = false;
    for (unsigned attempt = 0; attempt <= request.retries && !success; attempt++)
    {
        success = Esp_Command(request.command, request.expected, request.timeout);
        if (!success && attempt < request.retries) osDelay(50);
    }
    if (request.complete) request.complete(success);
}
