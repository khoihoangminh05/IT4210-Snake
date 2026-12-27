/**
 * @file    app_core.c
 * @brief   Application state machine (menus, game flow, power policy).
 *          Platform independent: see port.h for the hardware services.
 */
#include "app_core.h"
#include "port.h"
#include "ui.h"
#include <string.h>
#include <stdio.h>

/* ---------------- Names ---------------------------------------------------- */
static const char *const SCREEN_NAMES[SCR_COUNT] = {
  "SPLASH", "MENU", "COUNTDOWN", "PLAY", "PAUSE", "CRASH", "GAMEOVER", "SCORES", "DIAG", "STANDBY"
};

const char *app_mode_name(uint8_t m)     { return m == MODE_OBSTACLES ? "OBSTACLE" : "CLASSIC"; }
const char *app_level_name(uint8_t l)    { return l == LEVEL_EASY ? "EASY" : (l == LEVEL_HARD ? "HARD" : "NORMAL"); }
const char *app_feedback_name(uint8_t f) { return f == FBMODE_VIBE ? "VIBE" : (f == FBMODE_MUTE ? "MUTE" : "ALL"); }
const char *app_control_name(uint8_t c)  { return c == CTRL_TILT ? "TILT" : "JOYSTICK"; }

const char *app_boot_name(uint8_t b)
{
  switch (b)
  {
    case BOOT_PIN_RESET:    return "RESET BUTTON";
    case BOOT_SOFTWARE:     return "SOFTWARE RESET";
    case BOOT_WATCHDOG:     return "WATCHDOG";
    case BOOT_STANDBY_WAKE: return "WAKE FROM STANDBY";
    default:                return "POWER ON";
  }
}

/* ---------------- High scores ---------------------------------------------- */
int hs_insert(HighScores *hs, uint32_t score, uint16_t length, uint8_t level, uint8_t mode)
{
  if (score == 0)
  {
    return -1;
  }
  for (int i = 0; i < HS_COUNT; i++)
  {
    if (score > hs->top[i].score)
    {
      for (int j = HS_COUNT - 1; j > i; j--)
      {
        hs->top[j] = hs->top[j - 1];
      }
      hs->top[i].score = score;
      hs->top[i].length = length;
      hs->top[i].level = level;
      hs->top[i].mode = mode;
      return i;
    }
  }
  return -1;
}

void hs_clear(HighScores *hs)
{
  memset(hs, 0, sizeof(*hs));
}

/* ---------------- Helpers -------------------------------------------------- */
static uint32_t rng_cb(void *ctx)
{
  (void)ctx;
  return port_random();
}

static void go(AppCore *a, Screen s)
{
  if (a->screen != s)
  {
    port_log("[ui] %s -> %s", SCREEN_NAMES[a->screen], SCREEN_NAMES[s]);
  }
  a->screen = s;
  a->screen_t0 = a->now;
}

static void toast(AppCore *a, const char *msg, uint32_t ms)
{
  strncpy(a->toast, msg, sizeof(a->toast) - 1);
  a->toast[sizeof(a->toast) - 1] = '\0';
  a->toast_until = a->now + ms;
}

static void save_if_dirty(AppCore *a)
{
  if (a->settings_dirty)
  {
    port_save(&a->settings, &a->scores);
    a->settings_dirty = 0;
  }
}

uint32_t app_idle_ms(const AppCore *a)
{
  return a->now - a->last_input;
}

int app_screen_has_standby_timer(Screen s)
{
  return s == SCR_MENU || s == SCR_PAUSE || s == SCR_GAMEOVER || s == SCR_SCORES;
}

static void start_countdown(AppCore *a)
{
  a->countdown = 3;
  go(a, SCR_COUNTDOWN);
  port_feedback(FB_COUNTDOWN);
}

static void start_game(AppCore *a)
{
  save_if_dirty(a);
  snake_init(&a->game, (GameMode)a->settings.mode, (Level)a->settings.level, rng_cb, NULL);
  a->game_valid = 1;
  a->restored = 0;
  a->new_rank = -1;
  a->fx_crash_t0 = a->fx_eat_t0 = a->fx_bonus_t0 = a->fx_speed_t0 = 0;
  a->bg_dirty = 1;
  port_log("[game] start mode=%s level=%s speed=%ums", app_mode_name(a->settings.mode),
           app_level_name(a->settings.level), (unsigned)a->game.step_ms);
  start_countdown(a);
}

static void enter_standby(AppCore *a)
{
  save_if_dirty(a);
  a->standby_prev = (uint8_t)a->screen;
  a->standby_keep = (uint8_t)(a->screen == SCR_PAUSE && a->game_valid &&
                              a->game.status == SNK_RUNNING);
  port_feedback(FB_STANDBY);
  go(a, SCR_STANDBY);
}

static void finish_game(AppCore *a)
{
  a->last_score = a->game.score;
  a->new_rank = (int8_t)hs_insert(&a->scores, a->game.score, a->game.length,
                                  a->game.level, a->game.mode);
  port_log("[game] over: score=%lu length=%u foods=%u reason=%u rank=%d",
           (unsigned long)a->game.score, (unsigned)a->game.length, (unsigned)a->game.foods,
           (unsigned)a->game.death, (int)a->new_rank);
  if (a->new_rank >= 0)
  {
    port_save(&a->settings, &a->scores);
    a->settings_dirty = 0;
  }
  a->over_sel = GI_AGAIN;
}

static void change_value(AppCore *a, uint8_t item, int delta)
{
  Settings *s = &a->settings;
  switch (item)
  {
    case MI_MODE:     s->mode     = (uint8_t)((s->mode + MODE_COUNT + delta) % MODE_COUNT); break;
    case MI_LEVEL:    s->level    = (uint8_t)((s->level + LEVEL_COUNT + delta) % LEVEL_COUNT); break;
    case MI_THEME:    s->theme    = (uint8_t)((s->theme + THEME_COUNT + delta) % THEME_COUNT);
                      a->bg_dirty = 1; break;
    case MI_FEEDBACK: s->feedback = (uint8_t)((s->feedback + FBMODE_COUNT + delta) % FBMODE_COUNT); break;
    case MI_CONTROL:  s->control  = (uint8_t)((s->control + CTRL_COUNT + delta) % CTRL_COUNT); break;
    default: return;
  }
  a->settings_dirty = 1;
  port_apply_settings(s);
  port_feedback(FB_MENU_MOVE);
}

static void pause_game(AppCore *a)
{
  a->pause_sel = PI_RESUME;
  port_feedback(FB_PAUSE);
  go(a, SCR_PAUSE);
}

/* ---------------- Init ----------------------------------------------------- */
void app_init(AppCore *a, const Settings *s, const HighScores *hs, BootCause cause,
              const SnakeGame *restored, uint32_t now)
{
  /* copy the inputs first: they may point into *a itself */
  Settings set_in = s ? *s : (Settings){0};
  HighScores hs_in = hs ? *hs : (HighScores){0};
  static SnakeGame game_in;                      /* too big for the stack   */
  int have_game = 0;
  if (restored)
  {
    game_in = *restored;
    have_game = 1;
  }

  memset(a, 0, sizeof(*a));
  a->now = now;
  a->last_tick = now;
  a->last_input = now;
  a->screen_t0 = now;
  a->new_rank = -1;
  a->bg_dirty = 1;
  a->boot_cause = (uint8_t)cause;
  a->settings = set_in;
  if (a->settings.mode >= MODE_COUNT)       a->settings.mode = MODE_CLASSIC;
  if (a->settings.level >= LEVEL_COUNT)     a->settings.level = LEVEL_NORMAL;
  if (a->settings.theme >= THEME_COUNT)     a->settings.theme = THEME_NEON;
  if (a->settings.feedback >= FBMODE_COUNT) a->settings.feedback = FBMODE_ALL;
  if (a->settings.control >= CTRL_COUNT)    a->settings.control = CTRL_JOYSTICK;
  a->scores = hs_in;
  if (have_game && snake_validate(&game_in))
  {
    a->game = game_in;
    snake_set_rng(&a->game, rng_cb, NULL);
    a->game_valid = 1;
    a->restored = 1;
  }
  port_apply_settings(&a->settings);
  port_feedback(FB_STARTUP);
  port_log("[app] boot: %s, restored game: %s", app_boot_name(cause), a->restored ? "yes" : "no");
  a->screen = SCR_SPLASH;
}

/* ---------------- Game events -> feedback ---------------------------------- */
static void handle_game_events(AppCore *a, uint32_t ev)
{
  if (ev & SNK_EVT_ATE_FOOD)
  {
    port_feedback(FB_EAT_FOOD);
    a->fx_eat_t0 = a->now;
  }
  if (ev & SNK_EVT_ATE_BONUS)
  {
    port_feedback(FB_EAT_BONUS);
    a->fx_bonus_t0 = a->now;
    toast(a, "+30 BONUS!", 900);
  }
  if (ev & SNK_EVT_BONUS_SPAWN)
  {
    port_feedback(FB_BONUS_SPAWN);
  }
  if (ev & SNK_EVT_SPEED_UP)
  {
    a->fx_speed_t0 = a->now;
    port_log("[game] speed up: %ums/step", (unsigned)a->game.step_ms);
  }
  if (ev & SNK_EVT_NEAR_WALL)
  {
    port_feedback(FB_NEAR_WALL);
  }
  if (ev & SNK_EVT_DIED)
  {
    switch (a->game.death)
    {
      case DEATH_WALL:     port_feedback(FB_HIT_WALL); break;
      case DEATH_OBSTACLE: port_feedback(FB_HIT_OBSTACLE); break;
      default:             port_feedback(FB_HIT_SELF); break;
    }
    a->fx_crash_t0 = a->now;
    finish_game(a);
    go(a, SCR_CRASH);
  }
  else if (ev & SNK_EVT_WON)
  {
    finish_game(a);
    port_feedback(FB_NEW_RECORD);
    go(a, SCR_GAMEOVER);
  }
}

/* ---------------- Update (called once per frame) --------------------------- */
void app_update(AppCore *a, uint32_t now)
{
  uint32_t dt = now - a->last_tick;
  a->last_tick = now;
  a->now = now;
  uint32_t t = now - a->screen_t0;

  if (a->toast[0] && (int32_t)(now - a->toast_until) >= 0)
  {
    a->toast[0] = '\0';
  }

  switch (a->screen)
  {
    case SCR_SPLASH:
      if (t > 1600)
      {
        if (a->restored)
        {
          a->pause_sel = PI_RESUME;
          go(a, SCR_PAUSE);
          toast(a, "GAME RESTORED", 2500);
        }
        else
        {
          go(a, SCR_MENU);
          if (a->boot_cause == BOOT_STANDBY_WAKE)
          {
            toast(a, "WOKE UP FROM STANDBY", 2500);
          }
        }
        a->last_input = now;
      }
      break;

    case SCR_COUNTDOWN:
    {
      uint32_t step = t / 600u;                  /* 3, 2, 1 then GO          */
      uint8_t cd = (uint8_t)(step >= 3 ? 0 : 3 - step);
      if (cd != a->countdown)
      {
        a->countdown = cd;
        port_feedback(cd ? FB_COUNTDOWN : FB_GO);
      }
      if (t >= 2200)
      {
        go(a, SCR_PLAY);
      }
      break;
    }

    case SCR_PLAY:
      handle_game_events(a, snake_update(&a->game, dt));
      break;

    case SCR_CRASH:
      if (t > 1100)
      {
        if (a->new_rank >= 0)
        {
          port_feedback(FB_NEW_RECORD);
        }
        go(a, SCR_GAMEOVER);
      }
      break;

    case SCR_SCORES:
      if (a->clear_armed && now - a->clear_t0 > 3000)
      {
        a->clear_armed = 0;
      }
      break;

    case SCR_DIAG:
      if (now - a->diag_t >= 100)
      {
        port_get_diag(&a->diag);
        a->diag_t = now;
      }
      break;

    case SCR_STANDBY:
      if (t > 1600)
      {
        port_enter_standby(a->standby_keep ? &a->game : NULL, &a->settings);
        /* only reached on the PC simulator: behave like a wake-up */
        a->boot_cause = BOOT_STANDBY_WAKE;
        a->restored = a->standby_keep;
        go(a, SCR_SPLASH);
      }
      break;

    default:
      break;
  }

  if (app_screen_has_standby_timer(a->screen) && app_idle_ms(a) >= STANDBY_TIMEOUT_MS)
  {
    port_log("[pwr] %u s without input -> Standby", (unsigned)(STANDBY_TIMEOUT_MS / 1000));
    enter_standby(a);
  }
}

/* ---------------- Input per screen ------------------------------------------ */
static int is_press(const InputEvent *e, InButton b)
{
  return e->type == IN_BTN && e->code == b && !(e->flags & IN_FLAG_LONG);
}

static int is_long(const InputEvent *e, InButton b)
{
  return e->type == IN_BTN && e->code == b && (e->flags & IN_FLAG_LONG);
}

static int nav_dir(const InputEvent *e)
{
  if (e->type == IN_DIR || e->type == IN_SWIPE)
  {
    return e->code;
  }
  return DIR_NONE;
}

static void menu_activate(AppCore *a, uint8_t item)
{
  switch (item)
  {
    case MI_PLAY:
      port_feedback(FB_MENU_CLICK);
      start_game(a);
      break;
    case MI_SCORES:
      port_feedback(FB_MENU_CLICK);
      save_if_dirty(a);
      a->clear_armed = 0;
      go(a, SCR_SCORES);
      break;
    case MI_DIAG:
      port_feedback(FB_MENU_CLICK);
      save_if_dirty(a);
      a->diag_sel = DI_BUZZER;
      port_get_diag(&a->diag);
      a->diag_t = a->now;
      go(a, SCR_DIAG);
      break;
    default:
      change_value(a, item, +1);
      break;
  }
}

static void menu_input(AppCore *a, const InputEvent *e)
{
  int d = nav_dir(e);
  if (d == DIR_UP)
  {
    a->menu_sel = (uint8_t)((a->menu_sel + MI_COUNT - 1) % MI_COUNT);
    port_feedback(FB_MENU_MOVE);
  }
  else if (d == DIR_DOWN)
  {
    a->menu_sel = (uint8_t)((a->menu_sel + 1) % MI_COUNT);
    port_feedback(FB_MENU_MOVE);
  }
  else if (d == DIR_LEFT || d == DIR_RIGHT)
  {
    change_value(a, a->menu_sel, d == DIR_RIGHT ? +1 : -1);
  }
  else if (B1_LONG_STANDBY && is_long(e, BTN_B1))
  {
    enter_standby(a);
  }
  else if (is_press(e, BTN_SW) || is_press(e, BTN_B1))
  {
    menu_activate(a, a->menu_sel);
  }
  else if (e->type == IN_TAP && e->y >= MENU_Y0 && e->y < MENU_Y0 + MI_COUNT * MENU_ROW)
  {
    a->menu_sel = (uint8_t)((e->y - MENU_Y0) / MENU_ROW);
    menu_activate(a, a->menu_sel);
  }
}

static void turn_toward(AppCore *a, int x, int y)
{
  Cell h = snake_segment(&a->game, 0);
  int cx = FIELD_X0 + h.x * CELL_PX + CELL_PX / 2;
  int cy = FIELD_Y0 + h.y * CELL_PX + CELL_PX / 2;
  Dir cur = snake_next_dir(&a->game);
  if (cur == DIR_LEFT || cur == DIR_RIGHT)
  {
    snake_set_dir(&a->game, y < cy ? DIR_UP : DIR_DOWN);
  }
  else
  {
    snake_set_dir(&a->game, x < cx ? DIR_LEFT : DIR_RIGHT);
  }
}

static void play_input(AppCore *a, const InputEvent *e)
{
  if (e->type == IN_DIR)
  {
    if (e->source == SRC_TILT && a->settings.control != CTRL_TILT)
    {
      return;
    }
    if (!(e->flags & IN_FLAG_REPEAT))
    {
      snake_set_dir(&a->game, (Dir)e->code);
    }
  }
  else if (e->type == IN_SWIPE)
  {
    snake_set_dir(&a->game, (Dir)e->code);
  }
  else if (e->type == IN_TAP)
  {
    if (e->y < HUD_H)
    {
      if (e->x >= HUD_PAUSE_X)
      {
        pause_game(a);
      }
      else if (e->x >= HUD_SOUND_X)
      {
        change_value(a, MI_FEEDBACK, +1);
        char msg[32];
        snprintf(msg, sizeof(msg), "FEEDBACK: %s", app_feedback_name(a->settings.feedback));
        toast(a, msg, 1200);
      }
    }
    else if (a->screen == SCR_PLAY)
    {
      turn_toward(a, e->x, e->y);
    }
  }
  else if (e->type == IN_BTN && !(e->flags & IN_FLAG_LONG) && a->screen == SCR_PLAY)
  {
    pause_game(a);
  }
}

static void pause_activate(AppCore *a, uint8_t item)
{
  port_feedback(FB_MENU_CLICK);
  switch (item)
  {
    case PI_RESUME:
      a->restored = 0;
      port_feedback(FB_RESUME);
      start_countdown(a);
      break;
    case PI_RESTART:
      start_game(a);
      break;
    default:
      a->game_valid = 0;
      a->restored = 0;
      go(a, SCR_MENU);
      break;
  }
}

static void pause_input(AppCore *a, const InputEvent *e)
{
  int d = nav_dir(e);
  if (d == DIR_UP || d == DIR_DOWN)
  {
    a->pause_sel = (uint8_t)((a->pause_sel + PI_COUNT + (d == DIR_DOWN ? 1 : -1)) % PI_COUNT);
    port_feedback(FB_MENU_MOVE);
  }
  else if (B1_LONG_STANDBY && is_long(e, BTN_B1))
  {
    enter_standby(a);
  }
  else if (is_press(e, BTN_B1))
  {
    pause_activate(a, PI_RESUME);
  }
  else if (is_press(e, BTN_SW))
  {
    pause_activate(a, a->pause_sel);
  }
  else if (e->type == IN_TAP && e->x >= PAUSE_X && e->x < PAUSE_X + PAUSE_W &&
           e->y >= PAUSE_ITEMS_Y && e->y < PAUSE_ITEMS_Y + PI_COUNT * PANEL_ROW)
  {
    a->pause_sel = (uint8_t)((e->y - PAUSE_ITEMS_Y) / PANEL_ROW);
    pause_activate(a, a->pause_sel);
  }
}

static void over_activate(AppCore *a, uint8_t item)
{
  port_feedback(FB_MENU_CLICK);
  if (item == GI_AGAIN)
  {
    start_game(a);
  }
  else
  {
    a->game_valid = 0;
    go(a, SCR_MENU);
  }
}

static void over_input(AppCore *a, const InputEvent *e)
{
  int d = nav_dir(e);
  if (d == DIR_UP || d == DIR_DOWN)
  {
    a->over_sel = (uint8_t)(a->over_sel ^ 1u);
    port_feedback(FB_MENU_MOVE);
  }
  else if (B1_LONG_STANDBY && is_long(e, BTN_B1))
  {
    enter_standby(a);
  }
  else if (is_press(e, BTN_SW))
  {
    over_activate(a, a->over_sel);
  }
  else if (is_press(e, BTN_B1))
  {
    over_activate(a, GI_MENU);
  }
  else if (e->type == IN_TAP && e->y >= OVER_ITEMS_Y && e->y < OVER_ITEMS_Y + GI_COUNT * PANEL_ROW)
  {
    a->over_sel = (uint8_t)((e->y - OVER_ITEMS_Y) / PANEL_ROW);
    over_activate(a, a->over_sel);
  }
}

static void scores_input(AppCore *a, const InputEvent *e)
{
  if (is_long(e, BTN_SW))
  {
    a->clear_armed = 1;
    a->clear_t0 = a->now;
    port_feedback(FB_MENU_CLICK);
  }
  else if (is_press(e, BTN_SW) && a->clear_armed)
  {
    hs_clear(&a->scores);
    port_save(&a->settings, &a->scores);
    a->clear_armed = 0;
    toast(a, "SCORES CLEARED", 1500);
    port_feedback(FB_HIT_SELF);
    port_log("[hs] cleared");
  }
  else if (B1_LONG_STANDBY && is_long(e, BTN_B1))
  {
    enter_standby(a);
  }
  else if (is_press(e, BTN_SW) || is_press(e, BTN_B1) || e->type == IN_TAP)
  {
    port_feedback(FB_MENU_CLICK);
    go(a, SCR_MENU);
  }
}

static void diag_activate(AppCore *a, uint8_t item)
{
  switch (item)
  {
    case DI_BUZZER: port_feedback(FB_TEST_BUZZER); break;
    case DI_MOTOR:  port_feedback(FB_TEST_MOTOR); break;
    default:
      port_feedback(FB_MENU_CLICK);
      go(a, SCR_MENU);
      break;
  }
}

static void diag_input(AppCore *a, const InputEvent *e)
{
  int d = nav_dir(e);
  if (e->type == IN_DIR && (d == DIR_LEFT || d == DIR_RIGHT))
  {
    a->diag_sel = (uint8_t)((a->diag_sel + DI_COUNT + (d == DIR_RIGHT ? 1 : -1)) % DI_COUNT);
    port_feedback(FB_MENU_MOVE);
  }
  else if (is_press(e, BTN_SW))
  {
    diag_activate(a, a->diag_sel);
  }
  else if (is_press(e, BTN_B1))
  {
    diag_activate(a, DI_BACK);
  }
  else if (e->type == IN_TAP && e->y >= DIAG_BTN_Y && e->y < DIAG_BTN_Y + DIAG_BTN_H)
  {
    for (uint8_t i = 0; i < DI_COUNT; i++)
    {
      if (e->x >= DIAG_BTN_X(i) && e->x < DIAG_BTN_X(i) + DIAG_BTN_W)
      {
        a->diag_sel = i;
        diag_activate(a, i);
      }
    }
  }
}

static void print_info(AppCore *a)
{
  DiagInfo d;
  port_get_diag(&d);
  port_log("[info] screen=%s score=%lu best=%lu", SCREEN_NAMES[a->screen],
           (unsigned long)(a->game_valid ? a->game.score : 0), (unsigned long)a->scores.top[0].score);
  port_log("[info] joy x=%u y=%u center=(%u,%u) dir=%u sw=%u b1=%u", d.adc_x, d.adc_y,
           d.center_x, d.center_y, d.joy_dir, d.sw_down, d.b1_down);
  port_log("[info] gyro ok=%u id=0x%02X dps=(%d,%d,%d)", d.gyro_ok, d.gyro_id,
           d.gyro_dps[0], d.gyro_dps[1], d.gyro_dps[2]);
  port_log("[info] cpu=%u%% fps=%u heap=%lu/%lu stack(w) g=%u i=%u f=%u s=%u", d.cpu_load, a->fps,
           (unsigned long)d.heap_free, (unsigned long)d.heap_min,
           d.stack_free[0], d.stack_free[1], d.stack_free[2], d.stack_free[3]);
  port_log("[info] uptime=%lus boot#%lu standby#%lu flash_seq=%lu reset=%s",
           (unsigned long)d.uptime_s, (unsigned long)d.boot_count, (unsigned long)d.standby_count,
           (unsigned long)d.flash_seq, app_boot_name(d.reset_cause));
}

void app_input(AppCore *a, const InputEvent *e, uint32_t now)
{
  a->now = now;
  a->last_input = now;

  if (e->type == IN_CMD)
  {
    switch (e->code)
    {
      case CMD_INFO:
        print_info(a);
        break;
      case CMD_STANDBY:
        if (a->screen == SCR_PLAY || a->screen == SCR_COUNTDOWN)
        {
          pause_game(a);
        }
        enter_standby(a);
        break;
      case CMD_CLEAR_SCORES:
        hs_clear(&a->scores);
        port_save(&a->settings, &a->scores);
        toast(a, "SCORES CLEARED", 1500);
        break;
      default:
        break;
    }
    return;
  }

  switch (a->screen)
  {
    case SCR_SPLASH:
      if (e->type == IN_BTN || e->type == IN_TAP)
      {
        a->screen_t0 = now - 100000u;            /* skip the splash          */
      }
      break;
    case SCR_MENU:      menu_input(a, e); break;
    case SCR_COUNTDOWN:
      if (e->type == IN_DIR || e->type == IN_SWIPE)
      {
        play_input(a, e);                        /* steer before GO          */
      }
      break;
    case SCR_PLAY:      play_input(a, e); break;
    case SCR_PAUSE:     pause_input(a, e); break;
    case SCR_CRASH:
      if ((e->type == IN_BTN || e->type == IN_TAP) && now - a->screen_t0 > 400)
      {
        a->screen_t0 = now - 100000u;            /* skip to GAME OVER        */
      }
      break;
    case SCR_GAMEOVER:  over_input(a, e); break;
    case SCR_SCORES:    scores_input(a, e); break;
    case SCR_DIAG:      diag_input(a, e); break;
    case SCR_STANDBY:
      if ((e->type == IN_BTN || e->type == IN_TAP) && now - a->screen_t0 > 300)
      {
        port_log("[pwr] Standby cancelled");
        go(a, (Screen)a->standby_prev);          /* changed our mind         */
      }
      break;
    default:
      break;
  }
}
