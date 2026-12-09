/*
 * PS4 platform layer (OpenOrbis PS4 Toolchain): video out, DualShock 4, file loading.
 *
 * NOT compiled or run by the author: written from the toolchain samples' API as remembered.
 * Header/constant names occasionally differ between toolchain releases - if the compiler
 * complains, compare with samples/graphics and samples/pad in your OpenOrbis checkout.
 * All platform-specific code lives in this one file; the UI (app.c) is tested on a PC.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include <orbis/libkernel.h>
#include <orbis/VideoOut.h>
#include <orbis/Pad.h>
#include <orbis/UserService.h>

#include "launcher.h"
#include "net.h"

#define W 1920
#define H 1080
#define NBUF 2
/* В части релизов OpenOrbis этих имён нет — значения из Sony SDK (проверено сборкой: имена ниже компилятор не нашёл).
 * Если пиксели на экране окажутся с перепутанными цветами, замените формат на 0x80000000 (A8R8G8B8_SRGB). */
#define PSPS_VO_BUS_MAIN        0
#define PSPS_VO_FMT_BGRA_SRGB   0x80002200

#define ALIGN2M(x) (((x) + 0x1FFFFF) & ~(size_t)0x1FFFFF)

#define ASSET_DIR     "/app0/assets/"
#define DATA_DIR  "/data/memeparty"
#define ADDR_FILE DATA_DIR "/server.txt"

static uint8_t *read_file(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    if (sz < 0) { fclose(f); return NULL; }
    uint8_t *b = (uint8_t *)malloc((size_t)sz + 1);
    if (!b) { fclose(f); return NULL; }
    *n = fread(b, 1, (size_t)sz, f); b[*n] = 0; fclose(f);
    return b;
}

/* ---- video out -------------------------------------------------------- */
static int32_t video;
static void *fb_mem[NBUF];
static int cur;
static OrbisKernelEqueue flip_q;

static int video_init(void) {
    video = sceVideoOutOpen(ORBIS_USER_SERVICE_USER_ID_SYSTEM, PSPS_VO_BUS_MAIN, 0, NULL);
    if (video < 0) return -1;

    size_t one = ALIGN2M((size_t)W * H * 4), total = one * NBUF;
    off_t phys = 0; void *base = NULL;
    if (sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), total, 0x200000, 3, &phys) < 0) return -2;
    if (sceKernelMapDirectMemory(&base, total, ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_WRITE | ORBIS_KERNEL_PROT_GPU_ALL, 0, phys, 0x200000) < 0) return -3;
    for (int i = 0; i < NBUF; i++) fb_mem[i] = (uint8_t *)base + one * i;

    OrbisVideoOutBufferAttribute attr;
    sceVideoOutSetBufferAttribute(&attr, PSPS_VO_FMT_BGRA_SRGB,
                                  ORBIS_VIDEO_OUT_TILING_MODE_LINEAR, ORBIS_VIDEO_OUT_ASPECT_RATIO_16_9, W, H, W);
    if (sceVideoOutRegisterBuffers(video, 0, fb_mem, NBUF, &attr) < 0) return -4;
    sceVideoOutSetFlipRate(video, 0);
    sceKernelCreateEqueue(&flip_q, "meme_flip");
    sceVideoOutAddFlipEvent(flip_q, video, NULL);
    return 0;
}

static void present(void) {
    sceVideoOutSubmitFlip(video, cur, ORBIS_VIDEO_OUT_FLIP_VSYNC, 0);
    OrbisKernelEvent ev; int cnt = 0;
    sceKernelWaitEqueue(flip_q, &ev, 1, &cnt, NULL);   /* ~60 fps pacing */
    cur = (cur + 1) % NBUF;
}

#ifdef MEME_WEBDLG
static void fb_tmp_clear(void) {
    Fb f = { (uint32_t *)fb_mem[cur], W, H, W };
    gfx_clear(&f, RGB(20, 10, 43));
}
#endif

/* ---- pad -------------------------------------------------------------- */
static int32_t pad;

static int pad_init(void) {
    int32_t user = 0;
    sceUserServiceInitialize(NULL);
    sceUserServiceGetInitialUser(&user);
    scePadInit();
    pad = scePadOpen(user, ORBIS_PAD_PORT_TYPE_STANDARD, 0, NULL);
    return pad < 0 ? -1 : 0;
}

/* Edge-triggered with key repeat on D-pad up/down. */
static void poll_pad(Launcher *a) {
    static uint32_t prev; static int hold_frames;
    OrbisPadData d;
    if (scePadReadState(pad, &d) != 0) return;
    uint32_t now = d.buttons, edge = now & ~prev;
    struct { uint32_t mask; Btn b; } map[] = {
        { ORBIS_PAD_BUTTON_UP, BTN_UP }, { ORBIS_PAD_BUTTON_DOWN, BTN_DOWN },
        { ORBIS_PAD_BUTTON_LEFT, BTN_LEFT }, { ORBIS_PAD_BUTTON_RIGHT, BTN_RIGHT },
        { ORBIS_PAD_BUTTON_CROSS, BTN_CROSS }, { ORBIS_PAD_BUTTON_CIRCLE, BTN_CIRCLE },
        { ORBIS_PAD_BUTTON_L1, BTN_L1 }, { ORBIS_PAD_BUTTON_R1, BTN_R1 },
        { ORBIS_PAD_BUTTON_OPTIONS, BTN_OPTIONS },
    };
    for (unsigned i = 0; i < sizeof map / sizeof *map; i++) if (edge & map[i].mask) launcher_button(a, map[i].b);

    uint32_t vert = now & (ORBIS_PAD_BUTTON_UP | ORBIS_PAD_BUTTON_DOWN);
    hold_frames = vert ? hold_frames + 1 : 0;
    if (vert && hold_frames > 24 && hold_frames % 4 == 0) launcher_button(a, (vert & ORBIS_PAD_BUTTON_UP) ? BTN_UP : BTN_DOWN);
    prev = now;
}

/* ---- платформенные действия ------------------------------------------ */
/* Запуск системного браузера PS4 на адресе игры. Прототип объявлен здесь сам: в части релизов его нет в заголовках. */
extern int sceSystemServiceLaunchWebBrowser(const char *uri);

#ifdef MEME_WEBDLG
/* Браузер как окно внутри приложения (системный диалог). Включается Makefile, только если в тулчейне есть
 * заголовок orbis/WebBrowserDialog.h и библиотека. Имена взяты по памяти — при ошибке сборки сверьтесь с заголовком. */
#include <orbis/CommonDialog.h>
#include <orbis/WebBrowserDialog.h>

/* 1 — диалог показан и закрыт игроком; <0 — не получилось */
static int open_dialog(const char *url) {
    static int inited;
    if (!inited) {
        if (sceCommonDialogInitialize() < 0 || sceWebBrowserDialogInitialize() < 0) return -1;
        inited = 1;
    }
    OrbisWebBrowserDialogParam prm;
    memset(&prm, 0, sizeof prm);
    sceWebBrowserDialogParamInitialize(&prm);
    prm.url = url;
    prm.mode = ORBIS_WEB_BROWSER_DIALOG_MODE_DEFAULT;
    sceUserServiceGetInitialUser(&prm.userId);
    if (sceWebBrowserDialogOpen(&prm) < 0) return -2;
    for (;;) {                                   /* кадры нужны, чтобы система рисовала диалог поверх приложения */
        fb_tmp_clear();
        present();
        if (sceWebBrowserDialogUpdateStatus() != ORBIS_COMMON_DIALOG_STATUS_RUNNING) break;
    }
    sceWebBrowserDialogClose();
    sceWebBrowserDialogTerminate();
    return 1;
}
#endif

/* 1 — игра показана в окне приложения и закрыта; 0 — открыт системный браузер; <0 — ошибка */
static int open_url(const char *url) {
#ifdef MEME_WEBDLG
    int r = open_dialog(url);
    if (r > 0) return 1;
#endif
    return sceSystemServiceLaunchWebBrowser(url) >= 0 ? 0 : -1;
}

static int save_addr(const char *addr) {
    sceKernelMkdir(DATA_DIR, 0777);
    FILE *f = fopen(ADDR_FILE, "wb");
    if (!f) return -1;
    fputs(addr, f); fclose(f);
    return 0;
}

/* ---- main ------------------------------------------------------------- */
int main(void) {
    if (video_init() != 0) return 1;
    pad_init();      /* без геймпада приложение всё равно рисует */
    net_init();

    Fb fb = { (uint32_t *)fb_mem[0], W, H, W };

    size_t n = 0;
    uint8_t *splash = read_file(ASSET_DIR "splash.raw", &n);
    for (int i = 0; i < 120; i++) {
        fb.px = (uint32_t *)fb_mem[cur];
        if (splash && n >= (size_t)W * H * 4) gfx_blit_raw(&fb, (const uint32_t *)splash, W, H);
        else gfx_clear(&fb, RGB(20, 10, 43));
        present();
    }
    free(splash);

    size_t ns, nl;
    uint8_t *fs = read_file(ASSET_DIR "font_32.bin", &ns), *fl = read_file(ASSET_DIR "font_56.bin", &nl);
    Launcher app;
    Platform plat = { open_url, save_addr };
    if (!fs || !fl || launcher_init(&app, fs, ns, fl, nl, plat) != 0) return 2;   /* шрифты обязательны */

    size_t an; uint8_t *saved = read_file(ADDR_FILE, &an);
    if (saved) { launcher_set_addr(&app, (const char *)saved); free(saved); }

    for (;;) {
        poll_pad(&app);
        fb.px = (uint32_t *)fb_mem[cur];
        launcher_draw(&app, &fb);
        present();
        launcher_step(&app);      /* медленный поиск сервера — после того, как кадр с «Ищу…» уже показан */
    }
    return 0;
}
