#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t phy_id, link_mbps, rx, tx, drops, http_status, reports, stack_words;
} EthStats;
extern volatile EthStats eth_stats;
void EthInit(void);
bool EthPoll(void);
bool EthRequest(const char *host, uint16_t port, const char *request, size_t size);
bool EthRead(void *dst, size_t capacity, size_t *got);
void EthClose(void);
