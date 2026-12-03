#ifndef BSP_ESP_H
#define BSP_ESP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

bool Esp_CheckAt(void);
bool Esp_Command(const char *command, const char *expected, uint32_t timeout);
bool Esp_Send(const char *command, const void *data, size_t size, const char *expected);
bool Esp_ReadLine(char *line, size_t size, uint32_t timeout);
bool Esp_Receive(void *data, size_t capacity, size_t *received);
void Esp_OnLine(const char *line);
typedef struct
{
    const char *command;
    const char *expected;
    uint32_t timeout;
    unsigned retries;
    void (*complete)(bool);
} EspRequest;
bool Esp_Queue(const EspRequest *request);
void Esp_Service(void);

#endif
