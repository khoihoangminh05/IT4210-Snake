/**
 * @file    app_core.h
 * @brief   Application state machine: screens, menus, game flow, effects.
 *          Platform independent (talks to the hardware through port.h).
 *
 *   SPLASH -> MENU -> COUNTDOWN -> PLAY -> CRASH -> GAMEOVER -> ...
 *                 \-> SCORES          \-> PAUSE -> (60 s idle) -> STANDBY
 *                 \-> DIAG
 */
#ifndef APP_CORE_H
#define APP_CORE_H

#include <stdint.h>
#include "app_types.h"
#include "snake_engine.h"

typedef enum
{
  SCR_SPLASH = 0,
  SCR_MENU,
  SCR_COUNTDOWN,
  SCR_PLAY,
  SCR_PAUSE,
  SCR_CRASH,
  SCR_GAMEOVER,
  SCR_SCORES,
  SCR_DIAG,
  SCR_STANDBY,
  SCR_COUNT
} Screen;

typedef enum
{
  MI_PLAY = 0, MI_MODE, MI_LEVEL, MI_THEME, MI_FEEDBACK, MI_CONTROL, MI_SCORES, MI_DIAG, MI_COUNT
} MenuItem;

typedef enum { PI_RESUME = 0, PI_RESTART, PI_MENU, PI_COUNT } PauseItem;
typedef enum { GI_AGAIN = 0, GI_MENU, GI_COUNT } OverItem;
typedef enum { DI_BUZZER = 0, DI_MOTOR, DI_BACK, DI_COUNT } DiagItem;

typedef struct
{
  Screen     screen;
  uint32_t   screen_t0;        /* time the current screen was entered        */
  uint32_t   now;
  uint32_t   last_tick;        /* last app_update() call                     */
  uint32_t   last_input;       /* for the auto-Standby timer                 */

  Settings   settings;
  uint8_t    settings_dirty;
  HighScores scores;
  SnakeGame  game;
  uint8_t    game_valid;       /* a game exists (play/pause/crash/over)      */

  uint8_t    menu_sel;
  uint8_t    pause_sel;
  uint8_t    over_sel;
  uint8_t    diag_sel;
  uint8_t    countdown;        /* 3, 2, 1, 0 = GO                            */
  uint8_t    clear_armed;      /* scores screen: waiting for confirmation    */
  uint32_t   clear_t0;

  int8_t     new_rank;         /* rank of the last game in the top 3, or -1  */
  uint32_t   last_score;

  /* visual effects (timestamps, 0 = off) */
  uint32_t   fx_crash_t0;
  uint32_t   fx_eat_t0;
  uint32_t   fx_bonus_t0;
  uint32_t   fx_speed_t0;

  char       toast[32];
  uint32_t   toast_until;

  uint8_t    boot_cause;       /* BootCause                                  */
  uint8_t    restored;         /* game restored from backup SRAM             */
  uint8_t    bg_dirty;         /* playfield background cache must be redrawn */
  uint8_t    bg_theme;
  uint8_t    bg_layout;
  uint8_t    bg_mode;

  uint8_t    standby_prev;     /* screen to go back to if Standby is cancelled */
  uint8_t    standby_keep;     /* keep the paused game across Standby        */

  DiagInfo   diag;
  uint32_t   diag_t;

  /* frame statistics (filled by the render loop) */
  uint8_t    fps;
  uint8_t    frame_ms;
} AppCore;

void app_init(AppCore *a, const Settings *s, const HighScores *hs, BootCause cause,
              const SnakeGame *restored, uint32_t now);
void app_input(AppCore *a, const InputEvent *ev, uint32_t now);
void app_update(AppCore *a, uint32_t now);

/* Draw the current screen into fb. bg is a full-screen scratch buffer used as
 * a cache for the static playfield (grid + obstacles). */
void app_render(AppCore *a, uint16_t *fb, uint16_t *bg);

/* Helpers shared by ui.c */
const char *app_mode_name(uint8_t m);
const char *app_level_name(uint8_t l);
const char *app_feedback_name(uint8_t f);
const char *app_control_name(uint8_t c);
const char *app_boot_name(uint8_t b);
uint32_t    app_idle_ms(const AppCore *a);
int         app_screen_has_standby_timer(Screen s);

/* High score helpers (exported for the tests) */
int  hs_insert(HighScores *hs, uint32_t score, uint16_t length, uint8_t level, uint8_t mode);
void hs_clear(HighScores *hs);

#endif /* APP_CORE_H */
