/**
 * @file    gfx.c
 * @brief   2D primitives on an RGB565 frame buffer (see gfx.h).
 */
#include "gfx.h"
#include <string.h>

static uint16_t *s_fb;
static int s_cx0 = 0, s_cy0 = 0, s_cx1 = GFX_W, s_cy1 = GFX_H;

/* ---------------- CPU back-end (overridden by DMA2D on the STM32) --------- */
__attribute__((weak)) void gfx_port_fill(uint16_t *dst, uint32_t stride, uint32_t w, uint32_t h, uint16_t c)
{
  for (uint32_t y = 0; y < h; y++)
  {
    uint16_t *p = dst + y * stride;
    for (uint32_t x = 0; x < w; x++)
    {
      p[x] = c;
    }
  }
}

__attribute__((weak)) void gfx_port_copy(uint16_t *dst, const uint16_t *src, uint32_t stride, uint32_t w, uint32_t h)
{
  for (uint32_t y = 0; y < h; y++)
  {
    const uint16_t *s = src + y * stride;
    uint16_t *d = dst + y * stride;
    for (uint32_t x = 0; x < w; x++)
    {
      d[x] = s[x];
    }
  }
}

/* ---------------- Binding / clip ------------------------------------------ */
void gfx_begin(uint16_t *fb)
{
  s_fb = fb;
  gfx_reset_clip();
}

uint16_t *gfx_fb(void)
{
  return s_fb;
}

void gfx_set_clip(int x0, int y0, int x1, int y1)
{
  s_cx0 = x0 < 0 ? 0 : x0;
  s_cy0 = y0 < 0 ? 0 : y0;
  s_cx1 = x1 > GFX_W ? GFX_W : x1;
  s_cy1 = y1 > GFX_H ? GFX_H : y1;
}

void gfx_reset_clip(void)
{
  s_cx0 = 0;
  s_cy0 = 0;
  s_cx1 = GFX_W;
  s_cy1 = GFX_H;
}

/* clip a rectangle; returns 0 when nothing is left */
static int clip(int *x, int *y, int *w, int *h)
{
  int x0 = *x, y0 = *y, x1 = *x + *w, y1 = *y + *h;
  if (x0 < s_cx0) x0 = s_cx0;
  if (y0 < s_cy0) y0 = s_cy0;
  if (x1 > s_cx1) x1 = s_cx1;
  if (y1 > s_cy1) y1 = s_cy1;
  if (x1 <= x0 || y1 <= y0)
  {
    return 0;
  }
  *x = x0;
  *y = y0;
  *w = x1 - x0;
  *h = y1 - y0;
  return 1;
}

/* ---------------- Shapes -------------------------------------------------- */
void gfx_fill(int x, int y, int w, int h, uint16_t c)
{
  if (!s_fb || !clip(&x, &y, &w, &h))
  {
    return;
  }
  uint16_t *dst = s_fb + y * GFX_W + x;
  if (w * h <= 48)
  {
    /* tiny rectangles: the CPU is faster than programming the DMA2D */
    for (int j = 0; j < h; j++)
    {
      uint16_t *p = dst + j * GFX_W;
      for (int i = 0; i < w; i++)
      {
        p[i] = c;
      }
    }
    return;
  }
  gfx_port_fill(dst, GFX_W, (uint32_t)w, (uint32_t)h, c);
}

void gfx_clear(uint16_t c)
{
  gfx_fill(0, 0, GFX_W, GFX_H, c);
}

void gfx_pixel(int x, int y, uint16_t c)
{
  if (s_fb && x >= s_cx0 && y >= s_cy0 && x < s_cx1 && y < s_cy1)
  {
    s_fb[y * GFX_W + x] = c;
  }
}

void gfx_rect(int x, int y, int w, int h, int t, uint16_t c)
{
  gfx_fill(x, y, w, t, c);
  gfx_fill(x, y + h - t, w, t, c);
  gfx_fill(x, y + t, t, h - 2 * t, c);
  gfx_fill(x + w - t, y + t, t, h - 2 * t, c);
}

void gfx_rrect(int x, int y, int w, int h, int r, uint16_t c)
{
  if (r <= 0)
  {
    gfx_fill(x, y, w, h, c);
    return;
  }
  if (r * 2 > w) r = w / 2;
  if (r * 2 > h) r = h / 2;
  gfx_fill(x, y + r, w, h - 2 * r, c);
  for (int j = 0; j < r; j++)
  {
    /* inset of row j from the corner: r - sqrt(r^2 - (r-j-0.5)^2) */
    int dy = r - j;
    int dx = 0;
    while ((dx + 1) * (dx + 1) + (dy - 1) * (dy - 1) <= r * r)
    {
      dx++;
    }
    int inset = r - dx;
    gfx_fill(x + inset, y + j, w - 2 * inset, 1, c);
    gfx_fill(x + inset, y + h - 1 - j, w - 2 * inset, 1, c);
  }
}

void gfx_circle(int cx, int cy, int r, uint16_t c)
{
  for (int dy = -r; dy <= r; dy++)
  {
    int dx = 0;
    while ((dx + 1) * (dx + 1) + dy * dy <= r * r + r)
    {
      dx++;
    }
    gfx_fill(cx - dx, cy + dy, 2 * dx + 1, 1, c);
  }
}

void gfx_diamond(int cx, int cy, int r, uint16_t c)
{
  for (int dy = -r; dy <= r; dy++)
  {
    int dx = r - (dy < 0 ? -dy : dy);
    gfx_fill(cx - dx, cy + dy, 2 * dx + 1, 1, c);
  }
}

void gfx_line(int x0, int y0, int x1, int y1, uint16_t c)
{
  int dx = x1 > x0 ? x1 - x0 : x0 - x1;
  int dy = y1 > y0 ? y0 - y1 : y1 - y0;
  int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
  int err = dx + dy;
  for (;;)
  {
    gfx_pixel(x0, y0, c);
    if (x0 == x1 && y0 == y1)
    {
      break;
    }
    int e2 = 2 * err;
    if (e2 >= dy) { err += dy; x0 += sx; }
    if (e2 <= dx) { err += dx; y0 += sy; }
  }
}

uint16_t gfx_mix(uint16_t a, uint16_t b, uint8_t t)
{
  uint32_t ra = a >> 11, ga = (a >> 5) & 0x3F, ba = a & 0x1F;
  uint32_t rb = b >> 11, gb = (b >> 5) & 0x3F, bb = b & 0x1F;
  uint32_t it = 255u - t;
  uint32_t r = (ra * it + rb * t + 127u) / 255u;
  uint32_t g = (ga * it + gb * t + 127u) / 255u;
  uint32_t bl = (ba * it + bb * t + 127u) / 255u;
  return (uint16_t)((r << 11) | (g << 5) | bl);
}

/* CPU version: out = c * alpha + dst * (1 - alpha), per 5/6/5 channel */
__attribute__((weak)) void gfx_port_blend(uint16_t *dst, uint32_t stride, uint32_t w, uint32_t h,
                                          uint16_t c, uint8_t alpha)
{
  uint32_t a = alpha, ia = 256u - alpha;
  uint32_t cr = (c >> 11) * a, cg = ((c >> 5) & 0x3F) * a, cb = (c & 0x1F) * a;
  for (uint32_t j = 0; j < h; j++)
  {
    uint16_t *p = dst + j * stride;
    for (uint32_t i = 0; i < w; i++)
    {
      uint32_t v = p[i];
      uint32_t r = ((v >> 11) * ia + cr) >> 8;
      uint32_t g = (((v >> 5) & 0x3F) * ia + cg) >> 8;
      uint32_t b = ((v & 0x1F) * ia + cb) >> 8;
      p[i] = (uint16_t)((r << 11) | (g << 5) | b);
    }
  }
}

void gfx_blend(int x, int y, int w, int h, uint16_t c, uint8_t alpha)
{
  if (!s_fb || !clip(&x, &y, &w, &h))
  {
    return;
  }
  gfx_port_blend(s_fb + y * GFX_W + x, GFX_W, (uint32_t)w, (uint32_t)h, c, alpha);
}

void gfx_copy_from(const uint16_t *src, int x, int y, int w, int h, int dx, int dy)
{
  int tx = x + dx, ty = y + dy;
  int ox = tx, oy = ty;
  if (!s_fb || !clip(&tx, &ty, &w, &h))
  {
    return;
  }
  /* shift the source window by what clipping removed */
  int sx = x + (tx - ox), sy = y + (ty - oy);
  if (sx < 0 || sy < 0 || sx + w > GFX_W || sy + h > GFX_H)
  {
    return;
  }
  gfx_port_copy(s_fb + ty * GFX_W + tx, src + sy * GFX_W + sx, GFX_W, (uint32_t)w, (uint32_t)h);
}

/* ---------------- Text ---------------------------------------------------- */
static void draw_glyph(int x, int y, char ch, const sFONT *f, uint16_t c, int scale)
{
  if (ch < ' ' || ch > '~')
  {
    ch = '?';
  }
  const int bpr = (f->Width + 7) / 8;                 /* bytes per row */
  const uint8_t *g = f->table + (ch - ' ') * f->Height * bpr;
  for (int row = 0; row < f->Height; row++)
  {
    uint32_t bits = 0;
    for (int b = 0; b < bpr; b++)
    {
      bits = (bits << 8) | g[row * bpr + b];
    }
    const int nbits = bpr * 8;
    for (int col = 0; col < f->Width; col++)
    {
      if (bits & (1u << (nbits - 1 - col)))
      {
        if (scale == 1)
        {
          gfx_pixel(x + col, y + row, c);
        }
        else
        {
          gfx_fill(x + col * scale, y + row * scale, scale, scale, c);
        }
      }
    }
  }
}

int gfx_text_w(const char *s, const sFONT *f, int scale)
{
  return (int)strlen(s) * f->Width * scale;
}

int gfx_text(int x, int y, const char *s, const sFONT *f, uint16_t c, int scale)
{
  int x0 = x;
  while (*s)
  {
    if (*s != ' ')
    {
      draw_glyph(x, y, *s, f, c, scale);
    }
    x += f->Width * scale;
    s++;
  }
  return x - x0;
}

void gfx_text_c(int cx, int y, const char *s, const sFONT *f, uint16_t c, int scale)
{
  gfx_text(cx - gfx_text_w(s, f, scale) / 2, y, s, f, c, scale);
}

void gfx_text_r(int rx, int y, const char *s, const sFONT *f, uint16_t c, int scale)
{
  gfx_text(rx - gfx_text_w(s, f, scale), y, s, f, c, scale);
}

int gfx_tri(uint32_t t_ms, uint32_t period_ms, int amplitude)
{
  uint32_t ph = t_ms % period_ms;
  uint32_t half = period_ms / 2u;
  uint32_t v = ph < half ? ph : period_ms - ph;
  return (int)((v * (uint32_t)amplitude) / half);
}
