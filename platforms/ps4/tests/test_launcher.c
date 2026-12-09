/* Проверка на ПК: разбор адреса, поиск сервера по UDP, переходы состояний, отрисовка экранов в PPM. */
#include "../src/launcher.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/wait.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static uint8_t *slurp(const char *p, size_t *n) {
    FILE *f = fopen(p, "rb"); if (!f) { perror(p); exit(2); }
    fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc(*n + 1); if (fread(b, 1, *n, f) != *n) exit(2); b[*n] = 0; fclose(f); return b;
}
static void dump(Fb *fb, const char *path) {
    FILE *f = fopen(path, "wb"); fprintf(f, "P6\n%d %d\n255\n", fb->w, fb->h);
    for (int y = 0; y < fb->h; y++) for (int x = 0; x < fb->w; x++) {
        uint32_t p = fb->px[y * fb->pitch + x]; fputc(p >> 16, f); fputc(p >> 8, f); fputc(p, f);
    }
    fclose(f);
}

/* Подделка server.py: отвечает «MEMEPARTY!8080» на «MEMEPARTY?» */
static pid_t start_responder(int port) {
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    int on = 1; setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
    struct sockaddr_in a; memset(&a, 0, sizeof a);
    a.sin_family = AF_INET; a.sin_port = htons((unsigned short)port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(s, (struct sockaddr *)&a, sizeof a) != 0) { perror("bind"); exit(2); }
    pid_t pid = fork();
    if (pid == 0) {
        for (;;) {
            char buf[64]; struct sockaddr_in from; socklen_t fl = sizeof from;
            int n = (int)recvfrom(s, buf, sizeof buf - 1, 0, (struct sockaddr *)&from, &fl);
            if (n >= 10 && !memcmp(buf, "MEMEPARTY?", 10)) sendto(s, "MEMEPARTY!8080", 14, 0, (struct sockaddr *)&from, fl);
        }
    }
    close(s);
    return pid;
}

static char opened[96], saved[64];
static int open_ret = 0;
static int fake_open(const char *u) { snprintf(opened, sizeof opened, "%s", u); return open_ret; }
static int fake_save(const char *a) { snprintf(saved, sizeof saved, "%s", a); return 0; }

int main(void) {
    char a[64];
    CHECK(normalize_addr("192.168.1.5", a, sizeof a) == 0 && !strcmp(a, "192.168.1.5:8080"));
    CHECK(normalize_addr(" http://10.0.0.7:9000/play\n", a, sizeof a) == 0 && !strcmp(a, "10.0.0.7:9000"));
    CHECK(normalize_addr("", a, sizeof a) != 0);
    CHECK(normalize_addr("a:99999", a, sizeof a) != 0);
    CHECK(normalize_addr("a<b>:80", a, sizeof a) != 0);

    pid_t resp = start_responder(48099);
    CHECK(discover_server("127.0.0.1", 48099, a, sizeof a, 500, 2) == 0 && !strcmp(a, "127.0.0.1:8080"));
    CHECK(discover_server("127.0.0.1", 48098, a, sizeof a, 150, 2) != 0);   /* никто не слушает */

    size_t ns, nl;
    uint8_t *fs = slurp("assets/font_32.bin", &ns), *fl = slurp("assets/font_56.bin", &nl);
    Launcher l; Platform p = { fake_open, fake_save };
    CHECK(launcher_init(&l, fs, ns, fl, nl, p) == 0);
    Fb fb = { calloc(1920 * 1080, 4), 1920, 1080, 1920 };

    launcher_draw(&l, &fb); dump(&fb, "/tmp/ps4_idle.ppm");
    launcher_button(&l, BTN_CIRCLE); CHECK(l.state == ST_IDLE);             /* адреса нет — ○ ничего не делает */
    launcher_button(&l, BTN_CROSS); CHECK(l.state == ST_SEARCH);
    launcher_draw(&l, &fb); dump(&fb, "/tmp/ps4_search.ppm");
    launcher_set_addr(&l, "192.168.1.5:8080");
    launcher_draw(&l, &fb); dump(&fb, "/tmp/ps4_search_known.ppm");
    CHECK(!strcmp(l.url, "http://192.168.1.5:8080/"));

    /* настоящий шаг поиска на 255.255.255.255 в песочнице ненадёжен — проверяем переходы вручную */
    l.state = ST_FOUND; l.want_open = 0; launcher_button(&l, BTN_CIRCLE);
    CHECK(l.state == ST_OPENED && !strcmp(opened, "http://192.168.1.5:8080/"));
    launcher_draw(&l, &fb); dump(&fb, "/tmp/ps4_opened.ppm");
    open_ret = 1; launcher_button(&l, BTN_CIRCLE); CHECK(l.state == ST_FOUND);   /* окно закрыто игроком */
    open_ret = -1; launcher_button(&l, BTN_CIRCLE); CHECK(l.state == ST_NOBROWSER);
    launcher_draw(&l, &fb); dump(&fb, "/tmp/ps4_nobrowser.ppm");
    l.state = ST_NOTFOUND; launcher_draw(&l, &fb); dump(&fb, "/tmp/ps4_notfound.ppm");

    kill(resp, SIGKILL); waitpid(resp, NULL, 0);
    launcher_free(&l); free(fb.px); free(fs); free(fl);
    if (fails) { printf("%d failed\n", fails); return 1; }
    puts("all ok");
    return 0;
}
