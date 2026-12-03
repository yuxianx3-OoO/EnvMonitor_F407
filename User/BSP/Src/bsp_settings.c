#include "bsp_settings.h"
#include "env_image.h"
#include "main.h"
#include <stddef.h>

#define SETTINGS_MAGIC 0x454E5601U
#define SETTINGS_MAGIC_V2 0x454E5602U

typedef struct
{
    uint32_t magic;
    uint32_t generation;
    uint32_t level;
    uint32_t check;
    uint32_t commit;
    uint32_t threshold;
} Settings;

static const uintptr_t addresses[] = {0x080C0000U, 0x080E0000U};

static const Settings *Slot(unsigned index)
{
    return (const Settings *)addresses[index];
}

static bool Valid(const Settings *slot)
{
    if (slot->commit != 0 || slot->level > 3) return false;
    uint32_t check = slot->magic ^ slot->generation ^ slot->level;
    if (slot->magic == SETTINGS_MAGIC_V2 && slot->threshold <= UINT16_MAX)
        check ^= slot->threshold;
    else if (slot->magic != SETTINGS_MAGIC) return false;
    return slot->check == ~check;
}

static int Latest(void)
{
    if (!Valid(Slot(0))) return Valid(Slot(1)) ? 1 : -1;
    if (!Valid(Slot(1))) return 0;
    return (int32_t)(Slot(1)->generation - Slot(0)->generation) > 0;
}

uint32_t Settings_LoadLevel(uint32_t fallback)
{
    int index = Latest();
    return index < 0 ? fallback : Slot(index)->level;
}

static bool Save(uint32_t level, uint32_t threshold, int active)
{
    if (level > 3) return false;
    if (active >= 0 && Slot(active)->magic == SETTINGS_MAGIC_V2 &&
        Slot(active)->level == level && Slot(active)->threshold == threshold) return true;
    unsigned target = active == 0 ? 1 : 0;
    uint32_t generation = active < 0 ? 1U : Slot(active)->generation + 1U;
    uint32_t words[] = {SETTINGS_MAGIC_V2, generation, level,
                        ~(SETTINGS_MAGIC_V2 ^ generation ^ level ^ threshold)};
    FLASH_EraseInitTypeDef erase = {
        .TypeErase = FLASH_TYPEERASE_SECTORS, .VoltageRange = FLASH_VOLTAGE_RANGE_3,
        .Sector = target ? FLASH_SECTOR_11 : FLASH_SECTOR_10, .NbSectors = 1
    };
    uint32_t error;
    if (HAL_FLASH_Unlock() != HAL_OK) return false;
    bool ok = HAL_FLASHEx_Erase(&erase, &error) == HAL_OK;
    for (unsigned index = 0; ok && index < sizeof(words) / sizeof(words[0]); index++)
        ok = HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, addresses[target] + 4U * index, words[index]) == HAL_OK;
    if (ok) ok = HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, addresses[target] + offsetof(Settings, threshold),
                                   threshold) == HAL_OK;
    if (ok) ok = HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, addresses[target] + offsetof(Settings, commit),
                                   0) == HAL_OK;
    HAL_FLASH_Lock();
    return ok && Valid(Slot(target)) && Slot(target)->generation == generation && Slot(target)->level == level;
}

uint16_t Settings_LoadThreshold(void)
{
    int active = Latest();
    return active >= 0 && Slot(active)->magic == SETTINGS_MAGIC_V2 ? Slot(active)->threshold : 500U;
}

bool Settings_SaveLevel(uint32_t level)
{
    EnvImage_Lock();
    bool okay = Save(level, Settings_LoadThreshold(), Latest());
    EnvImage_Unlock();
    return okay;
}

bool Settings_SaveThreshold(uint16_t threshold)
{
    EnvImage_Lock();
    bool okay = Save(Settings_LoadLevel(3), threshold, Latest());
    EnvImage_Unlock();
    return okay;
}
