#ifndef ENV_IMAGE_H
#define ENV_IMAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ENV_APP_BASE    0x08020000U
#define ENV_STAGE_BASE  0x08060000U
#define ENV_BACKUP_BASE 0x080A0000U
#define ENV_IMAGE_SIZE  0x40000U
#define ENV_LOG0_BASE   0x08008000U
#define ENV_LOG1_BASE   0x0800C000U
#define ENV_LOG_SIZE    0x4000U

enum { IMAGE_CONFIRMED, IMAGE_RECEIVING, IMAGE_STAGED, IMAGE_COPYING,
       IMAGE_TRIAL, IMAGE_RESTORE, IMAGE_RECOVERY };

typedef struct
{
    uint32_t sequence, state, failures;
    uint32_t current_version, current_size, current_crc;
    uint32_t next_version, next_size, next_crc;
    uint32_t received, package_crc;
    uint32_t check, commit;
} EnvImageState;

uint32_t EnvImage_Crc(uint32_t crc, const void *data, size_t size);
bool EnvImage_Valid(uint32_t physical, uint32_t size, uint32_t crc);
bool EnvImage_Vectors(uint32_t physical, uint32_t size);
bool EnvImage_Erase(uint32_t base);
bool EnvImage_Write(uint32_t base, uint32_t offset, const void *data, size_t size);
bool EnvImage_Copy(uint32_t destination, uint32_t source, uint32_t size);
bool EnvImage_Load(EnvImageState *state);
bool EnvImage_Save(EnvImageState *state);
void EnvImage_WatchdogStart(void);
void EnvImage_Lock(void);
void EnvImage_Unlock(void);

#endif
