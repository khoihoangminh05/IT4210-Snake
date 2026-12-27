/**
 * @file    app_config.h
 * @brief   Every tunable of the project in one place (pins, thresholds, timings).
 *
 * Pins used by external modules (all checked against the STM32F429I-DISC1 BSP:
 * they do not collide with LTDC, FMC/SDRAM, SPI5, I2C3 or the gyro):
 *   Joystick VRx -> PC3 (ADC1_IN13)    Joystick VRy -> PA5 (ADC1_IN5)
 *   Joystick SW  -> PG2 (EXTI2, pull-up, active low)
 *   Passive buzzer -> PB4 (TIM3_CH1 PWM)
 *   Vibration motor module IN -> PB7 (TIM4_CH2 PWM)
 *   On-board: LD3 PG13, LD4 PG14, USER button B1 PA0 (EXTI0 + WKUP1), USART1 PA9/PA10
 */
#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/* ---------------- Screen / playfield geometry (240 x 320 portrait) -------- */
#define LCD_W               240
#define LCD_H               320
#define HUD_H               44      /* top bar: score, best, icons            */
#define BORDER_PX           6       /* frame around the grid                  */
#define CELL_PX             12
#define GRID_COLS           19      /* 6 + 19*12 + 6 = 240                    */
#define GRID_ROWS           22      /* 44 + 6 + 22*12 + 6 = 320               */
#define FIELD_X0            (BORDER_PX)
#define FIELD_Y0            (HUD_H + BORDER_PX)

/* ---------------- Game rules ---------------------------------------------- */
#define SPEED_EASY_MS       200     /* ms per step                            */
#define SPEED_NORMAL_MS     150
#define SPEED_HARD_MS       110
#define SPEED_MIN_MS        65
#define SPEED_STEP_MS       8       /* faster by 8 ms ...                     */
#define SPEED_EVERY_FOODS   3       /* ... every 3 normal foods               */
#define FOOD_POINTS         10
#define BONUS_POINTS        30
#define BONUS_EVERY_FOODS   5       /* a bonus appears after every 5 foods    */
#define BONUS_LIFETIME_MS   6000
#define START_LENGTH        3

/* ---------------- Joystick (12-bit ADC, module powered from 3V) ----------- */
#define JOY_CENTER_DEFAULT  2048
#define JOY_DEADZONE        900     /* direction when |v - center| > 900      */
#define JOY_RELEASE         600     /* back to centre when |v - center| < 600 */
#define JOY_SWAP_XY         0       /* set to 1 if the module is rotated 90°  */
#define JOY_INVERT_X        0       /* 1: pushing right lowers the X value    */
#define JOY_INVERT_Y        0       /* measured on the real kit + KY-023     */
#define JOY_REPEAT_DELAY_MS 350     /* menu auto-repeat when held             */
#define JOY_REPEAT_RATE_MS  140

/* ---------------- Buttons ------------------------------------------------- */
#define BTN_DEBOUNCE_MS     30
#define BTN_LONG_MS         1000

/* ---- Buzzer module ----
 * 1 = module marked "low level trigger" / "Hoạt động mức thấp" (MH-FMD: PNP
 *     transistor, the buzzer is ON while I/O is LOW), 0 = bare buzzer or a
 *     module triggered by a HIGH level. A wrong value = buzzer coil powered
 *     all the time (passive: silent but warm; active: beeps non-stop).     */
#define BUZZER_ACTIVE_LOW   1
/* 1 = passive buzzer (melodies, the pitch follows the PWM frequency)
 * 0 = active buzzer (fixed tone, only on/off: patterns play as beep rhythms) */
#define BUZZER_PASSIVE      1

/* ---- Vibration motor module ----
 * Real ERM coin motors need ~60-70 % duty to overcome static friction and start
 * spinning. Any non-zero pattern duty (1..100 %) is mapped to
 * [MOTOR_MIN_DUTY .. 100 %] so light events still spin up reliably.        */
#define MOTOR_MIN_DUTY      68

/* ---------------- Tilt control (on-board gyro, rate based "flick") --------- */
#define TILT_THRESHOLD_DPS  120     /* angular rate that counts as a flick    */
#define TILT_REFRACTORY_MS  280
#define TILT_SWAP_XY        0
#define TILT_INVERT_X       1       /* dip top edge -> UP, dip bottom -> DOWN */
#define TILT_INVERT_Y       0

/* ---------------- Touch -------------------------------------------------- */
#define SWIPE_MIN_PX        28

/* ---------------- Rendering ---------------------------------------------- */
#define FRAME_MS            16      /* ~60 FPS, paced by LTDC vertical blank  */

/* ---------------- Internal flash storage (sector 23, last 128 KB) ---------- */
#define STORE_FLASH_ADDR    0x081E0000UL
#define STORE_FLASH_SIZE    (128UL * 1024UL)

/* ---------------- Debug UART -------------------------------------------- */
#define LOG_ENABLE          1
#define LOG_RING_SIZE       2048

#endif /* APP_CONFIG_H */
