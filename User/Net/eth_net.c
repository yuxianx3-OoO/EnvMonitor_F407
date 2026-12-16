#include "eth_net.h"
#include "env_config.h"
#include "main.h"
#include "cmsis_os.h"
#include "lwip/init.h"
#include "lwip/etharp.h"
#include "lwip/timeouts.h"
#include "lwip/tcp.h"
#include "netif/ethernet.h"
#include <string.h>

/* ATK-DNF407 V3 RMII. Normal chained DMA descriptors, not enhanced. */
enum { RX_COUNT = 4, TX_COUNT = 2, FRAME = 1536 };
typedef struct {
    volatile uint32_t status;
    uint32_t control, data, next;
} Descriptor;
#define OWN (1UL << 31)
#define TX_FLAGS ((1UL << 20) | (3UL << 28)) /* TCH, FS, LS */
static Descriptor rx[RX_COUNT], tx[TX_COUNT];
static uint8_t rx_data[RX_COUNT][FRAME] __attribute__((aligned(4)));
static uint8_t tx_data[TX_COUNT][FRAME] __attribute__((aligned(4)));
static unsigned ri, ti, phy;
static struct netif lan;
static uint32_t poll_at;
static bool initialized, mac_ready;
volatile EthStats eth_stats;

uint32_t sys_now(void) { return HAL_GetTick(); }

uint32_t EthRandom(void)
{
    static uint32_t seed;
    if (!seed) seed = HAL_GetUIDw0() ^ HAL_GetUIDw1() ^ HAL_GetUIDw2() ^ DWT->CYCCNT;
    seed = seed * 1664525U + 1013904223U;
    return seed;
}

static uint16_t Mdio(unsigned reg)
{
    uint32_t start = sys_now();
    ETH->MACMIIAR = (phy << 11) | (reg << 6) | ETH_MACMIIAR_CR_Div102 | ETH_MACMIIAR_MB;
    while (ETH->MACMIIAR & ETH_MACMIIAR_MB)
        if (sys_now() - start > 2U) return 0xffff;
    return (uint16_t)ETH->MACMIIDR;
}

static bool StartMac(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();
    __HAL_RCC_GPIOG_CLK_ENABLE();
    __HAL_RCC_SYSCFG_CLK_ENABLE();
    GPIO_InitTypeDef g = { .Mode = GPIO_MODE_OUTPUT_PP, .Pin = GPIO_PIN_3 };
    HAL_GPIO_WritePin(GPIOD, GPIO_PIN_3, GPIO_PIN_RESET);
    HAL_GPIO_Init(GPIOD, &g);
    osDelay(25);
    SYSCFG->PMC |= SYSCFG_PMC_MII_RMII_SEL;
    g.Mode = GPIO_MODE_AF_PP;
    g.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    g.Alternate = GPIO_AF11_ETH;
    g.Pin = GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_7;
    HAL_GPIO_Init(GPIOA, &g);
    g.Pin = GPIO_PIN_1 | GPIO_PIN_4 | GPIO_PIN_5;
    HAL_GPIO_Init(GPIOC, &g);
    g.Pin = GPIO_PIN_11 | GPIO_PIN_13 | GPIO_PIN_14;
    HAL_GPIO_Init(GPIOG, &g);
    HAL_GPIO_WritePin(GPIOD, GPIO_PIN_3, GPIO_PIN_SET);
    osDelay(150);
    RCC->AHB1ENR |= RCC_AHB1ENR_ETHMACEN | RCC_AHB1ENR_ETHMACTXEN | RCC_AHB1ENR_ETHMACRXEN;
    (void)RCC->AHB1ENR;
    ETH->DMABMR |= ETH_DMABMR_SR;
    uint32_t start = sys_now();
    while (ETH->DMABMR & ETH_DMABMR_SR) {
        if (sys_now() - start >= 200U) return false;
        osDelay(1);
    }
    for (phy = 0; phy < 32; phy++) {
        uint32_t id = (uint32_t)Mdio(2) << 16;
        id |= Mdio(3);
        if (id && id != UINT32_MAX) {
            eth_stats.phy_id = id;
            break;
        }
    }
    if (phy == 32) return false;
    ETH->DMABMR = ETH_DMABMR_AAB | ETH_DMABMR_FB | ETH_DMABMR_PBL_4Beat;
    ETH->DMAOMR = ETH_DMAOMR_RSF | ETH_DMAOMR_TSF;
    const uint8_t *a = lan.hwaddr;
    ETH->MACA0HR = ((uint32_t)a[5] << 8) | a[4];
    ETH->MACA0LR = ((uint32_t)a[3] << 24) | (a[2] << 16) | (a[1] << 8) | a[0];
    for (unsigned i = 0; i < RX_COUNT; i++)
        rx[i] = (Descriptor){OWN, (1U << 14) | FRAME, (uint32_t)rx_data[i],
                             (uint32_t)&rx[(i+1)%RX_COUNT]};
    for (unsigned i = 0; i < TX_COUNT; i++)
        tx[i] = (Descriptor){TX_FLAGS, 0, (uint32_t)tx_data[i], (uint32_t)&tx[(i+1)%TX_COUNT]};
    __DMB();
    ETH->DMARDLAR = (uint32_t)rx;
    ETH->DMATDLAR = (uint32_t)tx;
    return true;
}

static err_t SendFrame(struct netif *n, struct pbuf *p)
{
    (void)n;
    Descriptor *d = &tx[ti];
    if (p->tot_len > FRAME || (d->status & OWN)) return ERR_BUF;
    pbuf_copy_partial(p, tx_data[ti], p->tot_len, 0);
    d->control = p->tot_len;
    __DMB();
    d->status = OWN | TX_FLAGS;
    __DMB();
    ETH->DMASR = ETH_DMASR_TBUS;
    ETH->DMATPDR = 0;
    ti = (ti+1)%TX_COUNT;
    eth_stats.tx++;
    return ERR_OK;
}

static err_t InitInterface(struct netif *n)
{
    n->name[0] = 'e'; n->name[1] = 'n';
    n->output = etharp_output;
    n->linkoutput = SendFrame;
    n->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_ETHERNET;
    n->mtu = 1500;
    n->hwaddr_len = 6;
    uint32_t id = HAL_GetUIDw0() ^ HAL_GetUIDw1() ^ HAL_GetUIDw2();
    n->hwaddr[0] = 0x02; n->hwaddr[1] = 0x40;
    memcpy(n->hwaddr + 2, &id, 4);
    return ERR_OK;
}

void EthInit(void)
{
    ip4_addr_t ip, mask, gw;
    lwip_init();
    if (!ip4addr_aton(ENV_ETH_IP, &ip) || !ip4addr_aton(ENV_ETH_MASK, &mask) ||
        !ip4addr_aton(ENV_ETH_GATEWAY, &gw) ||
        !netif_add(&lan, &ip, &mask, &gw, NULL, InitInterface, ethernet_input)) return;
    netif_set_default(&lan);
    netif_set_up(&lan);
    initialized = true;
}

static void LinkCheck(void)
{
    if (!mac_ready && !(mac_ready = StartMac())) return;
    (void)Mdio(1); /* link is latched low */
    uint16_t bmsr = Mdio(1);
    if (bmsr == 0xffff || (bmsr & 0x24U) != 0x24U) {
        if (netif_is_link_up(&lan)) {
            netif_set_link_down(&lan);
            ETH->DMAOMR &= ~(ETH_DMAOMR_ST | ETH_DMAOMR_SR);
            ETH->MACCR &= ~(ETH_MACCR_TE | ETH_MACCR_RE);
            eth_stats.link_mbps = 0;
        }
    } else if (!netif_is_link_up(&lan)) {
        /* Resolve standard auto-negotiation abilities, independent of PHY vendor. */
        uint16_t common = Mdio(4) & Mdio(5);
        bool fast = (common & 0x180U) != 0;
        bool full = (common & (fast ? 0x100U : 0x40U)) != 0;
        ETH->MACCR = (fast ? ETH_MACCR_FES : 0) | (full ? ETH_MACCR_DM : 0);
        osDelay(1);
        ETH->MACCR |= ETH_MACCR_TE | ETH_MACCR_RE;
        osDelay(1);
        ETH->DMAOMR |= ETH_DMAOMR_ST | ETH_DMAOMR_SR;
        ETH->DMARPDR = 0;
        eth_stats.link_mbps = fast ? 100 : 10;
        netif_set_link_up(&lan);
    }
}

bool EthPoll(void)
{
    if (!initialized) return false;
    if ((int32_t)(sys_now() - poll_at) >= 0) {
        LinkCheck();
        poll_at = sys_now() + (mac_ready ? 250 : 3000);
    }
    for (unsigned i = 0; netif_is_link_up(&lan) && i < RX_COUNT; i++) {
        Descriptor *d = &rx[ri];
        uint32_t status = d->status;
        if (status & OWN) break;
        __DMB();
        unsigned len = (status >> 16) & 0x3fffU;
        struct pbuf *p = NULL;
        if ((status & 0x8300U) == 0x300U && len >= 18 && len <= FRAME)
            p = pbuf_alloc(PBUF_RAW, len - 4, PBUF_POOL); /* strip FCS */
        if (p) pbuf_take(p, rx_data[ri], len - 4);
        __DMB();
        d->status = OWN;
        __DMB();
        ri = (ri+1)%RX_COUNT;
        ETH->DMASR = ETH_DMASR_RBUS;
        ETH->DMARPDR = 0;
        eth_stats.rx++;
        if (!p) eth_stats.drops++;
        else if (lan.input(p, &lan) != ERR_OK) pbuf_free(p);
    }
    sys_check_timeouts();
    return netif_is_link_up(&lan);
}

/* One HTTP stream shared by upload and OTA, exclusively in networkTask.
 * Backpressure is applied by returning ERR_MEM until the consumer drains rxbuf. */
static struct tcp_pcb *stream;
static struct pbuf *rxbuf;
static uint16_t offset;
static bool connected, eof;

static void StreamError(void *arg, err_t err)
{
    (void)arg; (void)err;
    stream = NULL;
    eof = true;
}

static err_t Connected(void *arg, struct tcp_pcb *pcb, err_t err)
{
    (void)arg; (void)pcb;
    connected = err == ERR_OK;
    return err;
}

static err_t Receive(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err)
{
    (void)arg; (void)pcb; (void)err;
    if (!p) eof = true;
    else if (rxbuf) return ERR_MEM;
    else rxbuf = p;
    return ERR_OK;
}

void EthClose(void)
{
    if (rxbuf) pbuf_free(rxbuf);
    rxbuf = NULL;
    offset = 0;
    if (stream) {
        tcp_err(stream, NULL);
        tcp_recv(stream, NULL);
        if (!connected || tcp_close(stream) != ERR_OK) tcp_abort(stream);
    }
    stream = NULL;
    connected = eof = false;
}

bool EthRequest(const char *host, uint16_t port, const char *request, size_t size)
{
    ip_addr_t ip;
    EthClose();
    if (!EthPoll() || !ipaddr_aton(host, &ip) || !(stream = tcp_new())) return false;
    tcp_err(stream, StreamError);
    tcp_recv(stream, Receive);
    if (tcp_connect(stream, &ip, port, Connected) != ERR_OK) goto fail;
    uint32_t start = sys_now();
    while (stream && !connected && sys_now() - start < 4000U && EthPoll()) osDelay(2);
    if (stream && connected && size <= UINT16_MAX &&
        tcp_write(stream, request, size, TCP_WRITE_FLAG_COPY) == ERR_OK &&
        tcp_output(stream) == ERR_OK) return true;
fail:
    EthClose();
    return false;
}

bool EthRead(void *dst, size_t capacity, size_t *got)
{
    *got = 0;
    uint32_t start = sys_now();
    while (!rxbuf && stream && !eof && sys_now() - start < 4000U && EthPoll()) osDelay(1);
    if (!rxbuf || !stream) return false;
    *got = pbuf_copy_partial(rxbuf, dst, capacity, offset);
    offset += *got;
    tcp_recved(stream, *got);
    if (offset == rxbuf->tot_len) {
        pbuf_free(rxbuf);
        rxbuf = NULL;
        offset = 0;
    }
    return *got != 0;
}
