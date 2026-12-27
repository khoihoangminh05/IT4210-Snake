/**
 * @file    feedback.h
 * @brief   FeedbackTask: passive buzzer (TIM3_CH1 PWM, PB4), vibration motor
 *          (TIM4_CH2 PWM, PB7) and LEDs LD3/LD4, driven by FeedbackEvent
 *          messages so that the render loop never waits for a sound.
 */
#ifndef FEEDBACK_H
#define FEEDBACK_H

#include <stdint.h>
#include "app_types.h"

void feedback_init_hw(void);
void feedback_task(void *argument);
void feedback_set_mode(uint8_t mode);  /* FeedbackMode */
void feedback_all_off(void);           /* immediate, used before Standby */

#endif /* FEEDBACK_H */
