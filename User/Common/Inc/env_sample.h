#ifndef ENV_SAMPLE_H
#define ENV_SAMPLE_H

#include <stdint.h>

typedef struct
{
    uint32_t tick;
    uint32_t voltage;
    int32_t temperature;
    int32_t humidity;
    uint32_t light;
    uint32_t pressure;
    uint32_t tvoc;
    uint32_t valid;
    char lines[4][80];
} EnvSample;

#endif
