/**
 * @file    gfx.h
 * @brief   Tiny 2D drawing library for a 240x320 RGB565 frame buffer.
 *
 * Platform independent: big fills/copies go through gfx_port_fill() and
 * gfx_port_copy(). gfx.c has CPU versions (weak symbols, used on the PC);
 * display.c overrides them with the STM32 DMA2D engine.
 */
#ifndef GFX_LIB_H
#define GFX_LIB_H

#include <stdint.h>
#include "fonts.h"

#define GFX_W 240
#define GFX_H 320

/* 8-bit R,G,B -> RGB565 */
#define RGB565(r, g, b) ((uint16_t)((((r) & 0xF8u) << 8) | (((g) & 0xFCu) << 3) | ((b) >> 3)))

/* Frame buffer binding and clipping */
void      gfx_begin(uint16_t *fb);
uint16_t *gfx_fb(void);
void      gfx_set_clip(int x0, int y0, int x1, int y1);  /* x1/y1 exclusive */
void      gfx_reset_clip(void);

/* Shapes */
void gfx_fill(int x, int y, int w, int h, uint16_t c);
void gfx_clear(uint16_t c);
void gfx_pixel(int x, int y, uint16_t c);
void gfx_rect(int x, int y, int w, int h, int t, uint16_t c);        /* outline */
void gfx_rrect(int x, int y, int w, int h, int r, uint16_t c);       /* filled, rounded */
void gfx_circle(int cx, int cy, int r, uint16_t c);                  /* filled */
void gfx_line(int x0, int y0, int x1, int y1, uint16_t c);
void gfx_blend(int x, int y, int w, int h, uint16_t c, uint8_t alpha); /* tint a region */
void gfx_diamond(int cx, int cy, int r, uint16_t c);

/* Copy a region of another full-screen buffer, shifted by (dx, dy) */
void gfx_copy_from(const uint16_t *src, int x, int y, int w, int h, int dx, int dy);

/* Text (ST fonts: Font8/12/16/20/24, ASCII 32..126), scale 1..4 */
int  gfx_text(int x, int y, const char *s, const sFONT *f, uint16_t c, int scale);
int  gfx_text_w(const char *s, const sFONT *f, int scale);
void gfx_text_c(int cx, int y, const char *s, const sFONT *f, uint16_t c, int scale);
void gfx_text_r(int rx, int y, const char *s, const sFONT *f, uint16_t c, int scale);

/* Colour helpers */
uint16_t gfx_mix(uint16_t a, uint16_t b, uint8_t t);   /* t=0 -> a, 255 -> b */

/* Integer helpers for animations */
int gfx_tri(uint32_t t_ms, uint32_t period_ms, int amplitude); /* 0..amp..0 */

/* Back-end hooks (stride in pixels) */
void gfx_port_fill(uint16_t *dst, uint32_t stride, uint32_t w, uint32_t h, uint16_t c);
void gfx_port_copy(uint16_t *dst, const uint16_t *src, uint32_t stride, uint32_t w, uint32_t h);
void gfx_port_blend(uint16_t *dst, uint32_t stride, uint32_t w, uint32_t h, uint16_t c, uint8_t alpha);

#endif /* GFX_LIB_H */
