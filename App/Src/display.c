/**
 * @file    display.c
 * @brief   Double-buffered LCD on LTDC + DMA2D accelerated fills/copies.
 *
 * SDRAM map (bank 2, 0xD0000000, 8 MB):
 *   0xD0000000  frame buffer A  240x320x2 = 150 KB
 *   0xD0025800  frame buffer B
 *   0xD004B000  playfield background cache
 *
 * Frame flow: draw into the back buffer -> write its address to the LTDC
 * layer shadow register -> request a reload at the next vertical blank ->
 * the LTDC "register reload" interrupt releases a semaphore -> swap roles.
 * The screen never shows a half-drawn frame (no tearing).
 */
#include "display.h"
#include "main.h"
#include "cmsis_os.h"
#include "stm32f429i_discovery_lcd.h"
#include "gfx.h"

#define FB_SIZE_BYTES   (GFX_W * GFX_H * 2u)
#define FB_A            ((uint16_t *)(LCD_FRAME_BUFFER))
#define FB_B            ((uint16_t *)(LCD_FRAME_BUFFER + FB_SIZE_BYTES))
#define FB_BG           ((uint16_t *)(LCD_FRAME_BUFFER + 2u * FB_SIZE_BYTES))

extern LTDC_HandleTypeDef LtdcHandler;          /* defined in the BSP */

static uint16_t *s_front = FB_A;
static uint16_t *s_back = FB_B;
static osSemaphoreId_t s_vsync;

/* ---------------- DMA2D back-end for gfx.c --------------------------------- */
void gfx_port_fill(uint16_t *dst, uint32_t stride, uint32_t w, uint32_t h, uint16_t c)
{
  DMA2D->CR = DMA2D_R2M;                         /* register -> memory      */
  DMA2D->OPFCCR = DMA2D_OUTPUT_RGB565;
  DMA2D->OCOLR = c;
  DMA2D->OMAR = (uint32_t)dst;
  DMA2D->OOR = stride - w;
  DMA2D->NLR = (w << DMA2D_NLR_PL_Pos) | h;
  DMA2D->CR |= DMA2D_CR_START;
  while (DMA2D->CR & DMA2D_CR_START)
  {
  }
}

void gfx_port_copy(uint16_t *dst, const uint16_t *src, uint32_t stride, uint32_t w, uint32_t h)
{
  DMA2D->CR = DMA2D_M2M;                         /* memory -> memory        */
  DMA2D->FGMAR = (uint32_t)src;
  DMA2D->FGOR = stride - w;
  DMA2D->FGPFCCR = DMA2D_INPUT_RGB565;
  DMA2D->OPFCCR = DMA2D_OUTPUT_RGB565;
  DMA2D->OMAR = (uint32_t)dst;
  DMA2D->OOR = stride - w;
  DMA2D->NLR = (w << DMA2D_NLR_PL_Pos) | h;
  DMA2D->CR |= DMA2D_CR_START;
  while (DMA2D->CR & DMA2D_CR_START)
  {
  }
}

/* Tint a region: foreground = constant colour (A8 format, alpha replaced by
 * a fixed value, so the memory it reads is irrelevant), background = the
 * frame buffer itself, output written back in place. One DMA2D transfer. */
void gfx_port_blend(uint16_t *dst, uint32_t stride, uint32_t w, uint32_t h, uint16_t c, uint8_t alpha)
{
  uint32_t r = (uint32_t)(c >> 11) << 3, g = (uint32_t)((c >> 5) & 0x3F) << 2, b = (uint32_t)(c & 0x1F) << 3;
  DMA2D->CR = DMA2D_M2M_BLEND;
  DMA2D->FGMAR = (uint32_t)dst;                  /* any readable memory      */
  DMA2D->FGOR = stride - w;
  DMA2D->FGPFCCR = DMA2D_INPUT_A8 | (DMA2D_REPLACE_ALPHA << DMA2D_FGPFCCR_AM_Pos) |
                   ((uint32_t)alpha << DMA2D_FGPFCCR_ALPHA_Pos);
  DMA2D->FGCOLR = (r << 16) | (g << 8) | b;
  DMA2D->BGMAR = (uint32_t)dst;
  DMA2D->BGOR = stride - w;
  DMA2D->BGPFCCR = DMA2D_INPUT_RGB565;
  DMA2D->OPFCCR = DMA2D_OUTPUT_RGB565;
  DMA2D->OMAR = (uint32_t)dst;
  DMA2D->OOR = stride - w;
  DMA2D->NLR = (w << DMA2D_NLR_PL_Pos) | h;
  DMA2D->CR |= DMA2D_CR_START;
  while (DMA2D->CR & DMA2D_CR_START)
  {
  }
}

/* ---------------- Init -------------------------------------------------------- */
void display_init(void)
{
  BSP_LCD_Init();                                /* LTDC, ILI9341, SDRAM    */

  /* The BSP assumes a 1 MHz PLL input (HSE 8 MHz / PLLM 8). This project uses
   * PLLM = 4 (2 MHz) for 180 MHz + a 45 MHz RNG clock, so the BSP setting
   * would give a 12 MHz pixel clock (131 Hz refresh). Recompute it from the
   * real PLLM: VCO = 2 MHz * 96 = 192 MHz, /R 4 = 48 MHz, /DIVR 8 = 6 MHz. */
  {
    uint32_t pll_in_mhz = HSE_VALUE / 1000000u / (RCC->PLLCFGR & RCC_PLLCFGR_PLLM);
    RCC_PeriphCLKInitTypeDef clk = {0};
    clk.PeriphClockSelection = RCC_PERIPHCLK_LTDC;
    clk.PLLSAI.PLLSAIN = 192u / pll_in_mhz;
    clk.PLLSAI.PLLSAIR = 4;
    clk.PLLSAIDivR = RCC_PLLSAIDIVR_8;
    HAL_RCCEx_PeriphCLKConfig(&clk);
  }
  __HAL_RCC_DMA2D_CLK_ENABLE();

  /* one RGB565 layer (the BSP default would be ARGB8888: twice the bandwidth) */
  LTDC_LayerCfgTypeDef l = {0};
  l.WindowX0 = 0;
  l.WindowX1 = GFX_W;
  l.WindowY0 = 0;
  l.WindowY1 = GFX_H;
  l.PixelFormat = LTDC_PIXEL_FORMAT_RGB565;
  l.Alpha = 255;
  l.Alpha0 = 0;
  l.BlendingFactor1 = LTDC_BLENDING_FACTOR1_CA;
  l.BlendingFactor2 = LTDC_BLENDING_FACTOR2_CA;
  l.FBStartAdress = (uint32_t)FB_A;
  l.ImageWidth = GFX_W;
  l.ImageHeight = GFX_H;
  HAL_LTDC_ConfigLayer(&LtdcHandler, &l, 0);

  gfx_port_fill(FB_A, GFX_W, GFX_W, GFX_H, 0x0000);
  gfx_port_fill(FB_B, GFX_W, GFX_W, GFX_H, 0x0000);
  gfx_port_fill(FB_BG, GFX_W, GFX_W, GFX_H, 0x0000);
  s_front = FB_A;
  s_back = FB_B;
  BSP_LCD_DisplayOn();
}

void display_rtos_init(void)
{
  s_vsync = osSemaphoreNew(1, 0, NULL);
  HAL_NVIC_SetPriority(LTDC_IRQn, 6, 0);         /* >= 5: may call RTOS API */
  HAL_NVIC_EnableIRQ(LTDC_IRQn);
}

uint16_t *display_backbuffer(void)
{
  return s_back;
}

uint16_t *display_bgcache(void)
{
  return FB_BG;
}

void display_swap(void)
{
  LTDC_Layer1->CFBAR = (uint32_t)s_back;         /* shadow register         */
  LTDC->ICR = LTDC_ICR_CRRIF;
  LTDC->IER |= LTDC_IER_RRIE;
  LTDC->SRCR = LTDC_SRCR_VBR;                    /* reload at vertical blank */
  if (s_vsync != NULL)
  {
    (void)osSemaphoreAcquire(s_vsync, 40);       /* <= one refresh (~15 ms) */
  }
  uint16_t *t = s_front;
  s_front = s_back;
  s_back = t;
}

void display_off(void)
{
  BSP_LCD_DisplayOff();
}

void display_ltdc_irq(void)
{
  if (LTDC->ISR & LTDC_ISR_RRIF)
  {
    LTDC->ICR = LTDC_ICR_CRRIF;
    LTDC->IER &= ~LTDC_IER_RRIE;
    if (s_vsync != NULL)
    {
      (void)osSemaphoreRelease(s_vsync);
    }
  }
  if (LTDC->ISR & (LTDC_ISR_FUIF | LTDC_ISR_TERRIF))
  {
    LTDC->ICR = LTDC_ICR_CFUIF | LTDC_ICR_CTERRIF; /* FIFO underrun: ignore  */
  }
}
