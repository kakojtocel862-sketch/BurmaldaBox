#ifndef GFX_H
#define GFX_H
#include <stdint.h>
#include <stddef.h>

/* Framebuffer: 32-bit pixels, byte order B,G,R,A in memory (0xAARRGGBB as uint32 on little-endian). */
typedef struct { uint32_t *px; int w, h, pitch; /* pitch in pixels */ } Fb;

typedef struct Font Font;

#define RGB(r,g,b) (0xFF000000u | ((uint32_t)(r) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(b))

void  gfx_clear(Fb *fb, uint32_t c);
void  gfx_rect(Fb *fb, int x, int y, int w, int h, uint32_t c);
void  gfx_rrect(Fb *fb, int x, int y, int w, int h, int r, uint32_t c);   /* rounded, alpha-free */
void  gfx_blit_raw(Fb *fb, const uint32_t *src, int sw, int sh);          /* 1:1 copy, clipped */

Font *font_load(const uint8_t *data, size_t len);  /* data must outlive the font */
void  font_free(Font *f);
int   font_line_height(const Font *f);
int   text_width(const Font *f, const char *utf8, int max_chars);
/* Draws text with baseline-top at y; clipped to max_w px (adds "…" if cut). Returns drawn width. */
int   text_draw(Fb *fb, const Font *f, int x, int y, const char *utf8, uint32_t color, int max_w);

#endif
