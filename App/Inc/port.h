/**
 * @file    port.h
 * @brief   Services the application core needs from the platform.
 *
 * app_core.c / ui.c only talk to the hardware through these functions.
 * app_tasks.c implements them on the STM32 (queues, flash, Standby, ...);
 * tests/render_screens.c implements them on the PC.
 */
#ifndef PORT_H
#define PORT_H

#include <stdint.h>
#include "app_types.h"
#include "snake_engine.h"

void     port_feedback(FeedbackEvent e);                 /* -> FeedbackTask  */
void     port_save(const Settings *s, const HighScores *hs); /* -> StorageTask */
void     port_apply_settings(const Settings *s);         /* feedback mode, tilt */
void     port_get_diag(DiagInfo *d);
uint32_t port_random(void);                              /* hardware RNG      */
void     port_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/* Enter Standby. A paused game (or NULL) is kept in backup SRAM so that it
 * can be resumed after the wake-up reset. Does not return on the STM32. */
void     port_enter_standby(const SnakeGame *paused_game, const Settings *s);

#endif /* PORT_H */
