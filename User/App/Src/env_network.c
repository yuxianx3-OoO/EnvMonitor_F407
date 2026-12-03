#include "env_network.h"
#include "env_config.h"
#include "env_update.h"
#include "bsp_esp.h"
#include "bsp_nor.h"
#include "bsp_settings.h"
#include "main.h"
#include "rtc.h"
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { NET_DISABLED, NET_JOINING, NET_WIFI, NET_ONLINE, NET_RETRY };
static atomic_uint network_status;
static bool mqtt, wifi, pending;
static char ack[32], pending_json[224];
static uint32_t retry_at, last_report, sequence, session, last_poll;
static uint32_t last_sample_tick;
static unsigned failures;
static unsigned mqtt_failures;
static uint32_t mqtt_retry_at;
extern osMutexId_t norMutexHandle;

static bool At(const char *command, uint32_t timeout)
{
    return Esp_Command(command, "OK", timeout);
}

static bool Escape(char *out, size_t size, const char *in)
{
    while (*in)
    {
        if ((unsigned char)*in < 32 || size < 3U) return false;
        if (*in == '"' || *in == '\\' || *in == ',') { *out++ = '\\'; size--; }
        *out++ = *in++;
        size--;
    }
    *out = 0;
    return true;
}

static bool Join(void)
{
    char ssid[67], password[131], command[225];
    if (!Escape(ssid, sizeof(ssid), ENV_WIFI_SSID) ||
        !Escape(password, sizeof(password), ENV_WIFI_PASSWORD)) return false;
    if (failures && failures % 3U == 0U)
        Esp_Command("AT+RST", "ready", 3000);
    if (!Esp_CheckAt() || !At("ATE0", 1000) || !At("AT+CWMODE=1", 1500)) return false;
    At("AT+SYSSTORE=0", 1000);
    snprintf(command, sizeof(command), "AT+CWJAP=\"%s\",\"%s\"", ssid, password);
    return At(command, 18000) && At("AT+CIPSTA?", 1000);
}

static bool MqttConnect(void)
{
    char command[240], username[96], password[96];
    if (!Escape(username, sizeof(username), ENV_MQTT_USER) ||
        !Escape(password, sizeof(password), ENV_MQTT_PASSWORD)) return false;
    At("AT+MQTTCLEAN=0", 1200);
    int length = snprintf(command, sizeof(command), "AT+MQTTUSERCFG=0,1,\"%s\",\"%s\",\"%s\",0,0,\"\"",
                          ENV_DEVICE_ID, username, password);
    if (length < 0 || length >= (int)sizeof(command) || !At(command, 1500) ||
        !At("AT+MQTTCONNCFG=0,30,0,\"\",\"\",0,0", 1500)) return false;
    snprintf(command, sizeof(command), "AT+MQTTCONN=0,\"%s\",%u,0", ENV_MQTT_HOST, ENV_MQTT_PORT);
    if (!At(command, 8000)) return false;
    snprintf(command, sizeof(command), "AT+MQTTSUB=0,\"env/%s/cmd\",1", ENV_DEVICE_ID);
    return At(command, 2000);
}

static bool Publish(const char *suffix, const char *payload)
{
    char command[128];
    snprintf(command, sizeof(command), "AT+MQTTPUBRAW=0,\"env/%s/%s\",%u,1,0",
             ENV_DEVICE_ID, suffix, (unsigned)strlen(payload));
    return Esp_Send(command, payload, strlen(payload), "+MQTTPUB:OK");
}

static bool Http(const char *payload)
{
    char command[128], request[400], response[256];
    At("AT+CIPCLOSE", 1000);
    if (!At("AT+CIPMUX=0", 1000) || !At("AT+CIPRECVMODE=1", 1000) ||
        !At("AT+CIPDINFO=0", 1000)) return false;
    snprintf(command, sizeof(command), "AT+CIPSTART=\"TCP\",\"%s\",%u", ENV_HTTP_HOST, ENV_HTTP_PORT);
    if (!At(command, 5000)) return false;
    int length = snprintf(request, sizeof(request),
                          "POST %s HTTP/1.1\r\nHost: %s\r\nContent-Type: application/json\r\n"
                          "Content-Length: %u\r\nConnection: close\r\n\r\n%s",
                          ENV_HTTP_PATH, ENV_HTTP_HOST, (unsigned)strlen(payload), payload);
    bool okay = false;
    if (length > 0 && length < (int)sizeof(request))
    {
        snprintf(command, sizeof(command), "AT+CIPSEND=%u", (unsigned)length);
        if (Esp_Send(command, request, length, "SEND OK"))
        {
            size_t used = 0;
            uint32_t start = HAL_GetTick();
            while (used < sizeof(response) - 1U && HAL_GetTick() - start < 4000U)
            {
                size_t got = 0;
                if (Esp_Receive(response + used, sizeof(response) - used - 1U, &got)) used += got;
                response[used] = 0;
                if (strstr(response, "\r\n"))
                {
                    okay = !strncmp(response, "HTTP/1.", 7) && used >= 13 &&
                           response[8] == ' ' && response[9] == '2';
                    break;
                }
                osDelay(100);
            }
        }
    }
    At("AT+CIPCLOSE", 1000);
    return okay;
}

void Esp_OnLine(const char *line)
{
    if (!strcmp(line, "WIFI DISCONNECT") || !strcmp(line, "ready")) wifi = mqtt = false;
    if (!strncmp(line, "+MQTTDISCONNECTED:", 18)) mqtt = false;
    static const char prefix[] = "+MQTTSUBRECV:0,\"env/" ENV_DEVICE_ID "/cmd\",";
    if (strncmp(line, prefix, sizeof(prefix) - 1U)) return;
    const char *size = line + sizeof(prefix) - 1U;
    char *payload;
    unsigned long length = strtoul(size, &payload, 10);
    if (payload == size || *payload++ != ',' || strlen(payload) != length) return;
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

static void ProbeComplete(bool okay)
{
    network_status = okay ? NET_WIFI : NET_RETRY;
}

void EnvNetwork_RequestProbe(void)
{
    const EspRequest request = { "AT", "OK", 500, 2, ProbeComplete };
    Esp_Queue(&request);
}
unsigned EnvNetwork_Status(void) { return network_status; }

bool EnvNetwork_Service(const EnvSample *sample, bool ready)
{
    Esp_Service();
    if (!ENV_WIFI_SSID[0]) return false;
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
    if ((int32_t)(now - retry_at) < 0 && retry_at) return false;
    if (!wifi)
    {
        network_status = NET_JOINING;
        wifi = Join();
        if (!wifi) goto retry;
    }
    if (now - last_poll >= 30000U)
    {
        last_poll = now;
        if (!At("AT+CWJAP?", 1500)) goto retry;
    }
    if (ENV_MQTT_HOST[0] && !mqtt &&
        (!mqtt_retry_at || (int32_t)(now - mqtt_retry_at) >= 0))
    {
        mqtt = MqttConnect();
        if (!mqtt)
            mqtt_retry_at = HAL_GetTick() + 5000U * (++mqtt_failures > 6U ? 6U : mqtt_failures);
        else
        {
            mqtt_failures = 0;
            mqtt_retry_at = 0;
        }
        if (!mqtt && !ENV_HTTP_HOST[0]) goto retry;
    }
    char line[256];
    for (unsigned index = 0; index < 8 && Esp_ReadLine(line, sizeof(line), 0); index++)
        Esp_OnLine(line);
    if (mqtt && ack[0] && Publish("ack", ack)) ack[0] = 0;
    if (ready && (mqtt || ENV_HTTP_HOST[0]))
    {
        char oldest[224];
        uint32_t token;
        osMutexAcquire(norMutexHandle, osWaitForever);
        bool cached = Nor_OutboxGet(oldest, sizeof(oldest), &token);
        osMutexRelease(norMutexHandle);
        if (cached || pending)
        {
            const char *payload = cached ? oldest : pending_json;
            bool sent = ENV_HTTP_HOST[0] ? Http(payload) : mqtt && Publish("sample", payload);
            if (sent && mqtt && ENV_HTTP_HOST[0] && !Publish("sample", payload)) mqtt = false;
            if (!sent) goto retry;
            if (cached)
            {
                osMutexAcquire(norMutexHandle, osWaitForever);
                Nor_OutboxAck(token);
                osMutexRelease(norMutexHandle);
            }
            else pending = false;
        }
    }
    failures = 0;
    retry_at = 0;
    network_status = (mqtt || ENV_HTTP_HOST[0]) ? NET_ONLINE : NET_WIFI;
    return wifi;

retry:
    wifi = mqtt = false;
    failures++;
    retry_at = HAL_GetTick() + 5000U;
    network_status = NET_RETRY;
    return false;
}
