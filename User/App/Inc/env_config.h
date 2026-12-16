#ifndef ENV_CONFIG_H
#define ENV_CONFIG_H

#ifndef ENV_ETH_IP
#define ENV_ETH_IP "169.254.29.48"
#endif
#ifndef ENV_ETH_MASK
#define ENV_ETH_MASK "255.255.0.0"
#endif
#ifndef ENV_ETH_GATEWAY
#define ENV_ETH_GATEWAY "0.0.0.0"
#endif
#ifndef ENV_MQTT_HOST
#define ENV_MQTT_HOST ""
#endif
#ifndef ENV_MQTT_PORT
#define ENV_MQTT_PORT 1883U
#endif
#ifndef ENV_MQTT_USER
#define ENV_MQTT_USER ""
#endif
#ifndef ENV_MQTT_PASSWORD
#define ENV_MQTT_PASSWORD ""
#endif
#ifndef ENV_DEVICE_ID
#define ENV_DEVICE_ID "env-f407"
#endif
#ifndef ENV_HTTP_HOST
#define ENV_HTTP_HOST "192.168.31.109"
#endif
#ifndef ENV_HTTP_PEER
/* Direct cable: TCP relay on the PC's Ethernet interface. */
#define ENV_HTTP_PEER "169.254.29.47"
#endif
#ifndef ENV_HTTP_PORT
#define ENV_HTTP_PORT 8080U
#endif
#ifndef ENV_HTTP_PATH
#define ENV_HTTP_PATH "/samples"
#endif
#ifndef ENV_OTA_HOST
#define ENV_OTA_HOST ""
#endif
#ifndef ENV_OTA_PORT
#define ENV_OTA_PORT 443U
#endif
#ifndef ENV_OTA_TLS
#define ENV_OTA_TLS 1
#endif
#ifndef ENV_OTA_PATH
#define ENV_OTA_PATH "/firmware.env"
#endif
#ifndef ENV_OTA_ALLOW_HTTP
#define ENV_OTA_ALLOW_HTTP 0
#endif
#ifndef ENV_FW_VERSION
#define ENV_FW_VERSION 1U
#endif
#ifndef ENV_ALLOW_NOR_OUTBOX
#define ENV_ALLOW_NOR_OUTBOX 0
#endif

#endif
