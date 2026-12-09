#include "launcher.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BG     RGB(20, 10, 43)
#define CARD   RGB(45, 26, 87)
#define YELLOW RGB(255, 210, 63)
#define WHITE  RGB(255, 247, 230)
#define DIM    RGB(185, 168, 217)
#define CYAN   RGB(76, 201, 240)
#define PINK   RGB(255, 79, 154)

int launcher_init(Launcher *l, const uint8_t *fs, size_t ns, const uint8_t *fl, size_t nl, Platform p) {
    memset(l, 0, sizeof *l);
    l->font_s = font_load(fs, ns); l->font_l = font_load(fl, nl);
    l->plat = p;
    return (l->font_s && l->font_l) ? 0 : -1;
}

void launcher_free(Launcher *l) { font_free(l->font_s); font_free(l->font_l); }

void launcher_set_addr(Launcher *l, const char *addr) {
    char a[64];
    if (!addr || normalize_addr(addr, a, sizeof a) != 0) return;
    snprintf(l->addr, sizeof l->addr, "%s", a);
    snprintf(l->url, sizeof l->url, "http://%s/", a);
}

static void open_game(Launcher *l) {
    if (!l->addr[0]) return;
    int r = l->plat.open_url ? l->plat.open_url(l->url) : -1;
    /* 0 — открыт системный браузер, 1 — игра показана в окне приложения и уже закрыта */
    l->state = r == 0 ? ST_OPENED : r == 1 ? ST_FOUND : ST_NOBROWSER;
}

void launcher_button(Launcher *l, Btn b) {
    if (l->state == ST_SEARCH) return;
    if (b == BTN_CROSS || b == BTN_L1) { l->state = ST_SEARCH; l->want_open = 1; }
    else if (b == BTN_CIRCLE && l->addr[0]) open_game(l);
}

void launcher_step(Launcher *l) {
    if (l->state != ST_SEARCH) return;
    char a[64];
    if (discover_server("255.255.255.255", 0, a, sizeof a, 1200, 3) == 0) {
        launcher_set_addr(l, a);
        if (l->plat.save_addr) l->plat.save_addr(l->addr);
        l->state = ST_FOUND;
        if (l->want_open) open_game(l);
    } else {
        l->state = ST_NOTFOUND;
    }
    l->want_open = 0;
}

static int line(Launcher *l, Fb *fb, int x, int y, const char *t, uint32_t c) {
    text_draw(fb, l->font_s, x, y, t, c, 1560);
    return y + font_line_height(l->font_s) + 12;
}

void launcher_draw(Launcher *l, Fb *fb) {
    gfx_clear(fb, BG);
    gfx_rrect(fb, 80, 60, 24, 130, 8, PINK);
    text_draw(fb, l->font_l, 130, 70, "Мем-Пати", YELLOW, 1500);
    text_draw(fb, l->font_s, 130, 150, "Игра для компании: PS4 — большой экран, телефоны — пульты", DIM, 1650);

    gfx_rrect(fb, 80, 260, 1760, 560, 36, CARD);
    int x = 140, y = 300;
    char buf[160];
    switch (l->state) {
    case ST_SEARCH:
        y = line(l, fb, x, y, "Ищу сервер игры в вашей сети…", YELLOW);
        line(l, fb, x, y, "Это займёт несколько секунд.", DIM);
        break;
    case ST_OPENED:
    case ST_FOUND:
        y = line(l, fb, x, y, "Сервер найден", YELLOW);
        snprintf(buf, sizeof buf, "Адрес: %s", l->addr);
        y = line(l, fb, x, y, buf, WHITE);
        y = line(l, fb, x, y, l->state == ST_OPENED ? "Игра открыта в браузере PS4. Вернуться сюда — кнопка PS." : "Нажмите ○, чтобы открыть игру (закрыть окно игры — кнопка ○ в браузере).", WHITE);
        y += 20;
        y = line(l, fb, x, y, "Телефоны заходят на:", DIM);
        snprintf(buf, sizeof buf, "http://%s/play", l->addr);
        line(l, fb, x, y, buf, CYAN);
        break;
    case ST_NOBROWSER:
        y = line(l, fb, x, y, "Откройте браузер PS4 сами и введите адрес:", YELLOW);
        text_draw(fb, l->font_l, x, y + 10, l->url, CYAN, 1560);
        y += 90;
        line(l, fb, x, y, "Телефоны заходят на тот же адрес с «play» на конце.", DIM);
        break;
    case ST_NOTFOUND:
        y = line(l, fb, x, y, "Сервер не найден", PINK);
        y = line(l, fb, x, y, "Проверьте, что сервер запущен, а PS4 в той же сети.", WHITE);
        if (l->addr[0]) {
            snprintf(buf, sizeof buf, "Последний адрес: %s — нажмите ○, чтобы открыть его.", l->addr);
            line(l, fb, x, y, buf, DIM);
        }
        break;
    default:
        y = line(l, fb, x, y, "Нужен сервер игры в вашей сети. Он может быть:", WHITE);
        y = line(l, fb, x, y, "•  приложение «Мем-Пати ТВ» на Android TV;", DIM);
        y = line(l, fb, x, y, "•  server.py на компьютере.", DIM);
        y += 20;
        y = line(l, fb, x, y, "Нажмите ✕ — приложение найдёт сервер и откроет игру", YELLOW);
        y = line(l, fb, x, y, "в браузере PS4 на весь экран.", YELLOW);
        if (l->addr[0]) {
            snprintf(buf, sizeof buf, "Сохранённый адрес: %s (○ — открыть сразу)", l->addr);
            line(l, fb, x, y + 10, buf, CYAN);
        }
    }
    text_draw(fb, l->font_s, 100, 930, "✕  найти сервер и открыть игру        ○  открыть сохранённый адрес", WHITE, 1720);
}
