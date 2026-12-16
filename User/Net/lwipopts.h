#pragma once
/* lwIP raw API: networkTask owns all PCBs, timers and the Ethernet ring. */
#define NO_SYS 1
#define SYS_LIGHTWEIGHT_PROT 0
#define LWIP_NETCONN 0
#define LWIP_SOCKET 0
#define LWIP_STATS 0
#define LWIP_NOASSERT 1
#define LWIP_IPV6 0
#define LWIP_UDP 0
#define LWIP_RAW 0
#define LWIP_DHCP 0
#define LWIP_DNS 0
#define LWIP_ICMP 1
#define LWIP_ARP 1
#define LWIP_ETHERNET 1
#define IP_REASSEMBLY 0
#define IP_FRAG 0
#define LWIP_TCP 1
#define TCP_MSS 1024
#define TCP_WND (3 * TCP_MSS)
#define TCP_SND_BUF (2 * TCP_MSS)
#define TCP_QUEUE_OOSEQ 0
#define TCP_LISTEN_BACKLOG 0
#define MEMP_NUM_TCP_PCB 5
#define MEMP_NUM_TCP_SEG 12
#define MEM_ALIGNMENT 4
#define MEM_SIZE (8 * 1024)
#define PBUF_POOL_SIZE 6
#define PBUF_POOL_BUFSIZE 1536
#define ARP_TABLE_SIZE 4
#define MQTT_OUTPUT_RINGBUF_SIZE 512
#define MQTT_VAR_HEADER_BUFFER_LEN 256
#define MQTT_REQ_TIMEOUT 8
#define MQTT_CONNECT_TIMOUT 10
#define MEMP_NUM_SYS_TIMEOUT 8
