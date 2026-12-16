#include "env_network.h"
#include "env_config.h"
#include "env_update.h"
#include "eth_net.h"
#include "lwip/apps/mqtt.h"
#include "bsp_nor.h"
#include "bsp_settings.h"
#include "main.h"
#include "rtc.h"
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { NET_DISABLED, NET_JOINING, NET_LINK, NET_ONLINE, NET_RETRY };
static atomic_uint network_status;
static bool pending, http_online;
static char pending_json[224], ack[32];
static uint32_t retry_at, last_report, sequence, session, last_sample_tick;
extern osMutexId_t norMutexHandle;

static bool Http(const char *payload)
{
    char request[448], response[96];
    int n = snprintf(request, sizeof(request),
                     "POST %s HTTP/1.1\r\nHost: %s:%u\r\nContent-Type: application/json\r\n"
                     "Content-Length: %u\r\nConnection: close\r\n\r\n%s",
                     ENV_HTTP_PATH, ENV_HTTP_HOST, ENV_HTTP_PORT, (unsigned)strlen(payload), payload);
    eth_stats.http_status = 0;
    if (n <= 0 || n >= (int)sizeof(request) ||
        !EthRequest(ENV_HTTP_PEER, ENV_HTTP_PORT, request, n)) return false;
    size_t used = 0, got;
    while (used < sizeof(response)-1 && EthRead(response+used, sizeof(response)-1-used, &got)) {
        used += got;
        response[used] = 0;
        if (strstr(response, "\r\n")) {
            if (used >= 14 && !strncmp(response, "HTTP/1.", 7) && response[8]==' ' &&
                strspn(response+9, "0123456789")==3 && response[12]==' ')
                eth_stats.http_status = (response[9]-'0')*100 + (response[10]-'0')*10 + response[11]-'0';
            break;
        }
    }
    EthClose();
    return eth_stats.http_status >= 200 && eth_stats.http_status < 300;
}

#define TOPIC "env/" ENV_DEVICE_ID "/"
static mqtt_client_t *client;
static char command[224];
static size_t command_len;
static bool accept_command, command_ready, mqtt_ready, connecting;
static uint32_t mqtt_retry;
static int publish_result;

static void Incoming(void *arg, const char *topic, uint32_t len)
{
    (void)arg;
    accept_command = !command_ready && !strcmp(topic, TOPIC "cmd") && len && len < sizeof(command);
    command_len = 0;
}

static void Data(void *arg, const uint8_t *data, uint16_t len, uint8_t flags)
{
    (void)arg;
    if (!accept_command) return;
    if (len >= sizeof(command)-command_len || memchr(data, 0, len)) {
        accept_command = false;
        return;
    }
    memcpy(command+command_len, data, len);
    command_len += len;
    if (flags & MQTT_DATA_FLAG_LAST) {
        command[command_len] = 0;
        command_ready = true;
        accept_command = false;
    }
}

static void Subscribed(void *arg, err_t err)
{
    (void)arg;
    connecting = false;
    mqtt_ready = err == ERR_OK;
}

static void Connection(mqtt_client_t *c, void *arg, mqtt_connection_status_t status)
{
    (void)arg;
    mqtt_ready = false;
    connecting = false;
    if (status == MQTT_CONNECT_ACCEPTED) {
        mqtt_set_inpub_callback(c, Incoming, Data, NULL);
        connecting = mqtt_subscribe(c, TOPIC "cmd", 1, Subscribed, NULL) == ERR_OK;
    }
}

static void Broker(void)
{
    if (!ENV_MQTT_HOST[0] || mqtt_ready || connecting ||
        (int32_t)(HAL_GetTick()-mqtt_retry) < 0) return;
    mqtt_retry = HAL_GetTick() + 10000;
    ip_addr_t addr;
    if (!ipaddr_aton(ENV_MQTT_HOST, &addr)) return;
    if (!client) client = mqtt_client_new();
    if (!client) return;
    if (mqtt_client_is_connected(client)) mqtt_disconnect(client);
    struct mqtt_connect_client_info_t info = {
        .client_id = ENV_DEVICE_ID, .keep_alive = 30,
        .client_user = ENV_MQTT_USER[0] ? ENV_MQTT_USER : NULL,
        .client_pass = ENV_MQTT_PASSWORD[0] ? ENV_MQTT_PASSWORD : NULL
    };
    connecting = mqtt_client_connect(client, &addr, ENV_MQTT_PORT, Connection, NULL, &info) == ERR_OK;
}

static void Published(void *arg, err_t err)
{
    (void)arg;
    publish_result = err == ERR_OK ? 1 : -1;
}

static bool Publish(const char *topic, const char *payload)
{
    publish_result = 0;
    if (!mqtt_ready || mqtt_publish(client, topic, payload, strlen(payload), 1, 0, Published, NULL) != ERR_OK)
        return false;
    uint32_t start = HAL_GetTick();
    while (!publish_result && mqtt_ready && HAL_GetTick()-start < 5000U && EthPoll()) osDelay(2);
    if (publish_result == 1) return true;
    mqtt_disconnect(client);
    mqtt_ready = connecting = false;
    return false;
}

static void HandleCommand(const char *payload)
{
    if (!strcmp(payload, "ota"))
        strcpy(ack, EnvUpdate_Request() ? "ota scheduled" : "ota unavailable");
    else if (!strncmp(payload, "ota ", 4))
        strcpy(ack, EnvUpdate_Notify(payload + 4) ? "ota scheduled" : "invalid ota manifest");
    else if (!strncmp(payload, "threshold ", 10))
    {
        const char *number = payload + 10;
        char *end;
        unsigned long threshold = strtoul(number, &end, 10);
        strcpy(ack, *number >= '0' && *number <= '9' && !*end && threshold <= 65000U &&
                    Settings_SaveThreshold((uint16_t)threshold) ? "threshold saved" : "invalid threshold");
    }
    else strcpy(ack, "invalid command");
}

unsigned EnvNetwork_Status(void) { return network_status; }

bool EnvNetwork_Service(const EnvSample *sample, bool ready)
{
    uint32_t now = HAL_GetTick();
    if (!session)
    {
        HAL_PWR_EnableBkUpAccess();
        session = HAL_RTCEx_BKUPRead(&hrtc, RTC_BKP_DR1) + 1U;
        if (!session) session = 1;
        HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR1, session);
    }
    if (!pending && sample && ready && (ENV_MQTT_HOST[0] || ENV_HTTP_HOST[0]) &&
        (!sequence || (sample->tick != last_sample_tick && now - last_report >= 10000U)))
    {
        char payload[224];
        int length = snprintf(payload, sizeof(payload),
                              "{\"id\":\"%s\",\"boot\":%lu,\"seq\":%lu,\"ms\":%lu,\"mask\":%lu,"
                              "\"t10\":%ld,\"rh10\":%ld,\"lx10\":%lu,\"pa\":%lu,\"ppb\":%lu,\"mv\":%lu}",
                              ENV_DEVICE_ID, (unsigned long)session, (unsigned long)(sequence + 1U),
                              (unsigned long)sample->tick, (unsigned long)sample->valid,
                              (long)sample->temperature, (long)sample->humidity,
                              (unsigned long)sample->light, (unsigned long)sample->pressure,
                              (unsigned long)sample->tvoc, (unsigned long)sample->voltage);
        osMutexAcquire(norMutexHandle, osWaitForever);
        bool stored = length > 0 && length < (int)sizeof(payload) && Nor_OutboxPut(payload, (size_t)length);
        osMutexRelease(norMutexHandle);
        if (length > 0 && length < (int)sizeof(payload))
        {
            if (!stored)
            {
                memcpy(pending_json, payload, (size_t)length + 1U);
                pending = true;
            }
            sequence++;
            last_report = now;
            last_sample_tick = sample->tick;
        }
    }
    if (!EthPoll()) {
        if (client && (connecting || mqtt_ready)) mqtt_disconnect(client);
        connecting = mqtt_ready = http_online = false;
        network_status = NET_JOINING;
        return false;
    }
    Broker();
    if (command_ready && !ack[0]) {
        HandleCommand(command);
        command_ready = false;
    }
    if (ack[0] && Publish(TOPIC "ack", ack)) ack[0] = 0;
    if (retry_at && (int32_t)(now - retry_at) < 0) return false;
    if (ready && (ENV_HTTP_HOST[0] || mqtt_ready)) {
        char oldest[224];
        uint32_t token;
        osMutexAcquire(norMutexHandle, osWaitForever);
        bool cached = Nor_OutboxGet(oldest, sizeof(oldest), &token);
        osMutexRelease(norMutexHandle);
        if (cached || pending) {
            const char *payload = cached ? oldest : pending_json;
            if (ENV_HTTP_HOST[0]) http_online = Http(payload);
            bool sent = ENV_HTTP_HOST[0] ? http_online : Publish(TOPIC "sample", payload);
            if (!sent) {
                retry_at = HAL_GetTick()+5000U;
                network_status = NET_RETRY;
                return false;
            }
            eth_stats.reports++;
            if (ENV_HTTP_HOST[0] && mqtt_ready) Publish(TOPIC "sample", payload);
            if (cached) {
                osMutexAcquire(norMutexHandle, osWaitForever);
                Nor_OutboxAck(token);
                osMutexRelease(norMutexHandle);
            } else pending = false;
        }
    }
    retry_at = 0;
    network_status = (http_online || mqtt_ready) ? NET_ONLINE : NET_LINK;
    return true;
}
