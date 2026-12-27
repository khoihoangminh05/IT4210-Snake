/**
 * @file    display.h
 * @brief   LCD driver: ILI9341 + LTDC (via the ST BSP), two RGB565 frame
 *          buffers in SDRAM, buffer swap on vertical blank, DMA2D drawing.
 */
#ifndef DISPLAY_H
#define DISPLAY_H

#include <stdint.h>

void      display_init(void);        /* before the scheduler (uses HAL_Delay) */
void      display_rtos_init(void);   /* creates the v-sync semaphore          */
uint16_t *display_backbuffer(void);  /* buffer to draw the next frame into    */
uint16_t *display_bgcache(void);     /* scratch buffer (playfield cache)      */
void      display_swap(void);        /* show the back buffer at next v-blank  */
void      display_off(void);         /* before Standby                        */
void      display_ltdc_irq(void);    /* called from LTDC_IRQHandler           */

#endif /* DISPLAY_H */
