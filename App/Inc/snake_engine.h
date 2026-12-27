/**
 * @file    snake_engine.h
 * @brief   Snake game logic. Pure C: no HAL, no RTOS, no drawing.
 *          The same file runs on the STM32 and in the PC unit tests.
 *
 * Grid: GRID_COLS x GRID_ROWS cells, (0,0) is the top-left cell.
 * The body is a ring buffer; an occupancy bitmap makes collision checks O(1).
 */
#ifndef SNAKE_ENGINE_H
#define SNAKE_ENGINE_H

#include <stdint.h>
#include "app_config.h"
#include "app_types.h"

#define SNAKE_MAX_LEN   (GRID_COLS * GRID_ROWS)

/* Events returned by snake_step() / snake_update() (bit mask) */
#define SNK_EVT_STEP          (1u << 0)   /* the snake moved one cell          */
#define SNK_EVT_ATE_FOOD      (1u << 1)
#define SNK_EVT_ATE_BONUS     (1u << 2)
#define SNK_EVT_BONUS_SPAWN   (1u << 3)
#define SNK_EVT_BONUS_EXPIRE  (1u << 4)
#define SNK_EVT_NEAR_WALL     (1u << 5)   /* next step in this dir hits a wall */
#define SNK_EVT_SPEED_UP      (1u << 6)
#define SNK_EVT_DIED          (1u << 7)
#define SNK_EVT_WON           (1u << 8)
#define SNK_EVT_STAGE_CLEAR   (1u << 9)   /* campaign: advanced to next maze   */

#define CAMPAIGN_STAGES       5u
#define STAGE_CLEAR_BONUS     50u

typedef enum { SNK_RUNNING = 0, SNK_DEAD, SNK_WON } SnakeStatus;
typedef enum { DEATH_NONE = 0, DEATH_WALL, DEATH_SELF, DEATH_OBSTACLE } DeathReason;

typedef struct
{
  uint8_t x;
  uint8_t y;
} Cell;

/* Random source: returns 32 random bits (hardware RNG on the STM32) */
typedef uint32_t (*SnakeRandFn)(void *ctx);

typedef struct
{
  /* body ring buffer: body[head] is the head, older cells follow backwards */
  Cell     body[SNAKE_MAX_LEN];
  uint16_t head;
  uint16_t length;
  uint16_t grow;                 /* cells still to grow                       */

  Dir      dir;                  /* direction used by the last step           */
  Dir      queue[2];             /* buffered turns (2-step input queue)       */
  uint8_t  qlen;

  uint32_t occ[GRID_ROWS];       /* bit x set = body cell                     */
  uint32_t obst[GRID_ROWS];      /* bit x set = obstacle                      */
  uint16_t obstacle_count;

  Cell     food;
  uint8_t  has_food;
  Cell     bonus;
  uint8_t  has_bonus;
  uint16_t bonus_ms_left;
  uint8_t  foods_since_bonus;

  uint32_t score;
  uint16_t foods;                /* normal foods eaten                        */
  uint16_t bonuses;
  uint16_t step_ms;              /* current speed                             */
  uint16_t acc_ms;               /* time accumulated toward the next step     */
  uint32_t steps;
  uint8_t  near_wall;            /* 1 while the head faces a wall at 1 cell   */

  uint8_t  mode;                 /* GameMode                                  */
  uint8_t  level;                /* Level                                     */
  uint8_t  layout;               /* obstacle layout index                     */
  uint8_t  stage;                /* campaign stage: 0 .. CAMPAIGN_STAGES - 1  */
  uint8_t  stage_foods;          /* foods eaten in current campaign stage     */
  uint8_t  stage_goal;           /* foods needed to clear current stage       */
  uint8_t  status;               /* SnakeStatus                               */
  uint8_t  death;                /* DeathReason                               */
  Cell     crash;                /* cell the head tried to enter              */

  SnakeRandFn rand_fn;           /* not saved: set again after a restore      */
  void       *rand_ctx;
} SnakeGame;

void     snake_init(SnakeGame *g, GameMode mode, Level level, SnakeRandFn rnd, void *ctx);
void     snake_set_rng(SnakeGame *g, SnakeRandFn rnd, void *ctx);

/* Queue a turn. Returns 1 if accepted (not a 180° reversal, not a repeat). */
int      snake_set_dir(SnakeGame *g, Dir d);

/* Advance the game clock; performs at most one step. Returns SNK_EVT_* bits */
uint32_t snake_update(SnakeGame *g, uint32_t elapsed_ms);

/* Perform exactly one step now (used by update and by the tests). */
uint32_t snake_step(SnakeGame *g);

/* Segment i of the body, 0 = head, length-1 = tail */
Cell     snake_segment(const SnakeGame *g, uint16_t i);
Dir      snake_next_dir(const SnakeGame *g);         /* dir of the next step   */
int      snake_next_cell(const SnakeGame *g, Cell *out); /* 0 if out of grid   */
uint8_t  snake_progress(const SnakeGame *g);         /* 0..255 toward next step */
int      snake_is_body(const SnakeGame *g, int x, int y);
int      snake_is_obstacle(const SnakeGame *g, int x, int y);
uint16_t snake_base_speed(Level level);
const char *snake_stage_name(uint8_t stage);

/* Food straight ahead within n cells (used for the tongue animation) */
int      snake_food_ahead(const SnakeGame *g, int n);

/* Validate a game restored from backup SRAM (bounds, bitmap consistency) */
int      snake_validate(const SnakeGame *g);

#endif /* SNAKE_ENGINE_H */
