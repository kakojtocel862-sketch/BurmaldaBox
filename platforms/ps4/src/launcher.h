#ifndef LAUNCHER_H
#define LAUNCHER_H
#include "gfx.h"
#include <stddef.h>

typedef enum { BTN_UP = 1, BTN_DOWN, BTN_LEFT, BTN_RIGHT, BTN_CROSS, BTN_CIRCLE, BTN_L1, BTN_R1, BTN_OPTIONS } Btn;
typedef enum { ST_IDLE = 0, ST_SEARCH, ST_FOUND, ST_NOTFOUND, ST_OPENED, ST_NOBROWSER } State;

/* Всё, что зависит от платформы, передаётся сюда — поэтому логика проверяется на ПК. */
typedef struct {
    int (*open_url)(const char *url);                    /* 0 — системный браузер запущен, 1 — окно игры показано и закрыто, <0 — ошибка */
    int (*save_addr)(const char *addr);                  /* запомнить адрес сервера */
} Platform;

typedef struct {
    Font *font_s, *font_l;
    State state;
    char addr[64];           /* «192.168.1.5:8080» или пусто */
    char url[96];            /* http://addr/ */
    int  want_open;          /* найдя сервер, сразу открыть браузер */
    Platform plat;
} Launcher;

int  launcher_init(Launcher *l, const uint8_t *font_s, size_t ns, const uint8_t *font_l, size_t nl, Platform p);
void launcher_set_addr(Launcher *l, const char *addr);   /* из сохранённого файла */
void launcher_button(Launcher *l, Btn b);
void launcher_step(Launcher *l);                         /* вызывать каждый кадр: делает медленную работу после отрисовки */
void launcher_draw(Launcher *l, Fb *fb);
void launcher_free(Launcher *l);

/* Поиск сервера по UDP. target — адрес рассылки (на PS4 «255.255.255.255»). 0 — найден, addr = «ip:порт». */
int  discover_server(const char *target, int port, char *addr, int cap, int timeout_ms, int attempts);
int  normalize_addr(const char *raw, char *out, int cap);   /* 0 — верно */
#endif
