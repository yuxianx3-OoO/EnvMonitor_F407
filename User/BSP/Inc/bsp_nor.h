#ifndef BSP_NOR_H
#define BSP_NOR_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

uint32_t Nor_Id(void);
bool Nor_Append(uint32_t millivolts, uint32_t uptime);
bool Nor_Last(uint32_t *millivolts, uint32_t *uptime);
bool Nor_OutboxPut(const char *payload, size_t size);
bool Nor_OutboxGet(char *payload, size_t capacity, uint32_t *token);
bool Nor_OutboxAck(uint32_t token);
int Nor_OutboxInspect(void);

#endif
