/**
 * @file    ui.c
 * @brief   Renderer: draws every screen of AppCore into an RGB565 buffer.
 *          The whole frame is redrawn every vertical blank (double buffer),
 *          the static playfield (grid + obstacles) comes from a cache.
 */
#include "app_core.h"
#include "gfx.h"
#include "theme.h"
#include "ui.h"
#include <stdio.h>
#include <string.h>

static const Theme *T;
static int ox, oy;                       /* screen-shake offset of the field */

#define WHITE RGB565(0xFF, 0xFF, 0xFF)
#define BLACK RGB565(0x00, 0x00, 0x00)

static const int8_t SIN32[32] = {
  0, 2, 4, 6, 7, 8, 9, 10, 10, 10, 9, 8, 7, 6, 4, 2,
  0, -2, -4, -6, -7, -8, -9, -10, -10, -10, -9, -8, -7, -6, -4, -2
};

static inline int cell_x(int cx) { return FIELD_X0 + cx * CELL_PX + ox; }
static inline int cell_y(int cy) { return FIELD_Y0 + cy * CELL_PX + oy; }

static void dir_vec(Dir d, int *dx, int *dy)
{
  *dx = (d == DIR_RIGHT) - (d == DIR_LEFT);
  *dy = (d == DIR_DOWN) - (d == DIR_UP);
}

/* ======================================================================== */
/*  Playfield background cache                                               */
/* ======================================================================== */
static void build_bg(AppCore *a, uint16_t *bg)
{
  const SnakeGame *g = &a->game;
  gfx_begin(bg);
  ox = oy = 0;
  gfx_fill(0, HUD_H, GFX_W, GFX_H - HUD_H, T->border);
  for (int cy = 0; cy < GRID_ROWS; cy++)
  {
    for (int cx = 0; cx < GRID_COLS; cx++)
    {
      gfx_fill(cell_x(cx), cell_y(cy), CELL_PX, CELL_PX, ((cx + cy) & 1) ? T->grid_b : T->grid_a);
    }
  }
  for (int cy = 0; cy < GRID_ROWS; cy++)
  {
    for (int cx = 0; cx < GRID_COLS; cx++)
    {
      if (!snake_is_obstacle(g, cx, cy))
      {
        continue;
      }
      int x = cell_x(cx), y = cell_y(cy);
      gfx_fill(x, y, CELL_PX, CELL_PX, T->obstacle);
      if (!snake_is_obstacle(g, cx, cy - 1)) gfx_fill(x, y, CELL_PX, 2, T->obstacle_hi);
      if (!snake_is_obstacle(g, cx - 1, cy)) gfx_fill(x, y, 2, CELL_PX, T->obstacle_hi);
      if (!snake_is_obstacle(g, cx, cy + 1)) gfx_fill(x, y + CELL_PX - 2, CELL_PX, 2, T->obstacle_lo);
      if (!snake_is_obstacle(g, cx + 1, cy)) gfx_fill(x + CELL_PX - 2, y, 2, CELL_PX, T->obstacle_lo);
      gfx_fill(x + 5, y + 5, 2, 2, T->obstacle_lo);       /* rivet */
    }
  }
  a->bg_dirty = 0;
  a->bg_theme = a->settings.theme;
  a->bg_mode = g->mode;
  a->bg_layout = g->layout;
}

/* ======================================================================== */
/*  Small widgets                                                            */
/* ======================================================================== */
static void panel(int x, int y, int w, int h, int r)
{
  gfx_rrect(x, y, w, h, r, T->panel_edge);
  gfx_rrect(x + 2, y + 2, w - 4, h - 4, r > 2 ? r - 2 : 0, T->panel);
}

static void text_shadow_c(int cx, int y, const char *s, const sFONT *f, uint16_t c, int scale)
{
  gfx_text_c(cx + scale, y + scale, s, f, gfx_mix(T->bg, BLACK, 140), scale);
  gfx_text_c(cx, y, s, f, c, scale);
}

static void draw_toast(const AppCore *a)
{
  if (!a->toast[0])
  {
    return;
  }
  int w = gfx_text_w(a->toast, &Font12, 1) + 24;
  int x = (GFX_W - w) / 2, y = HUD_H + 12;
  gfx_rrect(x, y, w, 22, 11, T->panel_edge);
  gfx_rrect(x + 1, y + 1, w - 2, 20, 10, T->panel);
  gfx_text_c(GFX_W / 2, y + 5, a->toast, &Font12, T->text, 1);
}

static void icon_sound(int x, int y, uint8_t mode, uint16_t fg)
{
  if (mode == FBMODE_VIBE)
  {
    gfx_rect(x + 10, y + 6, 9, 18, 2, fg);              /* phone      */
    gfx_fill(x + 13, y + 20, 3, 2, fg);
    for (int i = 0; i < 3; i++)                         /* buzz lines */
    {
      gfx_fill(x + 5 - (i & 1), y + 9 + i * 4, 2, 3, fg);
      gfx_fill(x + 22 + (i & 1), y + 9 + i * 4, 2, 3, fg);
    }
    return;
  }
  gfx_fill(x + 5, y + 12, 4, 7, fg);                    /* speaker    */
  for (int i = 0; i < 5; i++)
  {
    gfx_fill(x + 9 + i, y + 12 - i, 1, 7 + 2 * i, fg);
  }
  if (mode == FBMODE_MUTE)
  {
    gfx_line(x + 17, y + 11, x + 24, y + 19, T->bad);
    gfx_line(x + 18, y + 11, x + 25, y + 19, T->bad);
    gfx_line(x + 24, y + 11, x + 17, y + 19, T->bad);
    gfx_line(x + 25, y + 11, x + 18, y + 19, T->bad);
  }
  else
  {
    gfx_fill(x + 17, y + 12, 2, 7, fg);                 /* waves      */
    gfx_fill(x + 21, y + 9, 2, 13, fg);
  }
}

static void icon_pause(int x, int y, uint16_t fg)
{
  gfx_fill(x + 8, y + 8, 4, 14, fg);
  gfx_fill(x + 16, y + 8, 4, 14, fg);
}

/* Little decorative snake following a sine wave (menu / splash) */
static void wave_snake(uint32_t now, int y0, int segs)
{
  const int span = GFX_W + 40;
  int head_x = (int)((now / 9u) % (uint32_t)span) - 20;
  for (int i = segs - 1; i >= 0; i--)
  {
    int x = head_x - i * 10;
    if (x < -20) x += span;
    int y = y0 + SIN32[((x + 40) / 7 + (int)(now / 60u)) & 31] / 2;
    uint16_t c = gfx_mix(T->snake_head, T->snake_tail, (uint8_t)(i * 255 / (segs - 1)));
    gfx_rrect(x - 5, y - 5, 10, 10, 3, c);
    if (i == 0)
    {
      gfx_fill(x + 1, y - 3, 2, 2, T->eye);
      gfx_fill(x + 1, y + 1, 2, 2, T->eye);
    }
  }
}

/* ======================================================================== */
/*  HUD                                                                      */
/* ======================================================================== */
static void draw_hud(const AppCore *a)
{
  const SnakeGame *g = &a->game;
  char buf[16];
  gfx_fill(0, 0, GFX_W, HUD_H, T->hud_bg);
  gfx_fill(0, HUD_H - 1, GFX_W, 1, T->hud_line);

  gfx_text(8, 4, "SCORE", &Font12, T->hud_label, 1);
  snprintf(buf, sizeof(buf), "%lu", (unsigned long)g->score);
  int pop = a->fx_eat_t0 && (a->now - a->fx_eat_t0) < 250u;
  int bpop = a->fx_bonus_t0 && (a->now - a->fx_bonus_t0) < 400u;
  gfx_text(7, 17, buf, &Font24, bpop ? T->bonus : (pop ? T->accent : T->hud_text), 1);

  if (g->mode == MODE_CAMPAIGN)
  {
    snprintf(buf, sizeof(buf), "STG %u/%u", (unsigned)(g->stage + 1u), (unsigned)CAMPAIGN_STAGES);
    gfx_text(102, 4, buf, &Font12, T->accent, 1);
    snprintf(buf, sizeof(buf), "%u/%u", (unsigned)g->stage_foods, (unsigned)g->stage_goal);
    gfx_text(101, 19, buf, &Font20, T->hud_text, 1);
  }
  else
  {
    uint32_t best = a->scores.top[g->mode < MODE_COUNT ? g->mode : 0][0].score;
    int beating = g->score > best;
    gfx_text(102, 4, beating ? "BEST!" : "BEST", &Font12, beating ? T->bonus : T->hud_label, 1);
    snprintf(buf, sizeof(buf), "%lu", (unsigned long)(beating ? g->score : best));
    gfx_text(101, 19, buf, &Font20, beating ? T->bonus : T->hud_text, 1);
  }

  /* speed indicator: five little bars */
  int lvl = (snake_base_speed((Level)g->level) - g->step_ms) / SPEED_STEP_MS;
  for (int i = 0; i < 5; i++)
  {
    uint16_t c = (i <= lvl / 2) ? T->accent : gfx_mix(T->hud_bg, T->hud_label, 90);
    gfx_fill(164, 34 - i * 6, 6, 4, c);
  }

  gfx_rrect(HUD_SOUND_X, HUD_BTN_Y, HUD_BTN_W, HUD_BTN_H, 6, T->panel);
  icon_sound(HUD_SOUND_X, HUD_BTN_Y, a->settings.feedback, T->hud_text);
  gfx_rrect(HUD_PAUSE_X, HUD_BTN_Y, HUD_BTN_W, HUD_BTN_H, 6, T->panel);
  icon_pause(HUD_PAUSE_X, HUD_BTN_Y, T->hud_text);

  if (g->has_bonus)
  {
    int w = (int)((uint32_t)GFX_W * g->bonus_ms_left / BONUS_LIFETIME_MS);
    gfx_fill(0, HUD_H - 3, w, 2, T->bonus);
  }
}

/* ======================================================================== */
/*  Playfield                                                                */
/* ======================================================================== */
static void draw_food(int cx, int cy, uint32_t now)
{
  int x = cell_x(cx) + 6, y = cell_y(cy) + 6;
  int g = gfx_tri(now, 900, 2);
  gfx_circle(x, y, 5 + g, T->food_glow);
  gfx_circle(x, y, 4, T->food);
  gfx_fill(x - 2, y - 2, 2, 2, gfx_mix(T->food, WHITE, 170));
  gfx_fill(x, y - 6, 1, 2, T->food_leaf);
  gfx_fill(x + 1, y - 6, 2, 1, T->food_leaf);
}

static void draw_bonus(const SnakeGame *g, uint32_t now)
{
  if (g->bonus_ms_left < 2000 && ((now / 110u) & 1u))
  {
    return;                                           /* blink at the end */
  }
  int x = cell_x(g->bonus.x) + 6, y = cell_y(g->bonus.y) + 6;
  int p = gfx_tri(now, 600, 2);
  gfx_diamond(x, y, 7 + p, T->bonus_glow);
  gfx_diamond(x, y, 5, T->bonus);
  gfx_fill(x - 1, y - 3, 2, 2, WHITE);
}

/* Draw the inset body rectangle of cell (cx,cy) extended by ext px in dir d */
static void seg_rect(int cx, int cy, Dir d, int ext, uint16_t c)
{
  int x = cell_x(cx) + 1, y = cell_y(cy) + 1, w = CELL_PX - 2, h = CELL_PX - 2;
  switch (d)
  {
    case DIR_RIGHT: w += ext; break;
    case DIR_LEFT:  x -= ext; w += ext; break;
    case DIR_DOWN:  h += ext; break;
    case DIR_UP:    y -= ext; h += ext; break;
    default: break;
  }
  gfx_fill(x, y, w, h, c);
}

static Dir dir_between(Cell from, Cell to)
{
  if (to.x > from.x) return DIR_RIGHT;
  if (to.x < from.x) return DIR_LEFT;
  if (to.y > from.y) return DIR_DOWN;
  return DIR_UP;
}

static uint16_t seg_color(int i, int len)
{
  uint8_t t = (uint8_t)(len > 1 ? (i * 255) / (len - 1) : 0);
  uint16_t c = gfx_mix(T->snake_head, T->snake_tail, t);
  return (i & 1) ? gfx_mix(c, BLACK, 28) : c;          /* subtle stripes */
}

static inline int abs_i(int v) { return v < 0 ? -v : v; }

static Dir opposite_dir(Dir d)
{
  switch (d)
  {
    case DIR_RIGHT: return DIR_LEFT;
    case DIR_LEFT:  return DIR_RIGHT;
    case DIR_DOWN:  return DIR_UP;
    default:        return DIR_DOWN;
  }
}

/* Draw the tail cell sliding out through an edge by `off` pixels */
static void seg_rect_retract_edge(int cx, int cy, Dir d_exit, int off, uint16_t c)
{
  int x = cell_x(cx) + 1, y = cell_y(cy) + 1, w = CELL_PX - 2, h = CELL_PX - 2;
  int rem = CELL_PX - off;
  if (rem <= 0) return;
  switch (d_exit)
  {
    case DIR_RIGHT: x += off; w = rem; break;
    case DIR_LEFT:  x -= 1;   w = rem; break;
    case DIR_DOWN:  y += off; h = rem; break;
    case DIR_UP:    y -= 1;   h = rem; break;
    default: break;
  }
  gfx_fill(x, y, w, h, c);
}

static void draw_head_at(const AppCore *a, const SnakeGame *g, int hx, int hy, Dir d, int dead)
{
  int fx, fy;
  dir_vec(d, &fx, &fy);
  int sx = -fy, sy = fx;                                /* side vector     */
  uint16_t hc = T->snake_head;
  if (dead && ((a->now - a->fx_crash_t0) / 90u) & 1u)
  {
    hc = T->border_hit;
  }
  gfx_rrect(hx, hy, CELL_PX, CELL_PX, 4, hc);

  int cx = hx + 6, cy = hy + 6;
  for (int e = -1; e <= 1; e += 2)
  {
    int ex = cx + fx * 1 + sx * 3 * e - 1;
    int ey = cy + fy * 1 + sy * 3 * e - 1;
    if (dead)
    {
      gfx_line(ex - 1, ey - 1, ex + 2, ey + 2, T->pupil);   /* x_x */
      gfx_line(ex + 2, ey - 1, ex - 1, ey + 2, T->pupil);
    }
    else
    {
      gfx_fill(ex, ey, 3, 3, T->eye);
      gfx_fill(ex + 1 + fx, ey + 1 + fy, 1 + (fx == 0), 1 + (fy == 0), T->pupil);
    }
  }

  /* tongue: flicks when food is straight ahead */
  if (!dead && snake_food_ahead(g, 3) && ((a->now / 120u) % 4u) != 0u)
  {
    int tx = cx + fx * 6, ty = cy + fy * 6;
    for (int k = 0; k < 4; k++)
    {
      gfx_pixel(tx + fx * k, ty + fy * k, T->tongue);
      gfx_pixel(tx + fx * k - (fx == 0), ty + fy * k - (fy == 0), T->tongue);
    }
    int ex = tx + fx * 4, ey = ty + fy * 4;
    gfx_pixel(ex + sx, ey + sy, T->tongue);
    gfx_pixel(ex - sx - (fx == 0) * 1, ey - sy - (fy == 0) * 1, T->tongue);
  }
}

static void draw_snake(const AppCore *a, int live)
{
  const SnakeGame *g = &a->game;
  const int len = g->length;
  int off = 0;
  Cell h = snake_segment(g, 0);
  Cell next;
  int can_move = live && g->status == SNK_RUNNING && snake_next_cell(g, &next) &&
                 !snake_is_obstacle(g, next.x, next.y);
  int next_wraps = can_move && (abs_i((int)next.x - (int)h.x) > 1 || abs_i((int)next.y - (int)h.y) > 1);
  if (can_move)
  {
    off = (snake_progress(g) * CELL_PX) / 256;
  }

  /* clip strictly to the inner playfield so wrapping segments never bleed onto the border */
  gfx_set_clip(FIELD_X0 + ox, FIELD_Y0 + oy,
               FIELD_X0 + GRID_COLS * CELL_PX + ox, FIELD_Y0 + GRID_ROWS * CELL_PX + oy);

  /* body, tail first so that the head ends up on top */
  for (int i = len - 1; i >= 1; i--)
  {
    Cell older = snake_segment(g, (uint16_t)i);
    Cell newer = snake_segment(g, (uint16_t)(i - 1));
    int wrapped = (abs_i((int)newer.x - (int)older.x) > 1) || (abs_i((int)newer.y - (int)older.y) > 1);
    if (wrapped)
    {
      uint16_t c = seg_color(i, len);
      Dir d_exit;
      if (older.x == GRID_COLS - 1 && newer.x == 0)      d_exit = DIR_RIGHT;
      else if (older.x == 0 && newer.x == GRID_COLS - 1) d_exit = DIR_LEFT;
      else if (older.y == GRID_ROWS - 1 && newer.y == 0) d_exit = DIR_DOWN;
      else                                               d_exit = DIR_UP;

      seg_rect(newer.x, newer.y, opposite_dir(d_exit), CELL_PX, c);
      if (i == len - 1 && can_move && g->grow == 0)
      {
        seg_rect_retract_edge(older.x, older.y, d_exit, off, c);
      }
      else
      {
        seg_rect(older.x, older.y, d_exit, CELL_PX, c);
      }
      continue;
    }
    int ext = CELL_PX;
    if (i == len - 1 && can_move && g->grow == 0)
    {
      ext = CELL_PX - off;                              /* tail retracts  */
    }
    seg_rect(newer.x, newer.y, dir_between(newer, older), ext, seg_color(i, len));
  }

  /* head */
  Dir d = (g->status == SNK_RUNNING) ? snake_next_dir(g) : g->dir;
  int fx, fy;
  dir_vec(d, &fx, &fy);
  int dead = (g->status == SNK_DEAD);
  if (can_move)
  {
    seg_rect(h.x, h.y, d, off, T->snake_head);
  }
  int hx = cell_x(h.x) + fx * off, hy = cell_y(h.y) + fy * off;
  draw_head_at(a, g, hx, hy, d, dead);

  /* when wrapping across an edge, draw the emerging head simultaneously on the opposite side */
  if (next_wraps && off > 0)
  {
    int hx2 = cell_x(next.x) - fx * (CELL_PX - off);
    int hy2 = cell_y(next.y) - fy * (CELL_PX - off);
    draw_head_at(a, g, hx2, hy2, d, dead);
  }

  gfx_set_clip(0, HUD_H, GFX_W, GFX_H);
}

static void draw_field(AppCore *a, uint16_t *bg, int live)
{
  const SnakeGame *g = &a->game;
  uint32_t ct = a->now - a->fx_crash_t0;
  int crashing = (g->status == SNK_DEAD) && a->fx_crash_t0 && ct < 1200u;

  ox = oy = 0;
  if (crashing && ct < 450u)
  {
    int amp = (int)(5u * (450u - ct) / 450u);
    ox = ((ct / 30u) & 1u) ? amp : -amp;
    oy = ((ct / 45u) & 1u) ? amp / 2 : -(amp / 2);
  }

  gfx_set_clip(0, HUD_H, GFX_W, GFX_H);
  if (ox || oy)
  {
    gfx_fill(0, HUD_H, GFX_W, GFX_H - HUD_H, T->border);
  }
  gfx_copy_from(bg, 0, HUD_H, GFX_W, GFX_H - HUD_H, ox, oy);

  /* frame colour: normal / proximity warning / crash flash */
  uint16_t bc = T->border;
  if (crashing)
  {
    bc = ((ct / 90u) & 1u) ? T->border : T->border_hit;
  }
  else if (g->status == SNK_DEAD)
  {
    bc = T->border_hit;
  }
  else if (g->near_wall && live)
  {
    bc = gfx_mix(T->border, T->border_warn, (uint8_t)(140 + gfx_tri(a->now, 400, 115)));
  }
  gfx_rect(ox, HUD_H + oy, GFX_W, GFX_H - HUD_H, BORDER_PX, bc);
  if (g->mode == MODE_WRAP)
  {
    /* dashed notches indicate pass-through edges */
    for (int x = BORDER_PX; x < GFX_W - BORDER_PX; x += 12)
    {
      gfx_fill(x + ox, HUD_H + oy, 6, BORDER_PX, T->grid_a);
      gfx_fill(x + ox, GFX_H - BORDER_PX + oy, 6, BORDER_PX, T->grid_a);
    }
    for (int y = HUD_H + BORDER_PX; y < GFX_H - BORDER_PX; y += 12)
    {
      gfx_fill(ox, y + oy, BORDER_PX, 6, T->grid_a);
      gfx_fill(GFX_W - BORDER_PX + ox, y + oy, BORDER_PX, 6, T->grid_a);
    }
  }
  else
  {
    gfx_rect(ox + BORDER_PX - 1, HUD_H + oy + BORDER_PX - 1, GFX_W - 2 * (BORDER_PX - 1),
             GFX_H - HUD_H - 2 * (BORDER_PX - 1), 1, gfx_mix(bc, WHITE, 90));
  }

  if (g->has_food)
  {
    draw_food(g->food.x, g->food.y, a->now);
  }
  if (g->has_bonus)
  {
    draw_bonus(g, a->now);
  }
  draw_snake(a, live);

  if (crashing && ct < 160u)
  {
    gfx_blend(0, HUD_H, GFX_W, GFX_H - HUD_H, T->border_hit, (uint8_t)(110u * (160u - ct) / 160u));
  }
  gfx_reset_clip();
  ox = oy = 0;
}

/* ======================================================================== */
/*  Screens                                                                  */
/* ======================================================================== */
static void draw_title(int cy, uint32_t now)
{
  (void)now;
  text_shadow_c(GFX_W / 2, cy, "SNAKE", &Font24, T->accent, 2);
}

static void draw_splash(AppCore *a)
{
  uint32_t t = a->now - a->screen_t0;
  gfx_clear(T->bg);
  int y = (t < 500u) ? (int)(-50 + (int)t * 136 / 500) : 86;
  draw_title(y, a->now);
  wave_snake(a->now, 158, 12);
  gfx_text_c(GFX_W / 2, 186, "IT4210 EMBEDDED SYSTEMS", &Font12, T->text, 1);
  gfx_text_c(GFX_W / 2, 202, "STM32F429I-DISC1 + FreeRTOS", &Font12, T->text_dim, 1);
  gfx_text_c(GFX_W / 2, 236, app_boot_name(a->boot_cause), &Font12, T->accent, 1);
  int w = (int)(t > 1600u ? 160u : t / 10u);
  gfx_rrect(40, 280, 160, 8, 4, T->panel);
  gfx_rrect(40, 280, w < 8 ? 8 : w, 8, 4, T->accent);
}

static void draw_menu(AppCore *a)
{
  char buf[24];
  gfx_clear(T->bg);
  uint16_t dot = gfx_mix(T->bg, T->text_dim, 70);
  for (int y = 8; y < GFX_H; y += 16)
  {
    for (int x = 8; x < GFX_W; x += 16)
    {
      gfx_pixel(x, y, dot);
    }
  }
  draw_title(16, a->now);
  wave_snake(a->now, 80, 9);

  for (int i = 0; i < MI_COUNT; i++)
  {
    int y = MENU_Y0 + i * MENU_ROW;
    int sel = (i == a->menu_sel);
    if (i == MI_PLAY)
    {
      int pulse = sel ? gfx_tri(a->now, 1000, 2) : 0;
      gfx_rrect(48 - pulse, y + 1 - pulse / 2, 144 + 2 * pulse, 22 + pulse, 8,
                sel ? T->select_bg : T->panel_edge);
      if (!sel)
      {
        gfx_rrect(50, y + 3, 140, 18, 7, T->panel);
      }
      gfx_text_c(GFX_W / 2, y + 4, "PLAY", &Font16, sel ? T->select_text : T->accent, 1);
      continue;
    }
    uint16_t fg = sel ? T->select_text : T->text;
    uint16_t vc = sel ? T->select_text : T->accent;
    if (sel)
    {
      gfx_rrect(8, y + 1, 224, 22, 7, T->select_bg);
    }
    const char *label = "", *val = NULL;
    switch (i)
    {
      case MI_MODE:     label = "MODE";     val = app_mode_name(a->settings.mode); break;
      case MI_LEVEL:    label = "LEVEL";    val = app_level_name(a->settings.level); break;
      case MI_THEME:    label = "THEME";    val = theme_get(a->settings.theme)->name; break;
      case MI_FEEDBACK: label = "FEEDBACK"; val = app_feedback_name(a->settings.feedback); break;
      case MI_CONTROL:  label = "CONTROL";  val = app_control_name(a->settings.control); break;
      case MI_SCORES:   label = "HIGH SCORES"; break;
      case MI_DIAG:     label = "DIAGNOSTICS"; break;
      default: break;
    }
    gfx_text(18, y + 4, label, &Font16, fg, 1);
    if (val)
    {
      snprintf(buf, sizeof(buf), sel ? "<%s>" : "%s", val);
      gfx_text_r(224, y + 4, buf, &Font16, vc, 1);
    }
    else
    {
      gfx_text_r(224, y + 4, ">", &Font16, vc, 1);
    }
  }

  gfx_text_c(GFX_W / 2, 302, "JOY:MOVE   SW / B1:OK", &Font12, T->text_dim, 1);
}

static void draw_play(AppCore *a, uint16_t *bg, int live)
{
  draw_hud(a);
  draw_field(a, bg, live);
}

static void draw_countdown(AppCore *a, uint16_t *bg)
{
  draw_play(a, bg, 0);
  uint32_t t = (a->now - a->screen_t0) % 600u;
  int r = 30 + (int)(t < 120u ? (120u - t) / 12u : 0u);
  gfx_circle(GFX_W / 2, 182, r + 2, T->panel_edge);
  gfx_circle(GFX_W / 2, 182, r, T->panel);
  if (a->countdown > 0)
  {
    char s[2] = { (char)('0' + a->countdown), 0 };
    gfx_text_c(GFX_W / 2, 182 - 36, s, &Font24, T->accent, 3);
  }
  else
  {
    gfx_text_c(GFX_W / 2, 182 - 24, "GO!", &Font24, T->good, 2);
  }
  if (a->game.mode == MODE_CAMPAIGN)
  {
    char sbuf[28];
    snprintf(sbuf, sizeof(sbuf), "STAGE %u/%u", (unsigned)(a->game.stage + 1u), (unsigned)CAMPAIGN_STAGES);
    gfx_text_c(GFX_W / 2, 232, sbuf, &Font16, T->accent, 1);
    gfx_text_c(GFX_W / 2, 252, snake_stage_name(a->game.stage), &Font12, T->text, 1);
  }
  else if (a->game.steps == 0)
  {
    gfx_text_c(GFX_W / 2, 236, app_level_name(a->game.level), &Font16, T->text, 1);
  }
}

static void draw_pause(AppCore *a, uint16_t *bg)
{
  static const char *const ITEMS[PI_COUNT] = { "RESUME", "RESTART", "MENU" };
  char buf[32];
  draw_play(a, bg, 0);
  gfx_blend(0, HUD_H, GFX_W, GFX_H - HUD_H, T->overlay, 150);
  panel(PAUSE_X, PAUSE_Y, PAUSE_W, PAUSE_H, 10);
  gfx_text_c(GFX_W / 2, PAUSE_Y + 14, "PAUSED", &Font20, T->accent, 1);
  snprintf(buf, sizeof(buf), "SCORE %lu  LEN %u", (unsigned long)a->game.score, (unsigned)a->game.length);
  gfx_text_c(GFX_W / 2, PAUSE_Y + 38, buf, &Font12, T->text_dim, 1);
  for (int i = 0; i < PI_COUNT; i++)
  {
    int y = PAUSE_ITEMS_Y + i * PANEL_ROW;
    int sel = (i == a->pause_sel);
    if (sel)
    {
      gfx_rrect(PAUSE_X + 14, y, PAUSE_W - 28, 26, 7, T->select_bg);
    }
    gfx_text_c(GFX_W / 2, y + 5, ITEMS[i], &Font16, sel ? T->select_text : T->text, 1);
  }
  gfx_text_c(GFX_W / 2, PAUSE_Y + PAUSE_H - 18, "B1:RESUME   SW:OK", &Font12, T->text_dim, 1);
}

static void draw_crash(AppCore *a, uint16_t *bg)
{
  draw_play(a, bg, 0);
  uint32_t t = a->now - a->screen_t0;
  if (t > 350u)
  {
    const char *msg = a->game.death == DEATH_WALL ? "BONK!" :
                      (a->game.death == DEATH_SELF ? "OUCH!" : "CRASH!");
    text_shadow_c(GFX_W / 2, 160, msg, &Font24, T->border_hit, 2);
  }
}

static void draw_gameover(AppCore *a, uint16_t *bg)
{
  static const char *const ITEMS[GI_COUNT] = { "PLAY AGAIN", "MENU" };
  char buf[40];
  const SnakeGame *g = &a->game;
  draw_play(a, bg, 0);
  gfx_blend(0, HUD_H, GFX_W, GFX_H - HUD_H, T->overlay, 165);
  panel(OVER_X, OVER_Y, OVER_W, OVER_H, 12);

  int won = (g->status == SNK_WON);
  gfx_text_c(GFX_W / 2, OVER_Y + 12, won ? "YOU WIN!" : "GAME OVER", &Font24, won ? T->good : T->bad, 1);
  const char *why = won ? (g->mode == MODE_CAMPAIGN ? "ALL 5 STAGES CLEARED" : "THE BOARD IS FULL") :
                    g->death == DEATH_WALL ? "YOU HIT THE WALL" :
                    g->death == DEATH_SELF ? "YOU BIT YOURSELF" : "YOU HIT AN OBSTACLE";
  gfx_text_c(GFX_W / 2, OVER_Y + 40, why, &Font12, T->text_dim, 1);
  gfx_text_c(GFX_W / 2, OVER_Y + 60, "SCORE", &Font12, T->text, 1);
  snprintf(buf, sizeof(buf), "%lu", (unsigned long)a->last_score);
  gfx_text_c(GFX_W / 2, OVER_Y + 74, buf, &Font24, T->accent, 2);

  if (a->new_rank >= 0)
  {
    if (((a->now / 300u) & 1u) == 0u)
    {
      snprintf(buf, sizeof(buf), "NEW RECORD! #%d", a->new_rank + 1);
      gfx_text_c(GFX_W / 2, OVER_Y + 126, buf, &Font16, T->bonus, 1);
    }
  }
  else
  {
    snprintf(buf, sizeof(buf), "BEST %lu",
             (unsigned long)a->scores.top[g->mode < MODE_COUNT ? g->mode : 0][0].score);
    gfx_text_c(GFX_W / 2, OVER_Y + 126, buf, &Font16, T->text_dim, 1);
  }
  snprintf(buf, sizeof(buf), "LEN %u  FOOD %u  %s", (unsigned)g->length, (unsigned)(g->foods + g->bonuses),
           app_level_name(g->level));
  gfx_text_c(GFX_W / 2, OVER_Y + 148, buf, &Font12, T->text_dim, 1);

  for (int i = 0; i < GI_COUNT; i++)
  {
    int y = OVER_ITEMS_Y + i * PANEL_ROW;
    int sel = (i == a->over_sel);
    if (sel)
    {
      gfx_rrect(OVER_X + 20, y, OVER_W - 40, 26, 7, T->select_bg);
    }
    gfx_text_c(GFX_W / 2, y + 5, ITEMS[i], &Font16, sel ? T->select_text : T->text, 1);
  }
}

static void draw_scores(AppCore *a)
{
  static const uint16_t MEDAL[HS_COUNT] = {
    RGB565(0xFF, 0xC8, 0x2E), RGB565(0xC9, 0xD1, 0xE0), RGB565(0xD8, 0x8A, 0x4A)
  };
  uint8_t mode = a->scores_mode < MODE_COUNT ? a->scores_mode : 0;
  char buf[40];
  gfx_clear(T->bg);
  text_shadow_c(GFX_W / 2, 10, "HIGH SCORES", &Font20, T->accent, 1);

  /* mode selector pill: < CLASSIC > */
  gfx_rrect(24, 36, GFX_W - 48, 22, 8, T->panel_edge);
  gfx_rrect(26, 38, GFX_W - 52, 18, 6, T->panel);
  snprintf(buf, sizeof(buf), "< %s >", app_mode_name(mode));
  gfx_text_c(GFX_W / 2, 41, buf, &Font12, T->accent, 1);

  for (int i = 0; i < HS_COUNT; i++)
  {
    const ScoreEntry *e = &a->scores.top[mode][i];
    int y = 66 + i * 68;
    panel(12, y, 216, 58, 10);
    gfx_circle(42, y + 29, 16, MEDAL[i]);
    gfx_circle(42, y + 29, 12, gfx_mix(MEDAL[i], WHITE, 60));
    buf[0] = (char)('1' + i);
    buf[1] = 0;
    gfx_text_c(42, y + 21, buf, &Font16, BLACK, 1);
    if (e->score == 0)
    {
      gfx_text(72, y + 17, "---", &Font24, T->text_dim, 1);
      continue;
    }
    snprintf(buf, sizeof(buf), "%lu", (unsigned long)e->score);
    gfx_text(72, y + 7, buf, &Font24, T->text, 1);
    snprintf(buf, sizeof(buf), "%s  LEN %u", app_level_name(e->level), (unsigned)e->length);
    gfx_text(72, y + 36, buf, &Font12, T->text_dim, 1);
  }
  if (a->clear_armed)
  {
    if (((a->now / 250u) & 1u) == 0u)
    {
      gfx_text_c(GFX_W / 2, 280, "PRESS SW AGAIN TO CLEAR", &Font12, T->bad, 1);
    }
  }
  else
  {
    gfx_text_c(GFX_W / 2, 280, "LEFT/RIGHT: MODE  SW: BACK", &Font12, T->text_dim, 1);
  }
  gfx_text_c(GFX_W / 2, 298, "HOLD SW 1s: CLEAR MODE", &Font12, T->text_dim, 1);
}

static const char *dir_name(uint8_t d)
{
  switch (d)
  {
    case DIR_UP:    return "UP";
    case DIR_DOWN:  return "DOWN";
    case DIR_LEFT:  return "LEFT";
    case DIR_RIGHT: return "RIGHT";
    default:        return "CENTER";
  }
}

static void bar(int x, int y, int w, int h, int value, int range, uint16_t c)
{
  /* centred bar: value in [-range, range] */
  gfx_fill(x, y, w, h, T->panel);
  int mid = x + w / 2;
  int len = value * (w / 2) / range;
  if (len > w / 2) len = w / 2;
  if (len < -w / 2) len = -w / 2;
  if (len >= 0) gfx_fill(mid, y, len, h, c);
  else          gfx_fill(mid + len, y, -len, h, c);
  gfx_fill(mid, y - 1, 1, h + 2, T->text_dim);
}

static void draw_diag(AppCore *a)
{
  static const char *const BTNS[DI_COUNT] = { "BUZZER", "MOTOR", "BACK" };
  const DiagInfo *d = &a->diag;
  char buf[48];
  gfx_clear(T->bg);
  gfx_fill(0, 0, GFX_W, 26, T->hud_bg);
  gfx_fill(0, 26, GFX_W, 1, T->hud_line);
  gfx_text(8, 5, "DIAGNOSTICS", &Font16, T->accent, 1);
  snprintf(buf, sizeof(buf), "%u FPS", (unsigned)a->fps);
  gfx_text_r(232, 8, buf, &Font12, T->text, 1);

  /* joystick: 2-D view with the dead zone */
  gfx_text(8, 32, "JOYSTICK", &Font12, T->accent, 1);
  const int bx = 8, by = 46, bs = 66;
  gfx_rect(bx, by, bs, bs, 1, T->panel_edge);
  gfx_fill(bx + 1, by + 1, bs - 2, bs - 2, T->panel);
  int cx = bx + 1 + (int)d->center_x * (bs - 3) / 4095;
  int cy = by + 1 + (int)d->center_y * (bs - 3) / 4095;
  int dz = JOY_DEADZONE * (bs - 3) / 4095;
  gfx_rect(cx - dz, cy - dz, 2 * dz + 1, 2 * dz + 1, 1, T->text_dim);
  int px = bx + 1 + (int)d->adc_x * (bs - 3) / 4095;
  int py = by + 1 + (int)d->adc_y * (bs - 3) / 4095;
  gfx_circle(px, py, 3, d->joy_dir ? T->good : T->accent);

  snprintf(buf, sizeof(buf), "X %4u  c%4u", d->adc_x, d->center_x);
  gfx_text(82, 46, buf, &Font12, T->text, 1);
  snprintf(buf, sizeof(buf), "Y %4u  c%4u", d->adc_y, d->center_y);
  gfx_text(82, 60, buf, &Font12, T->text, 1);
  snprintf(buf, sizeof(buf), "DIR %s", dir_name(d->joy_dir));
  gfx_text(82, 74, buf, &Font12, d->joy_dir ? T->good : T->text, 1);
  gfx_text(82, 88, "SW", &Font12, T->text, 1);
  gfx_rrect(100, 87, 30, 13, 4, d->sw_down ? T->good : T->panel);
  gfx_text(140, 88, "B1", &Font12, T->text, 1);
  gfx_rrect(158, 87, 30, 13, 4, d->b1_down ? T->good : T->panel);
  if (d->touch_down)
  {
    snprintf(buf, sizeof(buf), "TOUCH %3d,%3d", d->touch_x, d->touch_y);
    gfx_circle(d->touch_x, d->touch_y, 4, T->accent2);
  }
  else
  {
    snprintf(buf, sizeof(buf), "TOUCH --");
  }
  gfx_text(82, 102, buf, &Font12, T->text, 1);

  /* gyro */
  const char *chip = !d->gyro_ok ? "NOT FOUND" : (d->gyro_id == 0xD3 ? "I3G4250D" : "L3GD20");
  snprintf(buf, sizeof(buf), "GYRO %s", chip);
  gfx_text(8, 120, buf, &Font12, T->accent, 1);
  snprintf(buf, sizeof(buf), "X%+5d Y%+5d Z%+5d dps", d->gyro_dps[0], d->gyro_dps[1], d->gyro_dps[2]);
  gfx_text(8, 134, buf, &Font12, T->text, 1);
  for (int i = 0; i < 3; i++)
  {
    bar(8, 150 + i * 6, 224, 4, d->gyro_dps[i], 250, i == 0 ? T->bad : (i == 1 ? T->good : T->accent));
  }

  /* system */
  gfx_text(8, 172, "SYSTEM", &Font12, T->accent, 1);
  snprintf(buf, sizeof(buf), "CPU %3u%%  FRAME %2ums", d->cpu_load, (unsigned)a->frame_ms);
  gfx_text(8, 186, buf, &Font12, T->text, 1);
  gfx_fill(176, 188, 56, 8, T->panel);
  gfx_fill(176, 188, d->cpu_load * 56 / 100, 8, d->cpu_load > 80 ? T->bad : T->good);
  snprintf(buf, sizeof(buf), "HEAP %lu free, min %lu", (unsigned long)d->heap_free, (unsigned long)d->heap_min);
  gfx_text(8, 200, buf, &Font12, T->text, 1);
  snprintf(buf, sizeof(buf), "STACK g%u i%u f%u s%u", d->stack_free[0], d->stack_free[1],
           d->stack_free[2], d->stack_free[3]);
  gfx_text(8, 214, buf, &Font12, T->text, 1);
  unsigned long up = d->uptime_s;
  snprintf(buf, sizeof(buf), "UP %02lu:%02lu:%02lu  BOOT #%lu", up / 3600u, (up / 60u) % 60u, up % 60u,
           (unsigned long)d->boot_count);
  gfx_text(8, 228, buf, &Font12, T->text, 1);
  snprintf(buf, sizeof(buf), "FLASH SEQ %lu", (unsigned long)d->flash_seq);
  gfx_text(8, 242, buf, &Font12, T->text, 1);
  snprintf(buf, sizeof(buf), "RESET: %s", app_boot_name(d->reset_cause));
  gfx_text(8, 256, buf, &Font12, T->text, 1);
  snprintf(buf, sizeof(buf), "CTRL %s  FB %s", app_control_name(a->settings.control),
           app_feedback_name(a->settings.feedback));
  gfx_text(8, 270, buf, &Font12, T->text_dim, 1);

  for (int i = 0; i < DI_COUNT; i++)
  {
    int sel = (i == a->diag_sel);
    gfx_rrect(DIAG_BTN_X(i), DIAG_BTN_Y, DIAG_BTN_W, DIAG_BTN_H, 7, sel ? T->select_bg : T->panel_edge);
    if (!sel)
    {
      gfx_rrect(DIAG_BTN_X(i) + 2, DIAG_BTN_Y + 2, DIAG_BTN_W - 4, DIAG_BTN_H - 4, 5, T->panel);
    }
    gfx_text_c(DIAG_BTN_X(i) + DIAG_BTN_W / 2, DIAG_BTN_Y + 8, BTNS[i], &Font12,
               sel ? T->select_text : T->text, 1);
  }
}

/* ======================================================================== */
void app_render(AppCore *a, uint16_t *fb, uint16_t *bg)
{
  T = theme_get(a->settings.theme);
  if (a->game_valid && (a->bg_dirty || a->bg_theme != a->settings.theme ||
                        a->bg_mode != a->game.mode || a->bg_layout != a->game.layout))
  {
    build_bg(a, bg);
  }
  gfx_begin(fb);

  switch (a->screen)
  {
    case SCR_SPLASH:    draw_splash(a); break;
    case SCR_MENU:      draw_menu(a); break;
    case SCR_COUNTDOWN: draw_countdown(a, bg); break;
    case SCR_PLAY:      draw_play(a, bg, 1); break;
    case SCR_PAUSE:     draw_pause(a, bg); break;
    case SCR_CRASH:     draw_crash(a, bg); break;
    case SCR_GAMEOVER:  draw_gameover(a, bg); break;
    case SCR_SCORES:    draw_scores(a); break;
    case SCR_DIAG:      draw_diag(a); break;
    default:            gfx_clear(BLACK); break;
  }
  draw_toast(a);
}
