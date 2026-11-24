#include "ring_buffer.h"
//current 是"我这次要写哪一格"，next 是"写完之后我会停在哪"。
// 满不满取决于后者——因为一旦写进去，指针就跳到 next 了，而 next 撞上 read_pos 就意味着下一次读会误判
bool RingBuffer_Write(RingBuffer *ring, uint8_t byte)
{
    unsigned int current = ring->write_pos;
    unsigned int next = (current + 1U) % RING_BUFFER_SIZE;

    if (next == ring->read_pos)
    {
        ring->overflow_count++;
        return false;
    }

    ring->data[current] = byte;
    ring->write_pos = next;
    return true;
}

bool RingBuffer_Read(RingBuffer *ring, uint8_t *byte)
{
    unsigned int current = ring->read_pos;

    if (current == ring->write_pos)
    {
        return false;
    }

    *byte = ring->data[current];
    ring->read_pos = (current + 1U) % RING_BUFFER_SIZE;
    return true;
}