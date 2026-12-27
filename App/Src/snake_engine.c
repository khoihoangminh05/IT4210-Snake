/**
 * @file    snake_engine.c
 * @brief   Snake game logic (pure C, unit tested on the PC: tests/).
 */
#include "snake_engine.h"
#include <string.h>

/* ---------------- Obstacle layouts (x, y, w, h in cells) ------------------
 * The snake starts on row 11 heading right from x = 6, so row 11 is kept
 * free in every layout. Layout 2 (HARD) is the union of layouts 0 and 1. */
typedef struct { uint8_t x, y, w, h; } Rect8;

static const Rect8 LAYOUT_CORNERS[] = {
  { 3,  3, 4, 1}, { 3,  3, 1, 4},     /* top-left L      */
  {12,  3, 4, 1}, {15,  3, 1, 4},     /* top-right L     */
  { 3, 18, 4, 1}, { 3, 15, 1, 4},     /* bottom-left L   */
  {12, 18, 4, 1}, {15, 15, 1, 4},     /* bottom-right L  */
  { 8,  7, 3, 1}, { 8, 15, 3, 1},     /* centre bars     */
};
static const Rect8 LAYOUT_CORRIDOR[] = {
  { 2,  6, 6, 1}, {11,  6, 6, 1},     /* upper wall with a gap  */
  { 2, 16, 6, 1}, {11, 16, 6, 1},     /* lower wall with a gap  */
  { 9,  1, 1, 3}, { 9, 19, 1, 2},     /* small posts            */
};
static const Rect8 LAYOUT_MILL[] = {
  { 4,  2, 1, 7}, {14, 13, 1, 7},     /* vertical windmill blades   */
  {10,  4, 7, 1}, { 2, 17, 7, 1},     /* horizontal windmill blades */
  { 9,  8, 1, 2}, { 9, 13, 1, 2},     /* centre accents             */
};

static const uint8_t CAMPAIGN_GOALS[CAMPAIGN_STAGES] = { 6, 7, 8, 9, 10 };
static const char *const CAMPAIGN_NAMES[CAMPAIGN_STAGES] = {
  "OPEN BOX", "CORNERS", "CORRIDOR", "MILL", "FORTRESS"
};

#define COUNT_OF(a) (sizeof(a) / sizeof((a)[0]))

/* ---------------- Helpers -------------------------------------------------- */
static inline int in_grid(int x, int y)
{
  return (x >= 0) && (y >= 0) && (x < GRID_COLS) && (y < GRID_ROWS);
}

static inline void occ_set(uint32_t *bm, int x, int y)   { bm[y] |=  (1u << x); }
static inline void occ_clr(uint32_t *bm, int x, int y)   { bm[y] &= ~(1u << x); }
static inline int  occ_get(const uint32_t *bm, int x, int y) { return (bm[y] >> x) & 1u; }

static int opposite(Dir a, Dir b)
{
  return (a == DIR_UP && b == DIR_DOWN) || (a == DIR_DOWN && b == DIR_UP) ||
         (a == DIR_LEFT && b == DIR_RIGHT) || (a == DIR_RIGHT && b == DIR_LEFT);
}

static void dir_delta(Dir d, int *dx, int *dy)
{
  *dx = 0;
  *dy = 0;
  switch (d)
  {
    case DIR_UP:    *dy = -1; break;
    case DIR_DOWN:  *dy =  1; break;
    case DIR_LEFT:  *dx = -1; break;
    case DIR_RIGHT: *dx =  1; break;
    default: break;
  }
}

static uint32_t rnd(SnakeGame *g)
{
  if (g->rand_fn != 0)
  {
    return g->rand_fn(g->rand_ctx);
  }
  /* fallback: xorshift on the step counter (only if no RNG was given) */
  uint32_t x = 0x9E3779B9u ^ (g->steps * 2654435761u) ^ g->score;
  x ^= x << 13; x ^= x >> 17; x ^= x << 5;
  return x;
}

static void add_rects(SnakeGame *g, const Rect8 *r, unsigned n)
{
  for (unsigned i = 0; i < n; i++)
  {
    for (int y = r[i].y; y < r[i].y + r[i].h; y++)
    {
      for (int x = r[i].x; x < r[i].x + r[i].w; x++)
      {
        if (in_grid(x, y) && !occ_get(g->obst, x, y))
        {
          occ_set(g->obst, x, y);
          g->obstacle_count++;
        }
      }
    }
  }
}

static int cell_free(const SnakeGame *g, int x, int y)
{
  if (occ_get(g->occ, x, y) || occ_get(g->obst, x, y))
  {
    return 0;
  }
  if (g->has_food && g->food.x == x && g->food.y == y)
  {
    return 0;
  }
  if (g->has_bonus && g->bonus.x == x && g->bonus.y == y)
  {
    return 0;
  }
  return 1;
}

/* Pick a uniformly random free cell. Returns 0 when the grid is full. */
static int random_free_cell(SnakeGame *g, Cell *out)
{
  uint16_t free_cells = 0;
  for (int y = 0; y < GRID_ROWS; y++)
  {
    for (int x = 0; x < GRID_COLS; x++)
    {
      free_cells += (uint16_t)cell_free(g, x, y);
    }
  }
  if (free_cells == 0)
  {
    return 0;
  }
  uint16_t k = (uint16_t)(rnd(g) % free_cells);
  for (int y = 0; y < GRID_ROWS; y++)
  {
    for (int x = 0; x < GRID_COLS; x++)
    {
      if (cell_free(g, x, y))
      {
        if (k == 0)
        {
          out->x = (uint8_t)x;
          out->y = (uint8_t)y;
          return 1;
        }
        k--;
      }
    }
  }
  return 0;
}

static void update_near_wall(SnakeGame *g, uint32_t *evts)
{
  if (g->mode == MODE_WRAP)
  {
    g->near_wall = 0;
    return;
  }
  int dx, dy;
  Cell h = snake_segment(g, 0);
  dir_delta(g->dir, &dx, &dy);
  uint8_t near = (uint8_t)!in_grid(h.x + dx, h.y + dy);
  if (near && !g->near_wall)
  {
    *evts |= SNK_EVT_NEAR_WALL;
  }
  g->near_wall = near;
}

static void load_campaign_stage(SnakeGame *g, uint8_t stage)
{
  memset(g->occ, 0, sizeof(g->occ));
  memset(g->obst, 0, sizeof(g->obst));
  g->obstacle_count = 0;
  g->stage = stage;
  g->stage_foods = 0;
  g->stage_goal = CAMPAIGN_GOALS[stage < CAMPAIGN_STAGES ? stage : (CAMPAIGN_STAGES - 1)];
  g->layout = (uint8_t)(10u + stage);   /* unique cache key for ui.c */

  switch (stage)
  {
    case 0: break;                      /* OPEN BOX */
    case 1:
      add_rects(g, LAYOUT_CORNERS, COUNT_OF(LAYOUT_CORNERS));
      break;
    case 2:
      add_rects(g, LAYOUT_CORRIDOR, COUNT_OF(LAYOUT_CORRIDOR));
      break;
    case 3:
      add_rects(g, LAYOUT_MILL, COUNT_OF(LAYOUT_MILL));
      break;
    default:
      add_rects(g, LAYOUT_CORNERS, COUNT_OF(LAYOUT_CORNERS));
      add_rects(g, LAYOUT_CORRIDOR, COUNT_OF(LAYOUT_CORRIDOR));
      break;
  }

  /* spawn snake safely on row 11 heading right */
  const int sy = GRID_ROWS / 2;
  for (int i = 0; i < START_LENGTH; i++)
  {
    Cell c = { (uint8_t)(4 + i), (uint8_t)sy };
    g->body[i] = c;
    occ_set(g->occ, c.x, c.y);
  }
  g->head = START_LENGTH - 1;
  g->length = START_LENGTH;
  g->grow = 0;
  g->dir = DIR_RIGHT;
  g->qlen = 0;
  g->acc_ms = 0;
  g->near_wall = 0;
  g->has_bonus = 0;
  g->bonus_ms_left = 0;
  g->foods_since_bonus = 0;

  uint16_t base = snake_base_speed((Level)g->level);
  uint16_t drop = (uint16_t)(stage * 10u);
  g->step_ms = (base > drop + SPEED_MIN_MS) ? (uint16_t)(base - drop) : SPEED_MIN_MS;
  g->has_food = (uint8_t)random_free_cell(g, &g->food);
}

const char *snake_stage_name(uint8_t stage)
{
  return CAMPAIGN_NAMES[stage < CAMPAIGN_STAGES ? stage : (CAMPAIGN_STAGES - 1)];
}

/* ---------------- Public API ---------------------------------------------- */
uint16_t snake_base_speed(Level level)
{
  switch (level)
  {
    case LEVEL_EASY: return SPEED_EASY_MS;
    case LEVEL_HARD: return SPEED_HARD_MS;
    default:         return SPEED_NORMAL_MS;
  }
}

void snake_set_rng(SnakeGame *g, SnakeRandFn r, void *ctx)
{
  g->rand_fn = r;
  g->rand_ctx = ctx;
}

void snake_init(SnakeGame *g, GameMode mode, Level level, SnakeRandFn r, void *ctx)
{
  memset(g, 0, sizeof(*g));
  g->rand_fn = r;
  g->rand_ctx = ctx;
  g->mode = (uint8_t)mode;
  g->level = (uint8_t)level;
  g->step_ms = snake_base_speed(level);
  g->dir = DIR_RIGHT;
  g->status = SNK_RUNNING;

  if (mode == MODE_CAMPAIGN)
  {
    load_campaign_stage(g, 0);
    return;
  }

  if (mode == MODE_OBSTACLES)
  {
    g->layout = (uint8_t)level;     /* EASY/NORMAL/HARD -> layout 0/1/2 */
    if (g->layout == 0 || g->layout == 2)
    {
      add_rects(g, LAYOUT_CORNERS, COUNT_OF(LAYOUT_CORNERS));
    }
    if (g->layout == 1 || g->layout == 2)
    {
      add_rects(g, LAYOUT_CORRIDOR, COUNT_OF(LAYOUT_CORRIDOR));
    }
  }

  /* body: tail (4,11) .. head (6,11), heading right */
  const int sy = GRID_ROWS / 2;
  for (int i = 0; i < START_LENGTH; i++)
  {
    Cell c = { (uint8_t)(4 + i), (uint8_t)sy };
    g->body[i] = c;
    occ_set(g->occ, c.x, c.y);
  }
  g->head = START_LENGTH - 1;
  g->length = START_LENGTH;

  g->has_food = (uint8_t)random_free_cell(g, &g->food);
}

int snake_set_dir(SnakeGame *g, Dir d)
{
  if (g->status != SNK_RUNNING || d == DIR_NONE)
  {
    return 0;
  }
  Dir last = (g->qlen > 0) ? g->queue[g->qlen - 1] : g->dir;
  if (d == last || opposite(d, last))
  {
    return 0;
  }
  if (g->qlen >= 2)
  {
    return 0;
  }
  g->queue[g->qlen++] = d;
  return 1;
}

Cell snake_segment(const SnakeGame *g, uint16_t i)
{
  uint16_t idx = (uint16_t)((g->head + SNAKE_MAX_LEN - (i % SNAKE_MAX_LEN)) % SNAKE_MAX_LEN);
  return g->body[idx];
}

Dir snake_next_dir(const SnakeGame *g)
{
  return (g->qlen > 0) ? g->queue[0] : g->dir;
}

int snake_next_cell(const SnakeGame *g, Cell *out)
{
  int dx, dy;
  Cell h = snake_segment(g, 0);
  dir_delta(snake_next_dir(g), &dx, &dy);
  int nx = h.x + dx, ny = h.y + dy;
  if (!in_grid(nx, ny))
  {
    if (g->mode == MODE_WRAP)
    {
      nx = (nx + GRID_COLS) % GRID_COLS;
      ny = (ny + GRID_ROWS) % GRID_ROWS;
    }
    else
    {
      return 0;
    }
  }
  out->x = (uint8_t)nx;
  out->y = (uint8_t)ny;
  return 1;
}

uint8_t snake_progress(const SnakeGame *g)
{
  if (g->step_ms == 0)
  {
    return 0;
  }
  uint32_t p = ((uint32_t)g->acc_ms * 255u) / g->step_ms;
  return (uint8_t)(p > 255u ? 255u : p);
}

int snake_is_body(const SnakeGame *g, int x, int y)
{
  return in_grid(x, y) && occ_get(g->occ, x, y);
}

int snake_is_obstacle(const SnakeGame *g, int x, int y)
{
  return in_grid(x, y) && occ_get(g->obst, x, y);
}

int snake_food_ahead(const SnakeGame *g, int n)
{
  int dx, dy;
  Cell h = snake_segment(g, 0);
  dir_delta(snake_next_dir(g), &dx, &dy);
  int x = h.x, y = h.y;
  for (int i = 0; i < n; i++)
  {
    x += dx;
    y += dy;
    if (!in_grid(x, y))
    {
      return 0;
    }
    if ((g->has_food && g->food.x == x && g->food.y == y) ||
        (g->has_bonus && g->bonus.x == x && g->bonus.y == y))
    {
      return 1;
    }
  }
  return 0;
}

uint32_t snake_step(SnakeGame *g)
{
  uint32_t evts = 0;
  if (g->status != SNK_RUNNING)
  {
    return 0;
  }

  Dir d = g->dir;
  if (g->qlen > 0)
  {
    d = g->queue[0];
    g->queue[0] = g->queue[1];
    g->qlen--;
  }

  int dx, dy;
  dir_delta(d, &dx, &dy);
  Cell h = snake_segment(g, 0);
  int nx = h.x + dx, ny = h.y + dy;
  g->dir = d;
  g->crash = h;

  /* wall: wrap around in MODE_WRAP, fatal edge otherwise */
  if (!in_grid(nx, ny))
  {
    if (g->mode == MODE_WRAP)
    {
      nx = (nx + GRID_COLS) % GRID_COLS;
      ny = (ny + GRID_ROWS) % GRID_ROWS;
    }
    else
    {
      g->status = SNK_DEAD;
      g->death = DEATH_WALL;
      return evts | SNK_EVT_DIED;
    }
  }
  if (occ_get(g->obst, nx, ny))
  {
    g->status = SNK_DEAD;
    g->death = DEATH_OBSTACLE;
    g->crash.x = (uint8_t)nx;
    g->crash.y = (uint8_t)ny;
    return evts | SNK_EVT_DIED;
  }

  Cell tail = snake_segment(g, (uint16_t)(g->length - 1));
  int tail_moves = (g->grow == 0);
  if (occ_get(g->occ, nx, ny) && !(tail_moves && tail.x == nx && tail.y == ny))
  {
    g->status = SNK_DEAD;
    g->death = DEATH_SELF;
    g->crash.x = (uint8_t)nx;
    g->crash.y = (uint8_t)ny;
    return evts | SNK_EVT_DIED;
  }

  /* move */
  if (tail_moves)
  {
    occ_clr(g->occ, tail.x, tail.y);
  }
  else
  {
    g->grow--;
    g->length++;
  }
  g->head = (uint16_t)((g->head + 1) % SNAKE_MAX_LEN);
  g->body[g->head].x = (uint8_t)nx;
  g->body[g->head].y = (uint8_t)ny;
  occ_set(g->occ, nx, ny);
  g->steps++;
  evts |= SNK_EVT_STEP;

  /* food */
  if (g->has_food && g->food.x == nx && g->food.y == ny)
  {
    g->has_food = 0;
    g->score += FOOD_POINTS;
    g->foods++;
    g->grow++;
    g->foods_since_bonus++;
    evts |= SNK_EVT_ATE_FOOD;
    if ((g->foods % SPEED_EVERY_FOODS) == 0 && g->step_ms > SPEED_MIN_MS)
    {
      g->step_ms = (uint16_t)((g->step_ms - SPEED_STEP_MS < SPEED_MIN_MS) ?
                              SPEED_MIN_MS : g->step_ms - SPEED_STEP_MS);
      evts |= SNK_EVT_SPEED_UP;
    }
    if (g->foods_since_bonus >= BONUS_EVERY_FOODS && !g->has_bonus)
    {
      if (random_free_cell(g, &g->bonus))
      {
        g->has_bonus = 1;
        g->bonus_ms_left = BONUS_LIFETIME_MS;
        g->foods_since_bonus = 0;
        evts |= SNK_EVT_BONUS_SPAWN;
      }
    }
    g->has_food = (uint8_t)random_free_cell(g, &g->food);

    if (g->mode == MODE_CAMPAIGN)
    {
      g->stage_foods++;
      if (g->stage_foods >= g->stage_goal)
      {
        g->score += STAGE_CLEAR_BONUS;
        if (g->stage + 1u >= CAMPAIGN_STAGES)
        {
          g->status = SNK_WON;
          return evts | SNK_EVT_WON;
        }
        load_campaign_stage(g, (uint8_t)(g->stage + 1u));
        return evts | SNK_EVT_STAGE_CLEAR;
      }
    }
  }
  else if (g->has_bonus && g->bonus.x == nx && g->bonus.y == ny)
  {
    g->has_bonus = 0;
    g->score += BONUS_POINTS;
    g->bonuses++;
    g->grow += 2;
    evts |= SNK_EVT_ATE_BONUS;
  }

  /* victory: every free cell is covered */
  uint16_t capacity = (uint16_t)(SNAKE_MAX_LEN - g->obstacle_count);
  if (g->length >= capacity || (!g->has_food && !g->has_bonus && g->grow == 0))
  {
    g->status = SNK_WON;
    evts |= SNK_EVT_WON;
    return evts;
  }

  update_near_wall(g, &evts);
  return evts;
}

uint32_t snake_update(SnakeGame *g, uint32_t elapsed_ms)
{
  uint32_t evts = 0;
  if (g->status != SNK_RUNNING)
  {
    return 0;
  }
  /* a long gap (debugger halt, flash erase) must not jump several cells */
  if (elapsed_ms > g->step_ms)
  {
    elapsed_ms = g->step_ms;
  }

  if (g->has_bonus)
  {
    if (elapsed_ms >= g->bonus_ms_left)
    {
      g->has_bonus = 0;
      g->bonus_ms_left = 0;
      evts |= SNK_EVT_BONUS_EXPIRE;
    }
    else
    {
      g->bonus_ms_left = (uint16_t)(g->bonus_ms_left - elapsed_ms);
    }
  }

  g->acc_ms = (uint16_t)(g->acc_ms + elapsed_ms);
  if (g->acc_ms >= g->step_ms)
  {
    g->acc_ms = (uint16_t)(g->acc_ms - g->step_ms);
    evts |= snake_step(g);
  }
  return evts;
}

int snake_validate(const SnakeGame *g)
{
  uint32_t occ[GRID_ROWS];
  if (g->length < 1 || g->length > SNAKE_MAX_LEN || g->head >= SNAKE_MAX_LEN)
  {
    return 0;
  }
  if (g->dir < DIR_UP || g->dir > DIR_RIGHT || g->qlen > 2)
  {
    return 0;
  }
  if (g->step_ms < SPEED_MIN_MS || g->step_ms > SPEED_EASY_MS || g->status > SNK_WON)
  {
    return 0;
  }
  if (g->mode >= MODE_COUNT || g->level >= LEVEL_COUNT)
  {
    return 0;
  }
  memset(occ, 0, sizeof(occ));
  for (uint16_t i = 0; i < g->length; i++)
  {
    Cell c = snake_segment(g, i);
    if (!in_grid(c.x, c.y) || occ_get(occ, c.x, c.y))
    {
      return 0;
    }
    occ_set(occ, c.x, c.y);
  }
  return memcmp(occ, g->occ, sizeof(occ)) == 0;
}
