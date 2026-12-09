/* Реализация net.h для ПК (Linux/macOS): нужна только для проверки логики без PS4. */
#include "net.h"
#include <string.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

int net_init(void) { return 0; }
void net_shutdown(void) {}
int net_udp_open(void) {
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) return -1;
    int on = 1; setsockopt(s, SOL_SOCKET, SO_BROADCAST, &on, sizeof on);
    return s;
}
int net_udp_send(int s, const char *ip, int port, const void *data, int len) {
    struct sockaddr_in to; memset(&to, 0, sizeof to);
    to.sin_family = AF_INET; to.sin_port = htons((unsigned short)port);
    if (inet_pton(AF_INET, ip, &to.sin_addr) != 1) return -1;
    return (int)sendto(s, data, (size_t)len, 0, (struct sockaddr *)&to, sizeof to);
}
int net_udp_recv(int s, void *buf, int cap, int timeout_ms, char *from_ip, int from_cap) {
    struct timeval tv = { timeout_ms / 1000, (timeout_ms % 1000) * 1000 };
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    struct sockaddr_in from; socklen_t fl = sizeof from;
    int n = (int)recvfrom(s, buf, (size_t)cap, 0, (struct sockaddr *)&from, &fl);
    if (n < 0) return 0;   /* таймаут */
    inet_ntop(AF_INET, &from.sin_addr, from_ip, (socklen_t)from_cap);
    return n;
}
void net_udp_close(int s) { close(s); }
