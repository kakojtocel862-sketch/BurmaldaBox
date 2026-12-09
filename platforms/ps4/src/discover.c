#include "launcher.h"
#include "net.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define DISCOVERY_PORT 48080

/* «192.168.1.5», «http://192.168.1.5:8080/x» -> «192.168.1.5:8080» */
int normalize_addr(const char *raw, char *out, int cap) {
    char s[96]; int n = 0;
    while (*raw == ' ' || *raw == '\n' || *raw == '\r' || *raw == '\t') raw++;
    if (!strncmp(raw, "http://", 7)) raw += 7; else if (!strncmp(raw, "https://", 8)) raw += 8;
    while (*raw && *raw != '/' && *raw != ' ' && *raw != '\n' && *raw != '\r' && n < (int)sizeof s - 8) s[n++] = *raw++;
    s[n] = 0;
    if (!n) return -1;
    const char *colon = strchr(s, ':');
    if (!colon) { strcat(s, ":8080"); colon = strchr(s, ':'); }
    for (const char *p = s; *p; p++) {
        int ok = (*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || *p == '.' || *p == '-' || *p == ':';
        if (!ok) return -1;
    }
    int port = atoi(colon + 1);
    if (port < 1 || port > 65535 || colon == s) return -1;
    if ((int)strlen(s) >= cap) return -1;
    strcpy(out, s);
    return 0;
}

int discover_server(const char *target, int port, char *addr, int cap, int timeout_ms, int attempts) {
    int s = net_udp_open();
    if (s < 0) return -1;
    int found = -1;
    for (int a = 0; a < attempts && found < 0; a++) {
        if (net_udp_send(s, target, port ? port : DISCOVERY_PORT, "MEMEPARTY?", 10) < 0) continue;
        char buf[64], ip[48];
        int n = net_udp_recv(s, buf, sizeof buf - 1, timeout_ms, ip, sizeof ip);
        if (n <= 0) continue;
        buf[n] = 0;
        if (strncmp(buf, "MEMEPARTY!", 10) != 0) continue;
        int p = atoi(buf + 10);
        if (p < 1 || p > 65535) continue;
        if (snprintf(addr, (size_t)cap, "%s:%d", ip, p) < cap) found = 0;
    }
    net_udp_close(s);
    return found;
}
