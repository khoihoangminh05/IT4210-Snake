/**
 * @file    test_snake_engine.c
 * @brief   PC unit tests for App/Src/snake_engine.c (no board needed).
 *          Build & run:  make -C tests      (gcc on Linux / WSL / MinGW)
 */
#include <stdio.h>
#include <string.h>
#include "snake_engine.h"

static int g_fail = 0, g_pass = 0;
#define CHECK(cond) do { if (cond) { g_pass++; } else { g_fail++; \
  printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define RUN(fn) do { printf("- %s\n", #fn); fn(); } while (0)

/* deterministic RNG for repeatable tests */
static uint32_t lcg_state;
static uint32_t lcg(void *ctx) { (void)ctx; lcg_state = lcg_state * 1664525u + 1013904223u; return lcg_state >> 8; }

static void new_game(SnakeGame *g, GameMode m, Level l)
{
  lcg_state = 12345;
  snake_init(g, m, l, lcg, NULL);
}

/* Put the food far away so that it does not interfere with a test */
static void park_food(SnakeGame *g, int x, int y) { g->food.x = (uint8_t)x; g->food.y = (uint8_t)y; g->has_food = 1; }

static void test_init(void)
{
  SnakeGame g;
  new_game(&g, MODE_CLASSIC, LEVEL_NORMAL);
  Cell h = snake_segment(&g, 0), t = snake_segment(&g, 2);
  CHECK(g.length == START_LENGTH);
  CHECK(h.x == 6 && h.y == 11);
  CHECK(t.x == 4 && t.y == 11);
  CHECK(g.dir == DIR_RIGHT);
  CHECK(g.step_ms == SPEED_NORMAL_MS);
  CHECK(g.has_food);
  CHECK(!snake_is_body(&g, g.food.x, g.food.y));
  CHECK(snake_validate(&g));
}

static void test_move_and_reverse_blocked(void)
{
  SnakeGame g;
  new_game(&g, MODE_CLASSIC, LEVEL_NORMAL);
  park_food(&g, 0, 0);
  CHECK(snake_set_dir(&g, DIR_LEFT) == 0);      /* 180 degrees: refused   */
  CHECK(snake_set_dir(&g, DIR_RIGHT) == 0);     /* same dir: ignored      */
  uint32_t e = snake_step(&g);
  CHECK(e & SNK_EVT_STEP);
  Cell h = snake_segment(&g, 0);
  CHECK(h.x == 7 && h.y == 11);
  CHECK(g.length == 3);
  CHECK(!snake_is_body(&g, 4, 11));             /* tail left that cell    */
}

static void test_two_step_queue(void)
{
  SnakeGame g;
  new_game(&g, MODE_CLASSIC, LEVEL_NORMAL);
  park_food(&g, 0, 0);
  /* quick UP then LEFT inside one step: a U-turn in two moves, not a 180 */
  CHECK(snake_set_dir(&g, DIR_UP) == 1);
  CHECK(snake_set_dir(&g, DIR_LEFT) == 1);
  CHECK(snake_set_dir(&g, DIR_DOWN) == 0);      /* queue full             */
  snake_step(&g);
  Cell h = snake_segment(&g, 0);
  CHECK(h.x == 6 && h.y == 10 && g.dir == DIR_UP);
  snake_step(&g);
  h = snake_segment(&g, 0);
  CHECK(h.x == 5 && h.y == 10 && g.dir == DIR_LEFT);
  CHECK(g.status == SNK_RUNNING);
}

static void test_reverse_via_queue_blocked(void)
{
  SnakeGame g;
  new_game(&g, MODE_CLASSIC, LEVEL_NORMAL);
  /* UP is queued; DOWN would reverse the *queued* direction -> refused */
  CHECK(snake_set_dir(&g, DIR_UP) == 1);
  CHECK(snake_set_dir(&g, DIR_DOWN) == 0);
}

static void run_to_wall(Dir d, int expect_near_once)
{
  SnakeGame g;
  new_game(&g, MODE_CLASSIC, LEVEL_EASY);
  park_food(&g, 0, 0);
  if (d == DIR_UP || d == DIR_DOWN)
  {
    snake_set_dir(&g, d);
  }
  else if (d == DIR_LEFT)
  {
    snake_set_dir(&g, DIR_UP);                  /* turn around first       */
    snake_step(&g);
    snake_set_dir(&g, DIR_LEFT);
  }
  int near_count = 0, died = 0;
  for (int i = 0; i < 40 && !died; i++)
  {
    uint32_t e = snake_step(&g);
    if (e & SNK_EVT_NEAR_WALL) { near_count++; }
    if (e & SNK_EVT_DIED) { died = 1; }
  }
  CHECK(died);
  CHECK(g.status == SNK_DEAD && g.death == DEATH_WALL);
  if (expect_near_once) { CHECK(near_count == 1); }
}

static void test_four_walls(void)
{
  run_to_wall(DIR_RIGHT, 1);
  run_to_wall(DIR_UP, 1);
  run_to_wall(DIR_DOWN, 1);
  run_to_wall(DIR_LEFT, 1);
}

static void test_eat_and_grow(void)
{
  SnakeGame g;
  new_game(&g, MODE_CLASSIC, LEVEL_NORMAL);
  park_food(&g, 7, 11);
  uint32_t e = snake_step(&g);
  CHECK(e & SNK_EVT_ATE_FOOD);
  CHECK(g.score == FOOD_POINTS);
  CHECK(g.has_food);
  CHECK(!snake_is_body(&g, g.food.x, g.food.y));
  CHECK(g.length == 3 && g.grow == 1);          /* grows on the next step  */
  park_food(&g, 0, 0);
  snake_step(&g);
  CHECK(g.length == 4 && g.grow == 0);
  CHECK(snake_is_body(&g, 5, 11));              /* tail stayed             */
  CHECK(snake_validate(&g));
}

static void test_self_bite(void)
{
  SnakeGame g;
  new_game(&g, MODE_CLASSIC, LEVEL_NORMAL);
  park_food(&g, 0, 0);
  g.grow = 3;                                    /* length 6 after 3 steps */
  snake_step(&g); snake_step(&g); snake_step(&g); /* head (9,11)           */
  snake_set_dir(&g, DIR_DOWN);  snake_step(&g);  /* (9,12)                 */
  snake_set_dir(&g, DIR_LEFT);  snake_step(&g);  /* (8,12)                 */
  snake_set_dir(&g, DIR_UP);
  uint32_t e = snake_step(&g);                   /* (8,11) is body         */
  CHECK(e & SNK_EVT_DIED);
  CHECK(g.death == DEATH_SELF);
  CHECK(g.crash.x == 8 && g.crash.y == 11);
}

static void test_chase_tail_allowed(void)
{
  SnakeGame g;
  new_game(&g, MODE_CLASSIC, LEVEL_NORMAL);
  park_food(&g, 0, 0);
  g.grow = 1;                                    /* length 4               */
  snake_step(&g);                                /* head (7,11), length 4  */
  snake_set_dir(&g, DIR_DOWN);  snake_step(&g);  /* head (7,12) len 4: (5,11)(6,11)(7,11)(7,12) */
  snake_set_dir(&g, DIR_LEFT);  snake_step(&g);  /* head (6,12) tail (6,11) */
  snake_set_dir(&g, DIR_UP);
  uint32_t e = snake_step(&g);                   /* enters (6,11) = tail that is leaving */
  CHECK(!(e & SNK_EVT_DIED));
  CHECK(g.status == SNK_RUNNING);
  CHECK(snake_validate(&g));
}

static void test_speed_up(void)
{
  SnakeGame g;
  new_game(&g, MODE_CLASSIC, LEVEL_EASY);
  for (int i = 0; i < 3; i++)
  {
    Cell h = snake_segment(&g, 0);
    park_food(&g, h.x + 1, h.y);
    snake_step(&g);
  }
  CHECK(g.foods == 3);
  CHECK(g.step_ms == SPEED_EASY_MS - SPEED_STEP_MS);
}

static void test_speed_floor(void)
{
  SnakeGame g;
  new_game(&g, MODE_CLASSIC, LEVEL_HARD);
  /* run along row 11 then snake around to eat many foods quickly */
  g.step_ms = SPEED_MIN_MS + 2;
  g.foods = 2;
  Cell h = snake_segment(&g, 0);
  park_food(&g, h.x + 1, h.y);
  snake_step(&g);
  CHECK(g.step_ms == SPEED_MIN_MS);
}

static void test_bonus_spawn_and_expire(void)
{
  SnakeGame g;
  new_game(&g, MODE_CLASSIC, LEVEL_EASY);
  for (int i = 0; i < BONUS_EVERY_FOODS; i++)
  {
    Cell h = snake_segment(&g, 0);
    if (i == 2) { snake_set_dir(&g, DIR_DOWN); }
    Dir d = snake_next_dir(&g);
    park_food(&g, h.x + (d == DIR_RIGHT), h.y + (d == DIR_DOWN));
    uint32_t e = snake_step(&g);
    CHECK(e & SNK_EVT_ATE_FOOD);
    if (i == BONUS_EVERY_FOODS - 1) { CHECK(e & SNK_EVT_BONUS_SPAWN); }
  }
  CHECK(g.has_bonus && g.bonus_ms_left == BONUS_LIFETIME_MS);
  CHECK(!(g.bonus.x == g.food.x && g.bonus.y == g.food.y));
  /* let it expire: steer in a safe loop while time passes */
  park_food(&g, 0, 0);
  uint32_t expired = 0;
  g.step_ms = 200;
  for (int t = 0; t < BONUS_LIFETIME_MS / 100 + 2 && !expired; t++)
  {
    g.acc_ms = 0;                                 /* time passes, no step   */
    expired = snake_update(&g, 100) & SNK_EVT_BONUS_EXPIRE;
  }
  CHECK(expired);
  CHECK(!g.has_bonus);
}

static void test_eat_bonus(void)
{
  SnakeGame g;
  new_game(&g, MODE_CLASSIC, LEVEL_EASY);
  park_food(&g, 0, 0);
  g.has_bonus = 1; g.bonus.x = 7; g.bonus.y = 11; g.bonus_ms_left = 3000;
  uint32_t e = snake_step(&g);
  CHECK(e & SNK_EVT_ATE_BONUS);
  CHECK(g.score == BONUS_POINTS && g.grow == 2 && !g.has_bonus);
}

static void test_obstacles(void)
{
  for (int lv = 0; lv < LEVEL_COUNT; lv++)
  {
    SnakeGame g;
    new_game(&g, MODE_OBSTACLES, (Level)lv);
    CHECK(g.obstacle_count > 0);
    /* start area and the path ahead on row 11 are free */
    for (int x = 2; x < GRID_COLS; x++) { CHECK(!snake_is_obstacle(&g, x, 11)); }
    CHECK(!snake_is_obstacle(&g, g.food.x, g.food.y));
  }
  /* hitting an obstacle */
  SnakeGame g;
  new_game(&g, MODE_OBSTACLES, LEVEL_EASY);       /* centre bar at y=7      */
  park_food(&g, 0, 21);
  snake_step(&g); snake_step(&g); snake_step(&g); /* head (9,11)            */
  snake_set_dir(&g, DIR_UP);
  uint32_t e = 0;
  for (int i = 0; i < 6 && !(e & SNK_EVT_DIED); i++) { e = snake_step(&g); }
  CHECK(e & SNK_EVT_DIED);
  CHECK(g.death == DEATH_OBSTACLE);
  CHECK(g.crash.x == 9 && g.crash.y == 7);
}

static void test_food_never_on_body_or_obstacle(void)
{
  int bad = 0;
  for (uint32_t seed = 1; seed <= 2000; seed++)
  {
    SnakeGame g;
    lcg_state = seed * 7919u;
    snake_init(&g, MODE_OBSTACLES, (Level)(seed % LEVEL_COUNT), lcg, NULL);
    if (!g.has_food || snake_is_body(&g, g.food.x, g.food.y) ||
        snake_is_obstacle(&g, g.food.x, g.food.y)) { bad++; }
  }
  CHECK(bad == 0);
}

static void test_update_timing(void)
{
  SnakeGame g;
  new_game(&g, MODE_CLASSIC, LEVEL_NORMAL);   /* 150 ms / step */
  park_food(&g, 0, 0);
  CHECK((snake_update(&g, 100) & SNK_EVT_STEP) == 0);
  CHECK(snake_progress(&g) > 150);
  CHECK(snake_update(&g, 60) & SNK_EVT_STEP);
  CHECK(g.acc_ms == 10);
  /* a 5 s gap (debugger halt) moves at most one cell */
  uint32_t steps = g.steps;
  snake_update(&g, 5000);
  CHECK(g.steps - steps <= 1);
}

static void test_validate_detects_corruption(void)
{
  SnakeGame g;
  new_game(&g, MODE_CLASSIC, LEVEL_NORMAL);
  CHECK(snake_validate(&g));
  SnakeGame bad = g;
  bad.occ[0] = 1;                               /* bitmap mismatch        */
  CHECK(!snake_validate(&bad));
  bad = g;
  bad.length = 0;
  CHECK(!snake_validate(&bad));
  bad = g;
  bad.body[bad.head].x = 99;
  CHECK(!snake_validate(&bad));
}

static void test_win(void)
{
  SnakeGame g;
  new_game(&g, MODE_CLASSIC, LEVEL_NORMAL);
  /* fill everything with obstacles except row 11, x = 4..8 (5 free cells) */
  memset(g.obst, 0, sizeof(g.obst));
  g.obstacle_count = 0;
  for (int y = 0; y < GRID_ROWS; y++)
    for (int x = 0; x < GRID_COLS; x++)
      if (!(y == 11 && x >= 4 && x <= 8)) { g.obst[y] |= 1u << x; g.obstacle_count++; }
  park_food(&g, 7, 11);
  g.grow = 2;                                   /* tail stays where it is */
  uint32_t e = snake_step(&g);                  /* eats at x=7            */
  CHECK(e & SNK_EVT_ATE_FOOD);
  CHECK(g.has_food && g.food.x == 8 && g.food.y == 11);  /* only free cell */
  e = snake_step(&g);                           /* eats at x=8: board full */
  CHECK(e & SNK_EVT_WON);
  CHECK(g.status == SNK_WON && g.length == 5);
}

static void test_wrap_mode(void)
{
  SnakeGame g;
  new_game(&g, MODE_WRAP, LEVEL_NORMAL);
  park_food(&g, 10, 0);

  /* cross right edge (x = GRID_COLS - 1 -> x = 0) */
  for (int i = 0; i < GRID_COLS - 6; i++)
  {
    uint32_t e = snake_step(&g);
    CHECK((e & SNK_EVT_DIED) == 0);
    CHECK(g.near_wall == 0);
  }
  CHECK(snake_segment(&g, 0).x == 0);
  CHECK(g.status == SNK_RUNNING);

  /* turn UP and cross top edge (y = 0 -> y = GRID_ROWS - 1) */
  CHECK(snake_set_dir(&g, DIR_UP));
  for (int i = 0; i < 12; i++)
  {
    uint32_t e = snake_step(&g);
    CHECK((e & SNK_EVT_DIED) == 0);
  }
  CHECK(snake_segment(&g, 0).y == GRID_ROWS - 1);
  CHECK(snake_validate(&g));
}

static void test_campaign_mode(void)
{
  SnakeGame g;
  new_game(&g, MODE_CAMPAIGN, LEVEL_NORMAL);
  CHECK(g.stage == 0 && g.stage_goal == 6);

  for (uint8_t s = 0; s < CAMPAIGN_STAGES; s++)
  {
    CHECK(g.stage == s);
    CHECK(snake_validate(&g));
    uint8_t goal = g.stage_goal;
    for (uint8_t f = 0; f < goal; f++)
    {
      Cell next;
      CHECK(snake_next_cell(&g, &next));
      g.food = next;
      g.has_food = 1;
      uint32_t e = snake_step(&g);
      CHECK(e & SNK_EVT_ATE_FOOD);
      if (f + 1u == goal)
      {
        if (s + 1u < CAMPAIGN_STAGES)
        {
          CHECK(e & SNK_EVT_STAGE_CLEAR);
          CHECK(g.stage == s + 1u);
          CHECK(g.status == SNK_RUNNING);
        }
        else
        {
          CHECK(e & SNK_EVT_WON);
          CHECK(g.status == SNK_WON);
        }
      }
    }
  }
}

int main(void)
{
  printf("snake_engine unit tests (grid %dx%d)\n", GRID_COLS, GRID_ROWS);
  RUN(test_init);
  RUN(test_move_and_reverse_blocked);
  RUN(test_two_step_queue);
  RUN(test_reverse_via_queue_blocked);
  RUN(test_four_walls);
  RUN(test_eat_and_grow);
  RUN(test_self_bite);
  RUN(test_chase_tail_allowed);
  RUN(test_speed_up);
  RUN(test_speed_floor);
  RUN(test_bonus_spawn_and_expire);
  RUN(test_eat_bonus);
  RUN(test_obstacles);
  RUN(test_food_never_on_body_or_obstacle);
  RUN(test_update_timing);
  RUN(test_validate_detects_corruption);
  RUN(test_win);
  RUN(test_wrap_mode);
  RUN(test_campaign_mode);
  printf("\n%d checks passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
