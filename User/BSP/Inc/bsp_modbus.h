#ifndef BSP_MODBUS_H
#define BSP_MODBUS_H
#include <stdbool.h>
#include <stdint.h>
bool Modbus_Enable(void);
bool Modbus_Configure(uint32_t baud, uint8_t address);
void Modbus_Service(void);
bool Modbus_Enabled(void);
uint32_t Modbus_GetBaud(void);
uint8_t Modbus_GetAddress(void);
void Modbus_GetStats(uint32_t *frames, uint32_t *errors);
#endif
