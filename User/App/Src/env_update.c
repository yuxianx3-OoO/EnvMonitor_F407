#include "env_update.h"
#include "env_config.h"
#include "env_image.h"
#include "bsp_esp.h"
#include "display.h"
#include "main.h"
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { UPDATE_IDLE, UPDATE_WAIT, UPDATE_RECEIVE, UPDATE_VERIFY, UPDATE_FAILED, UPDATE_TRIAL };
typedef struct { uint32_t magic, version, base, size, crc, check; } Package;
static atomic_uint phase, percent, request, watchdog, healthy;
static uint8_t chunk[1024];
static uint8_t ahead[192];
static size_t ahead_pos, ahead_size;
static const uint32_t package_magic = 0x31564E45U;
static uint32_t trial_since;
static unsigned download_failures;
static uint32_t expected_version, expected_size, expected_crc;

static bool CanRequest(void)
{
    return ENV_OTA_HOST[0] && (ENV_OTA_TLS || ENV_OTA_ALLOW_HTTP) &&
           phase != UPDATE_WAIT && phase != UPDATE_RECEIVE &&
           phase != UPDATE_VERIFY && phase != UPDATE_TRIAL && !request;
}

bool EnvUpdate_Request(void)
{
    if (!CanRequest()) return false;
    expected_version = 0;
    request = 1;
    return true;
}

bool EnvUpdate_Notify(const char *manifest)
{
    if (!CanRequest()) return false;
    unsigned long version, size, crc;
    char url[128], configured[128], extra;
    if (sscanf(manifest, "%lu %lu %lx %127s %c", &version, &size, &crc, url, &extra) != 4 ||
        version <= ENV_FW_VERSION || size < 512U || size > ENV_IMAGE_SIZE) return false;
    int length = snprintf(configured, sizeof(configured), "%s://%s:%u%s",
                          ENV_OTA_TLS ? "https" : "http", ENV_OTA_HOST, ENV_OTA_PORT, ENV_OTA_PATH);
    if (length <= 0 || (size_t)length >= sizeof(configured) || strcmp(configured, url)) return false;
    expected_version = version;
    expected_size = size;
    expected_crc = crc;
    request = 1;
    return true;
}

unsigned EnvUpdate_Status(void) { return phase; }
unsigned EnvUpdate_Progress(void) { return percent; }

void EnvUpdate_Heartbeat(void)
{
#if defined(ENV_TEST_TRIAL_NO_FEED)
    if (phase == UPDATE_TRIAL) return;
#endif
    healthy = 1;
    if (watchdog) IWDG->KR = 0xAAAAU;
}

bool EnvUpdate_Draw(void)
{
    static unsigned last, last_percent;
    unsigned current = phase, progress = percent;
    if (current != last || progress != last_percent)
    {
        OtaScreen screen = OTA_IDLE;
        if (current == UPDATE_WAIT || current == UPDATE_RECEIVE) screen = OTA_DOWNLOADING;
        else if (current == UPDATE_VERIFY || current == UPDATE_TRIAL) screen = OTA_VERIFYING;
        else if (current == UPDATE_FAILED) screen = OTA_FAILED;
        Display_Ota(screen, progress, current == UPDATE_FAILED);
        last = current;
        last_percent = progress;
    }
    return current != UPDATE_IDLE && current != UPDATE_TRIAL;
}

static bool Read(void *data, size_t length)
{
    uint32_t start = HAL_GetTick();
    size_t position = ahead_size - ahead_pos;
    if (position > length) position = length;
    memcpy(data, ahead + ahead_pos, position);
    ahead_pos += position;
    while (position < length && HAL_GetTick() - start < 6000U)
    {
        size_t got = 0;
        size_t count = length - position;
        if (count > 256U) count = 256U;
        if (!Esp_Receive((uint8_t *)data + position, count, &got)) return false;
        position += got;
        if (!got) osDelay(70);
    }
    return position == length;
}

static bool Header(uint32_t offset, uint32_t *length, uint32_t *total)
{
    char line[192];
    bool status = false, seen_length = false, seen_range = false;
    *total = 0;
    for (unsigned count = 0; count < 24U; count++)
    {
        size_t used = 0;
        do
        {
            if (used == sizeof(line) - 1U) return false;
            if (ahead_pos == ahead_size)
            {
                uint32_t start = HAL_GetTick();
                ahead_size = ahead_pos = 0;
                while (!ahead_size && HAL_GetTick() - start < 5000U)
                {
                    if (!Esp_Receive(ahead, sizeof(ahead), &ahead_size)) return false;
                    if (!ahead_size) osDelay(70);
                }
                if (!ahead_size) return false;
            }
            line[used] = (char)ahead[ahead_pos++];
        } while (line[used++] != '\n');
        line[used] = 0;
        if (count == 0)
        {
            status = !strncmp(line, offset ? "HTTP/1.1 206 " : "HTTP/1.1 200 ", 13);
            if (!status) return false;
        }
        else if (!strcmp(line, "\r\n"))
        {
            if (!offset) *total = *length;
            return status && seen_length && (!offset || seen_range);
        }
        else if (!strncasecmp(line, "Content-Length:", 15))
        {
            char *end;
            unsigned long value = strtoul(line + 15, &end, 10);
            if (seen_length || strcmp(end, "\r\n") || !value || value > ENV_IMAGE_SIZE + sizeof(Package))
                return false;
            *length = (uint32_t)value;
            seen_length = true;
        }
        else if (!strncasecmp(line, "Content-Range:", 14) && offset)
        {
            unsigned long first, last, size;
            if (sscanf(line + 14, " bytes %lu-%lu/%lu", &first, &last, &size) != 3 ||
                first != offset || last + 1U != size || size > ENV_IMAGE_SIZE + sizeof(Package))
                return false;
            *total = (uint32_t)size;
            seen_range = true;
        }
        else if (!strncasecmp(line, "Transfer-Encoding:", 18)) return false;
    }
    return false;
}

static bool Open(uint32_t offset, uint32_t *length, uint32_t *total)
{
    ahead_size = ahead_pos = 0;
    char command[160], http[224], range[48] = "";
    Esp_Command("AT+CIPCLOSE", "OK", 500);
    if (!Esp_Command("AT+CIPMUX=0", "OK", 800) ||
        !Esp_Command("AT+CIPRECVMODE=1", "OK", 800) ||
        !Esp_Command("AT+CIPDINFO=0", "OK", 800)) return false;
    if (ENV_OTA_TLS)
    {
        if (!Esp_Command("AT+CIPSSLCCONF=2,0,0", "OK", 1000)) return false;
        snprintf(command, sizeof(command), "AT+CIPSSLCCN=\"%s\"", ENV_OTA_HOST);
        if (!Esp_Command(command, "OK", 1000)) return false;
        snprintf(command, sizeof(command), "AT+CIPSSLCSNI=\"%s\"", ENV_OTA_HOST);
        if (!Esp_Command(command, "OK", 1000)) return false;
    }
    snprintf(command, sizeof(command), "AT+CIPSTART=\"%s\",\"%s\",%u",
             ENV_OTA_TLS ? "SSL" : "TCP", ENV_OTA_HOST, ENV_OTA_PORT);
    if (!Esp_Command(command, "OK", 15000)) return false;
    if (offset) snprintf(range, sizeof(range), "Range: bytes=%lu-\r\n", (unsigned long)offset);
    int count = snprintf(http, sizeof(http), "GET %s HTTP/1.1\r\nHost: %s\r\n%sConnection: close\r\n\r\n",
                         ENV_OTA_PATH, ENV_OTA_HOST, range);
    if (count <= 0 || count >= (int)sizeof(http)) return false;
    snprintf(command, sizeof(command), "AT+CIPSEND=%d", count);
    return Esp_Send(command, http, count, "SEND OK") && Header(offset, length, total);
}

static bool Download(EnvImageState *state)
{
    uint32_t length = 0, total = 0;
    if (state->state != IMAGE_RECEIVING)
    {
        Package package;
        if (!Open(0, &length, &total) || length < sizeof(package) ||
            !Read(&package, sizeof(package)) || package.magic != package_magic ||
            package.check != EnvImage_Crc(0, &package, offsetof(Package, check)) ||
            package.base != ENV_APP_BASE || package.size < 512U || package.size > ENV_IMAGE_SIZE ||
            length != package.size + sizeof(package) || package.version <= state->current_version ||
            (expected_version && (package.version != expected_version ||
                                  package.size != expected_size || package.crc != expected_crc)) ||
            (state->failures >= 10U && package.version == state->next_version))
            return false;
        if (package.version != state->next_version) state->failures = 0;
        if (!EnvImage_Erase(ENV_STAGE_BASE)) return false;
        state->state = IMAGE_RECEIVING;
        state->next_version = package.version;
        state->next_crc = package.crc;
        state->next_size = package.size;
        state->package_crc = package.check;
        state->received = 0;
        if (!EnvImage_Save(state)) return false;
    }
    else if (state->received < state->next_size)
    {
        if (expected_version && (state->next_version != expected_version ||
                                 state->next_size != expected_size || state->next_crc != expected_crc))
            return false;
        uint32_t offset = state->received + sizeof(Package);
        if (!Open(offset, &length, &total) ||
            total != state->next_size + sizeof(Package) || length != total - offset) return false;
    }
    phase = UPDATE_RECEIVE;
    while (state->received < state->next_size)
    {
        uint32_t count = state->next_size - state->received;
        if (count > sizeof(chunk)) count = sizeof(chunk);
        if (!Read(chunk, count)) return false;
        if (!EnvImage_Write(ENV_STAGE_BASE, state->received, chunk, count))
        {
            state->state = IMAGE_CONFIRMED;
            EnvImage_Save(state);
            return false;
        }
        state->received += count;
        if (!EnvImage_Save(state)) return false;
        percent = state->received * 100U / state->next_size;
        osDelay(1);
    }
    phase = UPDATE_VERIFY;
    if (!EnvImage_Valid(ENV_STAGE_BASE, state->next_size, state->next_crc))
    {
        state->state = IMAGE_CONFIRMED;
        EnvImage_Save(state);
        return false;
    }
    state->state = IMAGE_STAGED;
    return EnvImage_Save(state);
}

void EnvUpdate_Service(void)
{
    static EnvImageState state;
    static bool loaded, have_metadata;
    static uint32_t retry;
    if (!loaded)
    {
        loaded = true;
        have_metadata = EnvImage_Load(&state);
        watchdog = 1;
        trial_since = HAL_GetTick();
        if (state.state == IMAGE_TRIAL) phase = UPDATE_TRIAL;
        if (state.state == IMAGE_RECEIVING) request = 1;
    }
    if (state.state == IMAGE_TRIAL)
    {
        if (healthy && HAL_GetTick() - trial_since >= 10000U)
        {
            EnvImageState confirmed = state;
            confirmed.state = IMAGE_CONFIRMED;
            confirmed.current_size = state.next_size;
            confirmed.current_crc = state.next_crc;
            confirmed.current_version = state.next_version;
            confirmed.failures = 0;
            if (EnvImage_Save(&confirmed))
            {
                state = confirmed;
                percent = 0;
                phase = UPDATE_IDLE;
            }
        }
        if (state.state == IMAGE_TRIAL && HAL_GetTick() - trial_since >= 60000U)
            NVIC_SystemReset();
        return;
    }
    if (!request || !ENV_OTA_HOST[0] || (!ENV_OTA_TLS && !ENV_OTA_ALLOW_HTTP) ||
        (retry && (int32_t)(HAL_GetTick() - retry) < 0)) return;
    if (!have_metadata)
    {
        extern const uint8_t __env_image_end;
        state.current_size = (uintptr_t)&__env_image_end - ENV_APP_BASE;
        if (!EnvImage_Vectors(ENV_APP_BASE, state.current_size))
        {
            request = 0;
            phase = UPDATE_FAILED;
            return;
        }
        state.current_version = ENV_FW_VERSION;
        state.current_crc = EnvImage_Crc(0, (const void *)ENV_APP_BASE, state.current_size);
    }
    phase = UPDATE_WAIT;
    bool staged = Download(&state);
    Esp_Command("AT+CIPCLOSE", "OK", 1000);
    if (staged) NVIC_SystemReset();
    have_metadata = EnvImage_Load(&state);
    retry = HAL_GetTick() + 10000U;
    request = have_metadata && state.state == IMAGE_RECEIVING && ++download_failures < 10U;
    if (!request) download_failures = 0;
    if (!have_metadata || state.state != IMAGE_RECEIVING) percent = 0;
    phase = UPDATE_FAILED;
}
