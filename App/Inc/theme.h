/**
 * @file    theme.h
 * @brief   Colour themes ("Neon Arcade" and "Classic Nokia LCD").
 */
#ifndef THEME_H
#define THEME_H

#include <stdint.h>
#include "app_types.h"

typedef struct
{
  const char *name;
  uint16_t bg;            /* screen background (menus)        */
  uint16_t grid_a;        /* checkerboard cell colours        */
  uint16_t grid_b;
  uint16_t hud_bg;
  uint16_t hud_line;
  uint16_t hud_label;
  uint16_t hud_text;
  uint16_t border;
  uint16_t border_hi;     /* 1 px highlight inside the frame  */
  uint16_t border_warn;   /* head one cell from a wall        */
  uint16_t border_hit;    /* crash flash                      */
  uint16_t snake_head;
  uint16_t snake_tail;
  uint16_t eye;
  uint16_t pupil;
  uint16_t tongue;
  uint16_t food;
  uint16_t food_glow;
  uint16_t food_leaf;
  uint16_t bonus;
  uint16_t bonus_glow;
  uint16_t obstacle;
  uint16_t obstacle_hi;
  uint16_t obstacle_lo;
  uint16_t text;
  uint16_t text_dim;
  uint16_t accent;
  uint16_t accent2;
  uint16_t panel;
  uint16_t panel_edge;
  uint16_t select_bg;
  uint16_t select_text;
  uint16_t overlay;
  uint16_t good;          /* green status                     */
  uint16_t bad;           /* red status                       */
} Theme;

const Theme *theme_get(uint8_t id);

#endif /* THEME_H */
