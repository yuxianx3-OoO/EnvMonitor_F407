#ifndef RING_BUFFER_H
#define RING_BUFFER_H

#include <stdbool.h>
#include <stdint.h>


#define RING_BUFFER_SIZE 256U

typedef struct
{
    uint8_t data[RING_BUFFER_SIZE];
    uint16_t write_pos;
    uint16_t read_pos;
    uint32_t overflow_count;
} RingBuffer;

bool RingBuffer_Write(RingBuffer *ring, uint8_t byte);
bool RingBuffer_Read(RingBuffer *ring, uint8_t *byte);

#endif