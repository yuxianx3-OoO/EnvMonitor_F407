#include "env_image.h"
#include "main.h"
#include <string.h>

__weak void EnvImage_Lock(void) {}
__weak void EnvImage_Unlock(void) {}

static void FlushFlash(void)
{
    uint32_t caches = FLASH->ACR & (FLASH_ACR_DCEN | FLASH_ACR_ICEN);
    FLASH->ACR &= ~caches;
    FLASH->ACR |= FLASH_ACR_DCRST | FLASH_ACR_ICRST;
    FLASH->ACR &= ~(FLASH_ACR_DCRST | FLASH_ACR_ICRST);
    FLASH->ACR |= caches;
}

uint32_t EnvImage_Crc(uint32_t crc, const void *data, size_t size)
{
    static const uint32_t table[] = {
        0, 0x1db71064, 0x3b6e20c8, 0x26d930ac, 0x76dc4190, 0x6b6b51f4,
        0x4db26158, 0x5005713c, 0xedb88320, 0xf00f9344, 0xd6d6a3e8, 0xcb61b38c,
        0x9b64c2b0, 0x86d3d2d4, 0xa00ae278, 0xbdbdf21c
    };
    const uint8_t *bytes = data;
    crc = ~crc;
    while (size--)
    {
        crc ^= *bytes++;
        crc = (crc >> 4) ^ table[crc & 15U];
        crc = (crc >> 4) ^ table[crc & 15U];
    }
    return ~crc;
}

static bool RegionInfo(uint32_t base, uint32_t *first_sector, uint32_t *nb_sectors, uint32_t *region_size)
{
    switch (base)
    {
    case ENV_LOG0_BASE:
        *first_sector = FLASH_SECTOR_2;
        *nb_sectors = 1U;
        *region_size = ENV_LOG_SIZE;
        return true;
    case ENV_LOG1_BASE:
        *first_sector = FLASH_SECTOR_3;
        *nb_sectors = 1U;
        *region_size = ENV_LOG_SIZE;
        return true;
    case ENV_APP_BASE:
        *first_sector = FLASH_SECTOR_5;
        *nb_sectors = 2U;
        *region_size = ENV_IMAGE_SIZE;
        return true;
    case ENV_STAGE_BASE:
        *first_sector = FLASH_SECTOR_7;
        *nb_sectors = 2U;
        *region_size = ENV_IMAGE_SIZE;
        return true;
    case ENV_BACKUP_BASE:
        *first_sector = FLASH_SECTOR_9;
        *nb_sectors = 2U;
        *region_size = ENV_IMAGE_SIZE;
        return true;
    default:
        return false;
    }
}

bool EnvImage_Erase(uint32_t base)
{
    uint32_t first_sector, nb_sectors, region_size;
    if (!RegionInfo(base, &first_sector, &nb_sectors, &region_size))
        return false;
    uint32_t error;
    EnvImage_Lock();
    bool okay = HAL_FLASH_Unlock() == HAL_OK;
    for (uint32_t i = 0; okay && i < nb_sectors; i++)
    {
        FLASH_EraseInitTypeDef erase = {
            .TypeErase = FLASH_TYPEERASE_SECTORS, .VoltageRange = FLASH_VOLTAGE_RANGE_3,
            .Sector = first_sector + i, .NbSectors = 1
        };
        __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_OPERR | FLASH_FLAG_WRPERR |
                               FLASH_FLAG_PGAERR | FLASH_FLAG_PGPERR | FLASH_FLAG_PGSERR);
        IWDG->KR = 0xAAAAU;
        okay = HAL_FLASHEx_Erase(&erase, &error) == HAL_OK;
        IWDG->KR = 0xAAAAU;
    }
    HAL_FLASH_Lock();
    EnvImage_Unlock();
    return okay;
}

bool EnvImage_Write(uint32_t base, uint32_t offset, const void *data, size_t size)
{
    uint32_t first_sector, nb_sectors, region_size;
    if (!RegionInfo(base, &first_sector, &nb_sectors, &region_size) ||
        (offset & 3U) || !data || !size || offset >= region_size || size > region_size - offset)
        return false;
    EnvImage_Lock();
    const uint8_t *bytes = data;
    bool okay = HAL_FLASH_Unlock() == HAL_OK;
    for (size_t index = 0; okay && index < size; index += 4U)
    {
        uint32_t value = UINT32_MAX;
        size_t remaining = size - index;
        memcpy(&value, bytes + index, remaining < 4U ? remaining : 4U);
        uint32_t address = base + offset + index;
        uint32_t previous = *(const volatile uint32_t *)address;
        if (previous != value)
            okay = previous == UINT32_MAX &&
                   HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, address, value) == HAL_OK;
    }
    HAL_FLASH_Lock();
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    FlushFlash();
    __set_PRIMASK(primask);
    okay = okay && memcmp((const void *)(base + offset), bytes, size) == 0;
    EnvImage_Unlock();
    return okay;
}

bool EnvImage_Vectors(uint32_t physical, uint32_t size)
{
    if (size < 8U || size > ENV_IMAGE_SIZE) return false;
    const uint32_t *vector = (const uint32_t *)physical;
    uint32_t stack = vector[0], reset = vector[1];
    return !(stack & 7U) && stack > 0x20000000U && stack <= 0x20020000U &&
           (reset & 1U) && (reset & ~1U) >= ENV_APP_BASE + 8U &&
           (reset & ~1U) < ENV_APP_BASE + size;
}

bool EnvImage_Valid(uint32_t physical, uint32_t size, uint32_t crc)
{
    return EnvImage_Vectors(physical, size) &&
           EnvImage_Crc(0, (const void *)physical, size) == crc;
}

bool EnvImage_Copy(uint32_t destination, uint32_t source, uint32_t size)
{
    if (source == destination ||
        (source != ENV_APP_BASE && source != ENV_STAGE_BASE && source != ENV_BACKUP_BASE) ||
        !size || size > ENV_IMAGE_SIZE || !EnvImage_Erase(destination))
        return false;
    uint8_t data[256];
    for (uint32_t offset = 0; offset < size; offset += sizeof(data))
    {
        size_t count = size - offset;
        if (count > sizeof(data)) count = sizeof(data);
        memcpy(data, (const void *)(source + offset), count);
        if (!EnvImage_Write(destination, offset, data, count)) return false;
        IWDG->KR = 0xAAAAU;
    }
    return true;
}

static bool Scan(EnvImageState *state, uint32_t *base, uint32_t next[2])
{
    static const uint32_t sectors[] = {ENV_LOG0_BASE, ENV_LOG1_BASE};
    bool found = false;
    for (unsigned sector = 0; sector < 2; ++sector)
    {
        next[sector] = 0;
        for (uint32_t offset = 0; offset + sizeof(*state) <= ENV_LOG_SIZE; offset += sizeof(*state))
        {
            const EnvImageState *entry = (const void *)(sectors[sector] + offset);
            if (entry->sequence == UINT32_MAX && entry->commit == UINT32_MAX) break;
            next[sector] = offset + sizeof(*state);
            if (entry->commit != 0U || entry->state > IMAGE_RECOVERY ||
                entry->check != EnvImage_Crc(0, entry, offsetof(EnvImageState, check)))
                continue;
            if (!found || (int32_t)(entry->sequence - state->sequence) > 0)
            {
                *state = *entry;
                *base = sectors[sector];
                found = true;
            }
        }
    }
    return found;
}

bool EnvImage_Load(EnvImageState *state)
{
    uint32_t base, next[2];
    return Scan(state, &base, next);
}

bool EnvImage_Save(EnvImageState *state)
{
    EnvImageState latest;
    uint32_t base = ENV_LOG0_BASE, next[2];
    state->sequence = Scan(&latest, &base, next) ? latest.sequence + 1U : 1U;
    unsigned slot = base == ENV_LOG1_BASE;
    if (next[slot] + sizeof(*state) > ENV_LOG_SIZE)
    {
        slot ^= 1U;
        base = slot ? ENV_LOG1_BASE : ENV_LOG0_BASE;
        if (!EnvImage_Erase(base)) return false;
        next[slot] = 0;
    }
    state->check = EnvImage_Crc(0, state, offsetof(EnvImageState, check));
    state->commit = 0;
    return EnvImage_Write(base, next[slot], state, offsetof(EnvImageState, commit)) &&
           EnvImage_Write(base, next[slot] + offsetof(EnvImageState, commit),
                          &state->commit, sizeof(state->commit));
}

void EnvImage_WatchdogStart(void)
{
    IWDG->KR = 0xCCCCU;
    IWDG->KR = 0x5555U;
    IWDG->PR = 6U;
    IWDG->RLR = 3000U;
    while (IWDG->SR) {}
    IWDG->KR = 0xAAAAU;
}
