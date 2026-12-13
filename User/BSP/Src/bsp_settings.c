#include "bsp_settings.h"
#include "env_image.h"
#include "main.h"
#include <stddef.h>
#include <string.h>

#define SETTINGS_MAGIC_V1 0x454E5601U
#define SETTINGS_MAGIC_V2 0x454E5602U
#define SETTINGS_MAGIC_V3 0x454E5603U
#define SETTINGS_VERSION  3U

typedef struct
{
    uint32_t magic;
    uint32_t generation;
    uint32_t level;
    uint32_t check;
    uint32_t commit;
    uint32_t threshold;
} SettingsLegacy;

typedef struct
{
    uint32_t magic;
    uint32_t generation;
    uint16_t version;
    uint16_t size;
    AppConfig config;
    uint32_t crc;
    uint32_t commit;
} SettingsV3;

static const uintptr_t addresses[2] = {0x08010000U, 0x080E0000U};
static const uint32_t sectors[2] = {FLASH_SECTOR_4, FLASH_SECTOR_11};

static AppConfig cached_cfg;
static bool cache_valid;

static void FlushFlashCache(void)
{
    uint32_t caches = FLASH->ACR & (FLASH_ACR_DCEN | FLASH_ACR_ICEN);
    FLASH->ACR &= ~caches;
    FLASH->ACR |= FLASH_ACR_DCRST | FLASH_ACR_ICRST;
    FLASH->ACR &= ~(FLASH_ACR_DCRST | FLASH_ACR_ICRST);
    FLASH->ACR |= caches;
}

static bool ValidBaud(uint32_t baud)
{
    return baud == 4800U || baud == 9600U || baud == 19200U ||
           baud == 38400U || baud == 115200U;
}

static bool ValidTimeout(uint16_t s)
{
    return s == 0U || s == 30U || s == 60U || s == 300U;
}

void Settings_Defaults(AppConfig *cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    cfg->tvoc_threshold = SETTINGS_TVOC_DEFAULT;
    cfg->log_level = SETTINGS_LOG_DEFAULT;
    cfg->modbus_address = SETTINGS_MB_ADDR_DEF;
    cfg->modbus_baud = SETTINGS_MB_BAUD_DEF;
    cfg->screen_timeout_s = SETTINGS_SCREEN_DEF_S;
    cfg->touch_calib.valid = 0U;
}

static void Sanitize(AppConfig *cfg)
{
    if (cfg->tvoc_threshold < SETTINGS_TVOC_MIN) cfg->tvoc_threshold = SETTINGS_TVOC_MIN;
    if (cfg->tvoc_threshold > SETTINGS_TVOC_MAX) cfg->tvoc_threshold = SETTINGS_TVOC_MAX;
    if (cfg->log_level > 3U) cfg->log_level = SETTINGS_LOG_DEFAULT;
    if (cfg->modbus_address < 1U || cfg->modbus_address > 247U) cfg->modbus_address = SETTINGS_MB_ADDR_DEF;
    if (!ValidBaud(cfg->modbus_baud)) cfg->modbus_baud = SETTINGS_MB_BAUD_DEF;
    if (!ValidTimeout(cfg->screen_timeout_s)) cfg->screen_timeout_s = SETTINGS_SCREEN_DEF_S;
    if (cfg->ags_zero_r0 == 0xFFFFU) cfg->ags_zero_r0 = 0U;
}

static bool ValidV3(const SettingsV3 *slot)
{
    if (slot->magic != SETTINGS_MAGIC_V3 || slot->commit != 0U) return false;
    if (slot->version != SETTINGS_VERSION || slot->size != sizeof(SettingsV3)) return false;
    uint32_t expected = EnvImage_Crc(0U, slot, offsetof(SettingsV3, crc));
    return slot->crc == expected;
}

static bool ValidLegacy(const SettingsLegacy *slot)
{
    if (slot->commit != 0U || slot->level > 3U) return false;
    uint32_t check = slot->magic ^ slot->generation ^ slot->level;
    if (slot->magic == SETTINGS_MAGIC_V2 && slot->threshold <= UINT16_MAX)
        check ^= slot->threshold;
    else if (slot->magic != SETTINGS_MAGIC_V1)
        return false;
    return slot->check == ~check;
}

static bool SlotValid(unsigned index, uint32_t *generation)
{
    const SettingsV3 *v3 = (const SettingsV3 *)addresses[index];
    if (ValidV3(v3))
    {
        if (generation) *generation = v3->generation;
        return true;
    }
    const SettingsLegacy *leg = (const SettingsLegacy *)addresses[index];
    if (ValidLegacy(leg))
    {
        if (generation) *generation = leg->generation;
        return true;
    }
    return false;
}

static int LatestSlot(uint32_t *generation)
{
    uint32_t g0 = 0U, g1 = 0U;
    bool ok0 = SlotValid(0U, &g0);
    bool ok1 = SlotValid(1U, &g1);
    if (!ok0)
    {
        if (ok1 && generation) *generation = g1;
        return ok1 ? 1 : -1;
    }
    if (!ok1)
    {
        if (generation) *generation = g0;
        return 0;
    }
    if ((int32_t)(g1 - g0) > 0)
    {
        if (generation) *generation = g1;
        return 1;
    }
    if (generation) *generation = g0;
    return 0;
}

static void LoadFromFlash(AppConfig *cfg)
{
    Settings_Defaults(cfg);
    int idx = LatestSlot(NULL);
    if (idx < 0) return;

    const SettingsV3 *v3 = (const SettingsV3 *)addresses[idx];
    if (ValidV3(v3))
    {
        *cfg = v3->config;
        Sanitize(cfg);
        return;
    }
    const SettingsLegacy *leg = (const SettingsLegacy *)addresses[idx];
    if (ValidLegacy(leg))
    {
        cfg->log_level = (uint8_t)leg->level;
        if (leg->magic == SETTINGS_MAGIC_V2)
            cfg->tvoc_threshold = (uint16_t)leg->threshold;
        Sanitize(cfg);
    }
}

void Settings_Get(AppConfig *cfg)
{
    if (!cfg) return;
    if (!cache_valid)
    {
        LoadFromFlash(&cached_cfg);
        cache_valid = true;
    }
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    *cfg = cached_cfg;
    __set_PRIMASK(primask);
}

bool Settings_Put(const AppConfig *cfg)
{
    if (!cfg) return false;
    AppConfig clean = *cfg;
    Sanitize(&clean);

    EnvImage_Lock();

    uint32_t cur_gen = 0U;
    int active = LatestSlot(&cur_gen);
    if (active >= 0)
    {
        const SettingsV3 *cur = (const SettingsV3 *)addresses[active];
        if (ValidV3(cur) && memcmp(&cur->config, &clean, sizeof(AppConfig)) == 0)
        {
            uint32_t primask = __get_PRIMASK();
            __disable_irq();
            cached_cfg = clean;
            cache_valid = true;
            __set_PRIMASK(primask);
            EnvImage_Unlock();
            return true;
        }
    }

    unsigned target = (active == 0) ? 1U : 0U;
    SettingsV3 record;
    memset(&record, 0, sizeof(record));
    record.magic = SETTINGS_MAGIC_V3;
    record.generation = (active < 0) ? 1U : (cur_gen + 1U);
    record.version = SETTINGS_VERSION;
    record.size = (uint16_t)sizeof(SettingsV3);
    record.config = clean;
    record.crc = EnvImage_Crc(0U, &record, offsetof(SettingsV3, crc));
    record.commit = 0U;

    FLASH_EraseInitTypeDef erase = {
        .TypeErase = FLASH_TYPEERASE_SECTORS,
        .VoltageRange = FLASH_VOLTAGE_RANGE_3,
        .Sector = sectors[target],
        .NbSectors = 1U
    };
    uint32_t error = 0U;
    bool ok = HAL_FLASH_Unlock() == HAL_OK;
    if (ok)
    {
        __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_OPERR | FLASH_FLAG_WRPERR |
                               FLASH_FLAG_PGAERR | FLASH_FLAG_PGPERR | FLASH_FLAG_PGSERR);
        IWDG->KR = 0xAAAAU;
        ok = HAL_FLASHEx_Erase(&erase, &error) == HAL_OK;
        IWDG->KR = 0xAAAAU;
    }

    const uint32_t *words = (const uint32_t *)&record;
    size_t commit_words = offsetof(SettingsV3, commit) / sizeof(uint32_t);
    for (size_t i = 0; ok && i < commit_words; i++)
    {
        ok = HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD,
                               addresses[target] + (uint32_t)(i * 4U),
                               words[i]) == HAL_OK;
    }
    if (ok)
    {
        ok = HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD,
                               addresses[target] + (uint32_t)offsetof(SettingsV3, commit),
                               0U) == HAL_OK;
    }
    HAL_FLASH_Lock();

    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    FlushFlashCache();
    __set_PRIMASK(primask);

    const SettingsV3 *written = (const SettingsV3 *)addresses[target];
    ok = ok && ValidV3(written) && written->generation == record.generation;
    if (ok)
    {
        primask = __get_PRIMASK();
        __disable_irq();
        cached_cfg = clean;
        cache_valid = true;
        __set_PRIMASK(primask);
    }

    EnvImage_Unlock();
    return ok;
}

bool Settings_ResetDefaults(void)
{
    AppConfig def;
    Settings_Defaults(&def);
    /* Preserve valid touch calibration across factory reset so screen stays usable */
    AppConfig cur;
    Settings_Get(&cur);
    if (cur.touch_calib.valid)
        def.touch_calib = cur.touch_calib;
    return Settings_Put(&def);
}

uint32_t Settings_LoadLevel(uint32_t fallback)
{
    (void)fallback;
    AppConfig cfg;
    Settings_Get(&cfg);
    return cfg.log_level;
}

bool Settings_SaveLevel(uint32_t level)
{
    if (level > 3U) return false;
    AppConfig cfg;
    Settings_Get(&cfg);
    cfg.log_level = (uint8_t)level;
    return Settings_Put(&cfg);
}

uint16_t Settings_LoadThreshold(void)
{
    AppConfig cfg;
    Settings_Get(&cfg);
    return cfg.tvoc_threshold;
}

bool Settings_SaveThreshold(uint16_t threshold)
{
    AppConfig cfg;
    Settings_Get(&cfg);
    cfg.tvoc_threshold = threshold;
    return Settings_Put(&cfg);
}
