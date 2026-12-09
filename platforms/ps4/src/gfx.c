#include "gfx.h"
#include <stdlib.h>
#include <string.h>

typedef struct { uint32_t cp; uint16_t w, h; int16_t xoff, yoff, adv; uint16_t pad; uint32_t off; } Glyph;
struct Font { const Glyph *g; uint32_t n; int line_h, ascent; const uint8_t *alpha; };

void gfx_clear(Fb *fb, uint32_t c) {
    for (int y = 0; y < fb->h; y++) { uint32_t *r = fb->px + (size_t)y * fb->pitch; for (int x = 0; x < fb->w; x++) r[x] = c; }
}

void gfx_rect(Fb *fb, int x, int y, int w, int h, uint32_t c) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > fb->w) w = fb->w - x;
    if (y + h > fb->h) h = fb->h - y;
    for (int j = 0; j < h; j++) { uint32_t *r = fb->px + (size_t)(y + j) * fb->pitch + x; for (int i = 0; i < w; i++) r[i] = c; }
}

void gfx_rrect(Fb *fb, int x, int y, int w, int h, int r, uint32_t c) {
    if (r * 2 > h) r = h / 2;
    if (r * 2 > w) r = w / 2;
    gfx_rect(fb, x + r, y, w - 2 * r, h, c);
    gfx_rect(fb, x, y + r, r, h - 2 * r, c);
    gfx_rect(fb, x + w - r, y + r, r, h - 2 * r, c);
    for (int j = 0; j < r; j++) for (int i = 0; i < r; i++) {
        int dx = r - i - 1, dy = r - j - 1;
        if (dx * dx + dy * dy <= r * r) {
            gfx_rect(fb, x + i, y + j, 1, 1, c);
            gfx_rect(fb, x + w - 1 - i, y + j, 1, 1, c);
            gfx_rect(fb, x + i, y + h - 1 - j, 1, 1, c);
            gfx_rect(fb, x + w - 1 - i, y + h - 1 - j, 1, 1, c);
        }
    }
}

void gfx_blit_raw(Fb *fb, const uint32_t *src, int sw, int sh) {
    int w = sw < fb->w ? sw : fb->w, h = sh < fb->h ? sh : fb->h;
    for (int y = 0; y < h; y++) memcpy(fb->px + (size_t)y * fb->pitch, src + (size_t)y * sw, (size_t)w * 4);
}

static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

Font *font_load(const uint8_t *d, size_t len) {
    if (len < 20 || memcmp(d, "PFNT", 4)) return NULL;
    uint32_t n = rd32(d + 4);
    size_t table = 20, rec = 20;
    if (len < table + (size_t)n * rec) return NULL;
    Font *f = (Font *)calloc(1, sizeof *f);
    if (!f) return NULL;
    Glyph *g = (Glyph *)malloc(n * sizeof *g);
    if (!g) { free(f); return NULL; }
    for (uint32_t i = 0; i < n; i++) {
        const uint8_t *p = d + table + i * rec;
        g[i].cp = rd32(p); g[i].w = p[4] | p[5] << 8; g[i].h = p[6] | p[7] << 8;
        g[i].xoff = (int16_t)(p[8] | p[9] << 8); g[i].yoff = (int16_t)(p[10] | p[11] << 8);
        g[i].adv = (int16_t)(p[12] | p[13] << 8); g[i].pad = 0; g[i].off = rd32(p + 16);
    }
    f->g = g; f->n = n; f->line_h = (int)rd32(d + 8); f->ascent = (int)rd32(d + 12);
    f->alpha = d + table + (size_t)n * rec;
    return f;
}

void font_free(Font *f) { if (f) { free((void *)f->g); free(f); } }
int font_line_height(const Font *f) { return f->line_h; }

static const Glyph *find(const Font *f, uint32_t cp) {
    uint32_t lo = 0, hi = f->n;   /* table is sorted by codepoint (generator emits ascending ranges) */
    while (lo < hi) { uint32_t m = (lo + hi) / 2; if (f->g[m].cp < cp) lo = m + 1; else hi = m; }
    if (lo < f->n && f->g[lo].cp == cp) return &f->g[lo];
    for (uint32_t i = 0; i < f->n; i++) if (f->g[i].cp == cp) return &f->g[i];   /* unsorted tail (symbols) */
    return NULL;
}

static uint32_t next_cp(const char **s) {
    const unsigned char *p = (const unsigned char *)*s;
    uint32_t c = *p;
    if (c < 0x80) { *s += 1; return c; }
    if ((c & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) { *s += 2; return (c & 0x1F) << 6 | (p[1] & 0x3F); }
    if ((c & 0xF0) == 0xE0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80) { *s += 3; return (c & 0x0F) << 12 | (p[1] & 0x3F) << 6 | (p[2] & 0x3F); }
    if ((c & 0xF8) == 0xF0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80 && (p[3] & 0xC0) == 0x80) { *s += 4; return '?'; }
    *s += 1; return '?';
}

static int glyph_adv(const Font *f, uint32_t cp) {
    const Glyph *g = find(f, cp); if (!g) g = find(f, '?'); return g ? g->adv : 0;
}

int text_width(const Font *f, const char *s, int max_chars) {
    int w = 0, n = 0;
    while (*s && (max_chars < 0 || n < max_chars)) { w += glyph_adv(f, next_cp(&s)); n++; }
    return w;
}

static void blit_glyph(Fb *fb, const Font *f, const Glyph *g, int x, int y, uint32_t col) {
    int gx = x + g->xoff, gy = y + f->ascent + g->yoff;
    const uint8_t *a = f->alpha + g->off;
    unsigned cr = (col >> 16) & 255, cg = (col >> 8) & 255, cb = col & 255;
    for (int j = 0; j < g->h; j++) {
        int py = gy + j; if (py < 0 || py >= fb->h) continue;
        uint32_t *row = fb->px + (size_t)py * fb->pitch;
        for (int i = 0; i < g->w; i++) {
            int px = gx + i; if (px < 0 || px >= fb->w) continue;
            unsigned al = a[j * g->w + i]; if (!al) continue;
            uint32_t d = row[px];
            unsigned dr = (d >> 16) & 255, dg = (d >> 8) & 255, db = d & 255;
            dr += ((int)cr - (int)dr) * (int)al / 255; dg += ((int)cg - (int)dg) * (int)al / 255; db += ((int)cb - (int)db) * (int)al / 255;
            row[px] = 0xFF000000u | dr << 16 | dg << 8 | db;
        }
    }
}

int text_draw(Fb *fb, const Font *f, int x, int y, const char *s, uint32_t col, int max_w) {
    int total = text_width(f, s, -1), cx = x, ell = glyph_adv(f, 0x2026);
    int cut = max_w > 0 && total > max_w;
    int limit = cut ? max_w - ell : (1 << 30);
    while (*s) {
        uint32_t cp = next_cp(&s);
        int adv = glyph_adv(f, cp);
        if (cx - x + adv > limit) { if (cut) { const Glyph *e = find(f, 0x2026); if (e) blit_glyph(fb, f, e, cx, y, col), cx += e->adv; } break; }
        const Glyph *g = find(f, cp); if (!g) g = find(f, '?');
        if (g && g->w) blit_glyph(fb, f, g, cx, y, col);
        cx += adv;
    }
    return cx - x;
}
