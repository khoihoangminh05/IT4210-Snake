/**
 * @file    render_screens.c
 * @brief   PC "simulator": runs the real app_core.c + ui.c + gfx.c with fake
 *          hardware and writes every screen to PPM files (docs/screens/).
 *          Lets us check the UI without the board:
 *              make -C tests screens
 */
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdlib.h>
#include "app_core.h"
#include "port.h"
#include "gfx.h"

static uint16_t fb[GFX_W * GFX_H];
static uint16_t bgcache[GFX_W * GFX_H];
static AppCore app;
static uint32_t now_ms;
static const char *out_dir = ".";
static FILE *log_file;

/* ---------------- fake platform ------------------------------------------- */
static uint32_t rng_state = 2026;
uint32_t port_random(void) { rng_state = rng_state * 1103515245u + 12345u; return rng_state >> 4; }
void port_feedback(FeedbackEvent e) { if (log_file) fprintf(log_file, "%7u feedback %d\n", (unsigned)now_ms, (int)e); }
void port_save(const Settings *s, const HighScores *hs) { (void)s; (void)hs; if (log_file) fprintf(log_file, "%7u save\n", (unsigned)now_ms); }
void port_apply_settings(const Settings *s) { (void)s; }
void port_log(const char *fmt, ...)
{
  if (!log_file) return;
  va_list ap;
  va_start(ap, fmt);
  fprintf(log_file, "%7u ", (unsigned)now_ms);
  vfprintf(log_file, fmt, ap);
  fputc('\n', log_file);
  va_end(ap);
}
void port_get_diag(DiagInfo *d)
{
  memset(d, 0, sizeof(*d));
  d->adc_x = 3410; d->adc_y = 2100; d->center_x = 2051; d->center_y = 2032; d->joy_dir = DIR_RIGHT;
  d->sw_down = 0; d->b1_down = 1; d->touch_down = 1; d->touch_x = 180; d->touch_y = 64;
  d->gyro_ok = 1; d->gyro_id = 0xD3; d->gyro_dps[0] = 37; d->gyro_dps[1] = -142; d->gyro_dps[2] = 4;
  d->heap_free = 18432; d->heap_min = 17120;
  d->stack_free[0] = 1012; d->stack_free[1] = 301; d->stack_free[2] = 233; d->stack_free[3] = 402;
  d->cpu_load = 23; d->uptime_s = 754; d->boot_count = 12; d->flash_seq = 41;
  d->reset_cause = BOOT_POWER_ON;
}

/* ---------------- helpers --------------------------------------------------- */
static void shot(const char *name)
{
  app_render(&app, fb, bgcache);
  char path[256];
  snprintf(path, sizeof(path), "%s/%s.ppm", out_dir, name);
  FILE *f = fopen(path, "wb");
  if (!f) { perror(path); exit(1); }
  fprintf(f, "P6\n%d %d\n255\n", GFX_W, GFX_H);
  for (int i = 0; i < GFX_W * GFX_H; i++)
  {
    uint16_t p = fb[i];
    unsigned char rgb[3] = { (unsigned char)((p >> 11) << 3 | (p >> 13)),
                             (unsigned char)(((p >> 5) & 0x3F) << 2 | ((p >> 9) & 3)),
                             (unsigned char)((p & 0x1F) << 3 | ((p >> 2) & 7)) };
    fwrite(rgb, 1, 3, f);
  }
  fclose(f);
  printf("  %s\n", path);
}

static void send(uint8_t type, uint8_t code, uint8_t flags, int x, int y)
{
  InputEvent e = { type, code, flags, SRC_BUTTON, (int16_t)x, (int16_t)y };
  app_input(&app, &e, now_ms);
}

static int safe(const SnakeGame *g, int x, int y)
{
  if (x < 0 || y < 0 || x >= GRID_COLS || y >= GRID_ROWS) return 0;
  if (snake_is_obstacle(g, x, y)) return 0;
  Cell t = snake_segment(g, (uint16_t)(g->length - 1));
  if (snake_is_body(g, x, y) && !(t.x == x && t.y == y && g->grow == 0)) return 0;
  return 1;
}

/* autopilot: among the safe moves, keep the most free space (flood fill),
 * then go toward the food. Only used to make nice screenshots. */
static int flood(const SnakeGame *g, int sx, int sy)
{
  static uint8_t seen[GRID_ROWS][GRID_COLS];
  static int16_t qx[GRID_ROWS * GRID_COLS], qy[GRID_ROWS * GRID_COLS];
  memset(seen, 0, sizeof(seen));
  int head = 0, tail = 0, n = 0;
  qx[tail] = (int16_t)sx; qy[tail++] = (int16_t)sy; seen[sy][sx] = 1;
  while (head < tail)
  {
    int x = qx[head], y = qy[head++];
    n++;
    static const int D[4][2] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };
    for (int k = 0; k < 4; k++)
    {
      int nx = x + D[k][0], ny = y + D[k][1];
      if (nx < 0 || ny < 0 || nx >= GRID_COLS || ny >= GRID_ROWS || seen[ny][nx]) continue;
      if (snake_is_obstacle(g, nx, ny) || snake_is_body(g, nx, ny)) continue;
      seen[ny][nx] = 1;
      qx[tail] = (int16_t)nx; qy[tail++] = (int16_t)ny;
    }
  }
  return n;
}

static void autopilot(void)
{
  SnakeGame *g = &app.game;
  if (app.screen != SCR_PLAY || g->qlen) return;
  Cell h = snake_segment(g, 0);
  Cell target = g->has_bonus ? g->bonus : g->food;
  Dir all[4] = { DIR_UP, DIR_RIGHT, DIR_DOWN, DIR_LEFT };
  Dir best = DIR_NONE;
  long best_score = -1;
  for (int i = 0; i < 4; i++)
  {
    Dir d = all[i];
    if ((d == DIR_UP && g->dir == DIR_DOWN) || (d == DIR_DOWN && g->dir == DIR_UP) ||
        (d == DIR_LEFT && g->dir == DIR_RIGHT) || (d == DIR_RIGHT && g->dir == DIR_LEFT)) continue;
    int dx = (d == DIR_RIGHT) - (d == DIR_LEFT), dy = (d == DIR_DOWN) - (d == DIR_UP);
    int nx = h.x + dx, ny = h.y + dy;
    if (!safe(g, nx, ny)) continue;
    int space = flood(g, nx, ny);
    int dist = abs(target.x - nx) + abs(target.y - ny);
    long score = (space >= g->length + 4 ? 100000L : space * 100L) - dist * 10L + (d == g->dir);
    if (score > best_score) { best_score = score; best = d; }
  }
  if (best != DIR_NONE && best != g->dir) snake_set_dir(g, best);
}

static void run(uint32_t ms, int pilot)
{
  for (uint32_t t = 0; t < ms; t += 16)
  {
    now_ms += 16;
    if (pilot) autopilot();
    app_update(&app, now_ms);
    app.fps = 60;
    app.frame_ms = 7;
  }
}

int main(int argc, char **argv)
{
  if (argc > 1) out_dir = argv[1];
  char lp[256];
  snprintf(lp, sizeof(lp), "%s/sim_log.txt", out_dir);
  log_file = fopen(lp, "w");

  Settings s = { MODE_CLASSIC, LEVEL_NORMAL, THEME_NEON, FBMODE_ALL, CTRL_JOYSTICK, {0} };
  HighScores hs = {0};
  hs.top[MODE_CLASSIC][0] = (ScoreEntry){ 1230, 31, LEVEL_HARD, MODE_CLASSIC };
  hs.top[MODE_CLASSIC][1] = (ScoreEntry){  870, 24, LEVEL_NORMAL, MODE_CLASSIC };
  hs.top[MODE_CLASSIC][2] = (ScoreEntry){  420, 15, LEVEL_EASY, MODE_CLASSIC };
  hs.top[MODE_WRAP][0]    = (ScoreEntry){ 2100, 48, LEVEL_NORMAL, MODE_WRAP };
  hs.top[MODE_CAMPAIGN][0]= (ScoreEntry){  950, 16, LEVEL_HARD, MODE_CAMPAIGN };
  now_ms = 1000;
  app_init(&app, &s, &hs, BOOT_POWER_ON, now_ms);
  printf("rendering screens to %s\n", out_dir);

  run(900, 0);                     shot("01_splash");
  run(1200, 0);
  send(IN_DIR, DIR_DOWN, 0, 0, 0);
  send(IN_DIR, DIR_DOWN, 0, 0, 0); shot("02_menu");
  send(IN_DIR, DIR_UP, 0, 0, 0);
  send(IN_DIR, DIR_UP, 0, 0, 0);
  send(IN_BTN, BTN_SW, 0, 0, 0);   /* PLAY */
  run(200, 0);                     shot("03_countdown");
  run(2100, 0);
  run(14000, 1);                   shot("04_play");
  for (int i = 0; i < 4000 && !app.game.has_bonus; i++) run(16, 1);
  run(700, 1);                     shot("05_play_bonus");
  for (int i = 0; i < 400 && !app.game.near_wall; i++) run(16, 1);
  shot("06_near_wall");
  send(IN_BTN, BTN_B1, 0, 0, 0);
  run(100, 0);                     shot("07_pause");
  send(IN_BTN, BTN_B1, 0, 0, 0);   /* resume -> countdown */
  run(2300, 0);
  /* drive straight into the nearest wall */
  for (int i = 0; i < 2000 && app.screen == SCR_PLAY; i++) run(16, 0);
  run(60, 0);                      shot("08_crash");
  run(400, 0);                     shot("09_crash_text");
  run(1200, 0);                    shot("10_gameover");
  send(IN_BTN, BTN_B1, 0, 0, 0);   /* menu */
  app.menu_sel = MI_SCORES;
  send(IN_BTN, BTN_SW, 0, 0, 0);
  run(50, 0);                      shot("11_scores");
  send(IN_BTN, BTN_B1, 0, 0, 0);
  app.menu_sel = MI_DIAG;
  send(IN_BTN, BTN_SW, 0, 0, 0);
  run(200, 0);                     shot("12_diag");
  send(IN_BTN, BTN_B1, 0, 0, 0);
  run(50, 0);

  /* Nokia theme + obstacles */
  app.screen = SCR_MENU;
  app.settings.theme = THEME_NOKIA;
  app.settings.mode = MODE_OBSTACLES;
  app.settings.level = LEVEL_HARD;
  app.menu_sel = MI_THEME;
  run(50, 0);                      shot("15_menu_nokia");
  app.menu_sel = MI_PLAY;
  send(IN_BTN, BTN_SW, 0, 0, 0);
  run(2300, 0);
  run(9000, 1);                    shot("16_play_nokia_obstacles");
  app.settings.theme = THEME_NEON;
  run(16, 1);                      shot("17_play_neon_obstacles");

  /* Wrap mode (Cyber theme) */
  app.screen = SCR_MENU;
  app.game_valid = 0;
  app.settings.mode = MODE_WRAP;
  app.settings.level = LEVEL_NORMAL;
  app.settings.theme = THEME_CYBER;
  app.menu_sel = MI_PLAY;
  send(IN_BTN, BTN_SW, 0, 0, 0);
  run(2300, 0);
  run(9000, 1);                    shot("13_play_wrap");

  /* Campaign mode (Forest theme): play until stage 2 */
  app.screen = SCR_MENU;
  app.game_valid = 0;
  app.settings.mode = MODE_CAMPAIGN;
  app.settings.theme = THEME_FOREST;
  app.menu_sel = MI_PLAY;
  send(IN_BTN, BTN_SW, 0, 0, 0);
  run(2300, 0);
  for (int i = 0; i < 3000 && app.game.stage < 1 && app.screen != SCR_CRASH; i++) run(16, 1);
  run(300, 0);                     shot("14_campaign_stage_clear");
  run(2200, 0);
  run(4000, 1);                    shot("18_play_campaign");
  app.settings.theme = THEME_LAVA;
  run(16, 1);                      shot("19_theme_lava");
  app.settings.theme = THEME_OCEAN;
  run(16, 1);                      shot("20_theme_ocean");
  app.settings.theme = THEME_AMBER;
  run(16, 1);                      shot("21_theme_amber");

  /* per-mode high score tab */
  app.screen = SCR_MENU;
  app.game_valid = 0;
  app.settings.mode = MODE_WRAP;
  app.settings.theme = THEME_NEON;
  app.menu_sel = MI_SCORES;
  send(IN_BTN, BTN_SW, 0, 0, 0);
  run(50, 0);                      shot("22_scores_wrap");

  if (log_file) fclose(log_file);
  return 0;
}
