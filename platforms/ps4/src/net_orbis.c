/*
 * UDP на PS4 через sceNet (OpenOrbis). Написано по памяти по примерам тулчейна и НЕ проверено компилятором:
 * если имена отличаются в вашем релизе, сверьтесь с include/orbis/Net.h. Всё сетевое — только в этом файле.
 */
#include "net.h"
#include <string.h>
#include <stdint.h>
#include <orbis/Net.h>

/* В вашем релизе тулчейна нет части имён (SOL_SOCKET, SO_BROADCAST, SO_RCVTIMEO, OrbisNetSockaddrIn), поэтому задаём их сами:
 * значения и раскладка совпадают с FreeBSD, на котором построена система PS4. */
#define MEME_SOL_SOCKET    0xffff
#define MEME_SO_BROADCAST  0x0020
#define MEME_SO_RCVTIMEO   0x1006
typedef struct {
    uint8_t  sin_len;
    uint8_t  sin_family;
    uint16_t sin_port;
    uint32_t sin_addr;
    uint8_t  sin_zero[8];
} MemeSockaddrIn;

static int pool = -1;

int net_init(void) {
    if (sceNetInit() < 0) return -1;
    pool = sceNetPoolCreate("meme_party", 64 * 1024, 0);
    return pool < 0 ? -1 : 0;
}
void net_shutdown(void) {
    if (pool >= 0) sceNetPoolDestroy(pool);
    sceNetTerm();
}
int net_udp_open(void) {
    int s = sceNetSocket("meme_udp", ORBIS_NET_AF_INET, ORBIS_NET_SOCK_DGRAM, 0);
    if (s < 0) return -1;
    int on = 1;
    sceNetSetsockopt(s, MEME_SOL_SOCKET, MEME_SO_BROADCAST, &on, sizeof on);
    return s;
}
int net_udp_send(int s, const char *ip, int port, const void *data, int len) {
    MemeSockaddrIn to;
    memset(&to, 0, sizeof to);
    to.sin_len = sizeof to;
    to.sin_family = ORBIS_NET_AF_INET;
    to.sin_port = sceNetHtons((uint16_t)port);
    if (sceNetInetPton(ORBIS_NET_AF_INET, ip, &to.sin_addr) <= 0) return -1;
    return sceNetSendto(s, data, (size_t)len, 0, (OrbisNetSockaddr *)&to, sizeof to);
}
int net_udp_recv(int s, void *buf, int cap, int timeout_ms, char *from_ip, int from_cap) {
    int us = timeout_ms * 1000;    /* на PS4 таймаут задаётся в микросекундах */
    sceNetSetsockopt(s, MEME_SOL_SOCKET, MEME_SO_RCVTIMEO, &us, sizeof us);
    MemeSockaddrIn from;
    memset(&from, 0, sizeof from);
    unsigned int fl = sizeof from;
    int n = sceNetRecvfrom(s, buf, (size_t)cap, 0, (OrbisNetSockaddr *)&from, &fl);
    if (n < 0) return 0;           /* таймаут или ошибка — считаем, что ответа нет */
    sceNetInetNtop(ORBIS_NET_AF_INET, &from.sin_addr, from_ip, (unsigned int)from_cap);
    return n;
}
void net_udp_close(int s) { sceNetSocketClose(s); }
