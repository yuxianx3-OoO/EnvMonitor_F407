#ifndef BSP_UART_RX_H
#define BSP_UART_RX_H

#include <stdbool.h>
#include <stdint.h>

bool BSP_UartRx_Start(void);
uint16_t BSP_UartRx_Collect(void);
bool BSP_UartRx_Pop(uint8_t *byte);
uint32_t BSP_UartRx_OverflowCount(void);
#endif