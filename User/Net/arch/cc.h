#pragma once
#include <stdint.h>
#define LWIP_ERRNO_STDINCLUDE 1
#define LWIP_PLATFORM_DIAG(x) ((void)0)
#define LWIP_PLATFORM_ASSERT(x) do { for (;;) {} } while (0)
uint32_t EthRandom(void);
#define LWIP_RAND() EthRandom()
