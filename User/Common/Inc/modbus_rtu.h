#ifndef MODBUS_RTU_H
#define MODBUS_RTU_H
#include <stddef.h>
#include <stdint.h>

size_t Modbus_Reply(const uint8_t *request, size_t size, uint8_t reply[32], uint16_t voltage);
void Modbus_SetAddress(uint8_t address);
void Modbus_SetTelemetry(const uint16_t values[10]);

#endif
