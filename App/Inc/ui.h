/**
 * @file    ui.h
 * @brief   Screen layout constants shared by the renderer (ui.c) and the
 *          touch hit-tests in app_core.c.
 */
#ifndef UI_H
#define UI_H

#include "app_config.h"

/* HUD buttons (top bar) */
#define HUD_BTN_Y         7
#define HUD_BTN_W         28
#define HUD_BTN_H         30
#define HUD_SOUND_X       174
#define HUD_PAUSE_X       206

/* Main menu rows */
#define MENU_Y0           96
#define MENU_ROW          25

/* Pause panel */
#define PAUSE_X           30
#define PAUSE_Y           104
#define PAUSE_W           180
#define PAUSE_H           172
#define PAUSE_ITEMS_Y     (PAUSE_Y + 58)
#define PANEL_ROW         32

/* Game over panel */
#define OVER_X            16
#define OVER_Y            62
#define OVER_W            208
#define OVER_H            244
#define OVER_ITEMS_Y      (OVER_Y + 168)

/* Diagnostics buttons */
#define DIAG_BTN_Y        286
#define DIAG_BTN_H        28
#define DIAG_BTN_W        72
#define DIAG_BTN_X(i)     (6 + (i) * 78)

#endif /* UI_H */
