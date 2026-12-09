#ifndef NET_H
#define NET_H
/* Минимальный UDP-слой. Две реализации: net_posix.c (ПК, для тестов) и net_orbis.c (PS4). */
int  net_init(void);
void net_shutdown(void);
/* открыть UDP-сокет с правом широковещания; <0 — ошибка */
int  net_udp_open(void);
int  net_udp_send(int s, const char *ip, int port, const void *data, int len);
/* ждёт ответ до timeout_ms; >0 — число байт, 0 — таймаут, <0 — ошибка. from_ip — адрес отправителя */
int  net_udp_recv(int s, void *buf, int cap, int timeout_ms, char *from_ip, int from_cap);
void net_udp_close(int s);
#endif
