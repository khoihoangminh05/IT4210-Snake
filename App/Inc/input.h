/**
 * @file    input.h
 * @brief   InputTask: joystick (ADC1 scan + DMA circular), push buttons
 *          (EXTI + debounce + long press), touch screen (tap / swipe) and the
 *          on-board gyroscope (tilt "flick"). Produces InputEvent messages.
 */
#ifndef INPUT_H
#define INPUT_H

#include <stdint.h>
#include "app_types.h"

void input_init_hw(void);            /* before the scheduler                  */
void input_task(void *argument);
void input_set_tilt(uint8_t enabled);
void input_fill_diag(DiagInfo *d);   /* live values for the Diagnostics page  */

#endif /* INPUT_H */
