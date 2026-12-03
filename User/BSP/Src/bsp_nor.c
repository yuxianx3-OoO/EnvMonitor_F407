#include "bsp_nor.h"
#include "main.h"
#include "env_image.h"
#include "env_config.h"
#include <string.h>

#define NOR_BASE 0xFFE000U
#define NOR_SECTOR 4096U
#define NOR_MAGIC 0x454E4C31U

typedef struct { uint32_t magic, serial, voltage, tick, check; } Entry;
#define ENTRY_SIZE 32U
#define ENTRY_COUNT (2U * NOR_SECTOR / ENTRY_SIZE)

static void Select(bool selected)
{
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_14, selected ? GPIO_PIN_RESET : GPIO_PIN_SET);
}

static bool Byte(uint8_t send, uint8_t *received)
{
    uint32_t start = HAL_GetTick();
    while (!(SPI1->SR & SPI_SR_TXE))
        if (HAL_GetTick() - start > 2U) return false;
    *(__IO uint8_t *)&SPI1->DR = send;
    while (!(SPI1->SR & SPI_SR_RXNE))
        if (HAL_GetTick() - start > 2U) return false;
    *received = *(__IO uint8_t *)&SPI1->DR;
    return true;
}

static bool Transfer(uint8_t command, int32_t address, const uint8_t *input, uint8_t *output, unsigned length)
{
    uint8_t response;
    Select(true);
    bool ok = Byte(command, &response);
    if (address >= 0)
        for (int shift = 16; ok && shift >= 0; shift -= 8)
            ok = Byte((uint32_t)address >> shift, &response);
    for (unsigned index = 0; ok && index < length; index++)
    {
        ok = Byte(input ? input[index] : 0xFF, &response);
        if (ok && output) output[index] = response;
    }
    Select(false);
    return ok;
}

uint32_t Nor_Id(void)
{
    static bool initialized;
    if (!initialized)
    {
        __HAL_RCC_GPIOB_CLK_ENABLE();
        __HAL_RCC_GPIOG_CLK_ENABLE();
        __HAL_RCC_SPI1_CLK_ENABLE();
        GPIO_InitTypeDef pins = {.Mode = GPIO_MODE_OUTPUT_PP, .Speed = GPIO_SPEED_FREQ_HIGH};
        pins.Pin = GPIO_PIN_7;
        HAL_GPIO_WritePin(GPIOG, pins.Pin, GPIO_PIN_SET);
        HAL_GPIO_Init(GPIOG, &pins);
        pins.Pin = GPIO_PIN_14;
        Select(false);
        HAL_GPIO_Init(GPIOB, &pins);
        pins.Pin = GPIO_PIN_3 | GPIO_PIN_4 | GPIO_PIN_5;
        pins.Mode = GPIO_MODE_AF_PP;
        pins.Alternate = GPIO_AF5_SPI1;
        HAL_GPIO_Init(GPIOB, &pins);
        SPI1->CR1 = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI | SPI_CR1_BR_1 | SPI_CR1_SPE;
        initialized = true;
    }
    uint8_t id[3];
    return Transfer(0x9F, -1, NULL, id, 3) ? ((uint32_t)id[0] << 16 | id[1] << 8 | id[2]) : 0;
}

static bool Ready(uint32_t timeout)
{
    uint8_t status;
    uint32_t start = HAL_GetTick();
    do
    {
        if (!Transfer(5, -1, NULL, &status, 1)) return false;
        if (!(status & 1U)) return true;
    } while (HAL_GetTick() - start < timeout);
    return false;
}

static bool Scan(int *latest, Entry *last)
{
    uint32_t id = Nor_Id();
    if ((id & 255U) != 0x18 || (id >> 16) == 0 || (id >> 16) == 255 || !Ready(500)) return false;
    *latest = -1;
    for (unsigned index = 0; index < ENTRY_COUNT; index++)
    {
        uint8_t bytes[ENTRY_SIZE];
        Entry entry;
        if (!Transfer(3, NOR_BASE + index * ENTRY_SIZE, NULL, bytes, sizeof(bytes))) return false;
        memcpy(&entry, bytes, sizeof(entry));
        unsigned first_unused = entry.magic == UINT32_MAX ? 0 : sizeof(entry);
        for (unsigned pos = first_unused; pos < sizeof(bytes); pos++)
            if (bytes[pos] != 255U) return false;
        if (entry.magic == UINT32_MAX) continue;
        if (entry.magic != NOR_MAGIC) return false;
        if (entry.check != ~(entry.magic ^ entry.serial ^ entry.voltage ^ entry.tick)) continue;
        if (*latest < 0 || (int32_t)(entry.serial - last->serial) > 0)
        {
            *latest = (int)index;
            *last = entry;
        }
    }
    return true;
}

bool Nor_Last(uint32_t *millivolts, uint32_t *uptime)
{
    int latest;
    Entry last = {0};
    if (!Scan(&latest, &last) || latest < 0) return false;
    *millivolts = last.voltage;
    *uptime = last.tick;
    return true;
}

bool Nor_Append(uint32_t millivolts, uint32_t uptime)
{
    int latest;
    Entry last = {0};
    if (!Scan(&latest, &last)) return false;
    unsigned index = (unsigned)(latest + 1) % ENTRY_COUNT;
    uint32_t address = NOR_BASE + index * ENTRY_SIZE;
    if (!(index % (NOR_SECTOR / ENTRY_SIZE)))
    {
        if (!Transfer(6, -1, NULL, NULL, 0) || !Transfer(0x20, address, NULL, NULL, 0) || !Ready(3000))
            return false;
    }
    Entry entry = {NOR_MAGIC, last.serial + 1, millivolts, uptime, 0};
    entry.check = ~(entry.magic ^ entry.serial ^ entry.voltage ^ entry.tick);
    Entry copy;
    return Transfer(6, -1, NULL, NULL, 0) &&
           Transfer(2, address, (const uint8_t *)&entry, NULL, sizeof(entry)) && Ready(50) &&
           Transfer(3, address, NULL, (uint8_t *)&copy, sizeof(copy)) && memcmp(&entry, &copy, sizeof(copy)) == 0;
}

#define OUTBOX_BASE 0xFEE000U
#define OUTBOX_COUNT 256U
#define OUTBOX_SIZE 256U
#define OUTBOX_MAGIC 0x454E5131U

typedef struct
{
    uint32_t magic, seq, length, crc, ack;
    char text[236];
} Outbox;

static uint32_t Address(unsigned index)
{
    return OUTBOX_BASE + index * OUTBOX_SIZE;
}

int Nor_OutboxInspect(void)
{
    if (Nor_Id() != 0xEF4018U || !Ready(500)) return -1;
    int records = 0;
    for (unsigned index = 0; index < OUTBOX_COUNT; index++)
    {
        Outbox entry;
        if (!Transfer(3, Address(index), NULL, (uint8_t *)&entry, sizeof(entry))) return -1;
        const uint8_t *bytes = (const uint8_t *)&entry;
        size_t offset = 0;
        while (offset < sizeof(entry) && bytes[offset] == 0xFFU) offset++;
        if (offset == sizeof(entry)) continue;
        if (entry.magic != OUTBOX_MAGIC || !entry.length || entry.length >= sizeof(entry.text) ||
            entry.crc != EnvImage_Crc(entry.seq, entry.text, entry.length)) return -2;
        if (entry.ack != 0) records++;
    }
    return records;
}

static bool Program(uint32_t address, const void *data, size_t size)
{
    return Transfer(6, -1, NULL, NULL, 0) &&
           Transfer(2, (int32_t)address, data, NULL, size) && Ready(50);
}

static bool OutboxScan(int *latest, int *oldest, uint32_t *sequence)
{
    *latest = -1;
    *oldest = -1;
    *sequence = 0;
    if (!ENV_ALLOW_NOR_OUTBOX || (Nor_Id() & 0xFFU) != 0x18U || !Ready(500)) return false;
    uint32_t earliest = 0;
    for (unsigned index = 0; index < OUTBOX_COUNT; index++)
    {
        Outbox entry;
        if (!Transfer(3, Address(index), NULL, (uint8_t *)&entry, sizeof(entry))) return false;
        if (entry.magic != OUTBOX_MAGIC || !entry.length || entry.length >= sizeof(entry.text) ||
            entry.crc != EnvImage_Crc(entry.seq, entry.text, entry.length)) continue;
        if (*latest < 0 || (int32_t)(entry.seq - *sequence) > 0)
        {
            *latest = (int)index;
            *sequence = entry.seq;
        }
        if (entry.ack != 0 && (*oldest < 0 || (int32_t)(entry.seq - earliest) < 0))
        {
            earliest = entry.seq;
            *oldest = (int)index;
        }
    }
    return true;
}

bool Nor_OutboxPut(const char *payload, size_t size)
{
    static bool authorized;
    if (!ENV_ALLOW_NOR_OUTBOX) return false;
    if (!authorized)
    {
        if (Nor_OutboxInspect() < 0) return false;
        authorized = true;
    }
    Outbox entry;
    int latest, oldest;
    uint32_t sequence;
    if (!size || size >= sizeof(entry.text) || !OutboxScan(&latest, &oldest, &sequence)) return false;
    unsigned index = (unsigned)(latest + 1) % OUTBOX_COUNT;
    for (unsigned attempt = 0; attempt < OUTBOX_COUNT; attempt++, index = (index + 1U) % OUTBOX_COUNT)
    {
        if (latest >= 0 && index == (unsigned)latest) return false;
        if (oldest >= 0 && index == (unsigned)oldest) return false;
        if (!(index % (NOR_SECTOR / OUTBOX_SIZE)))
        {
            if (oldest >= 0 && (unsigned)oldest / (NOR_SECTOR / OUTBOX_SIZE) ==
                                index / (NOR_SECTOR / OUTBOX_SIZE)) return false;
            if (!Transfer(6, -1, NULL, NULL, 0) || !Transfer(0x20, Address(index), NULL, NULL, 0) ||
                !Ready(3000)) return false;
        }
        uint8_t raw[OUTBOX_SIZE];
        if (!Transfer(3, Address(index), NULL, raw, sizeof(raw))) return false;
        unsigned pos = 0;
        while (pos < sizeof(raw) && raw[pos] == 0xFFU) pos++;
        if (pos == sizeof(raw)) break;
        if (attempt == OUTBOX_COUNT - 1U) return false;
    }
    memset(&entry, 0xFF, sizeof(entry));
    entry.seq = sequence + 1U;
    entry.length = size;
    memcpy(entry.text, payload, size);
    entry.crc = EnvImage_Crc(entry.seq, entry.text, size);
    uint32_t magic = OUTBOX_MAGIC;
    return Program(Address(index) + 4U, (const uint8_t *)&entry + 4U, 16U + size) &&
           Program(Address(index), &magic, sizeof(magic));
}

bool Nor_OutboxGet(char *payload, size_t capacity, uint32_t *token)
{
    int latest, oldest;
    uint32_t sequence;
    Outbox entry;
    if (!OutboxScan(&latest, &oldest, &sequence) || oldest < 0 ||
        !Transfer(3, Address((unsigned)oldest), NULL, (uint8_t *)&entry, sizeof(entry)) ||
        entry.length >= capacity)
        return false;
    memcpy(payload, entry.text, entry.length);
    payload[entry.length] = 0;
    *token = (uint32_t)oldest;
    return true;
}

bool Nor_OutboxAck(uint32_t token)
{
    uint32_t ack = 0;
    return ENV_ALLOW_NOR_OUTBOX && token < OUTBOX_COUNT &&
           Program(Address(token) + offsetof(Outbox, ack), &ack, sizeof(ack));
}
