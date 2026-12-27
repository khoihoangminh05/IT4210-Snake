/**
 * @file    log.c
 * @brief   UART telemetry (TX ring buffer + interrupts) and key commands (RX).
 */
#include "log.h"
#include "app_config.h"
#include "app_types.h"
#include "app_tasks.h"
#include "usart.h"
#include "cmsis_os.h"
#include <stdio.h>
#include <string.h>

static char s_ring[LOG_RING_SIZE];
static volatile uint32_t s_head;          /* write index                     */
static volatile uint32_t s_tail;          /* read index                      */
static volatile uint32_t s_tx_len;        /* bytes of the running transfer   */
static volatile uint8_t  s_busy;
static uint8_t s_rx_byte;
static uint8_t s_esc;                     /* ANSI arrow key decoder state    */

/* start the next contiguous chunk if the UART is idle (call with IRQs off) */
static void kick(void)
{
  if (s_busy || s_head == s_tail)
  {
    return;
  }
  uint32_t end = (s_head > s_tail) ? s_head : LOG_RING_SIZE;
  uint32_t len = end - s_tail;
  if (len > 255u)
  {
    len = 255u;
  }
  s_busy = 1;
  s_tx_len = len;
  if (HAL_UART_Transmit_IT(&huart1, (uint8_t *)&s_ring[s_tail], (uint16_t)len) != HAL_OK)
  {
    s_busy = 0;
  }
}

static void log_write(const char *s, uint32_t n)
{
  uint32_t primask = __get_PRIMASK();
  __disable_irq();
  for (uint32_t i = 0; i < n; i++)
  {
    uint32_t next = (s_head + 1u) % LOG_RING_SIZE;
    if (next == s_tail)
    {
      break;                              /* full: drop the rest             */
    }
    s_ring[s_head] = s[i];
    s_head = next;
  }
  kick();
  __set_PRIMASK(primask);
}

void log_init(void)
{
  s_head = s_tail = 0;
  s_busy = 0;
}

void log_vprintf(const char *fmt, va_list ap)
{
#if LOG_ENABLE
  char buf[192];
  int n = snprintf(buf, sizeof(buf), "[%7lu] ", (unsigned long)HAL_GetTick());
  if (n < 0)
  {
    return;
  }
  int m = vsnprintf(buf + n, sizeof(buf) - (size_t)n - 2u, fmt, ap);
  if (m < 0)
  {
    return;
  }
  n += m;
  if (n > (int)sizeof(buf) - 3)
  {
    n = (int)sizeof(buf) - 3;
  }
  buf[n++] = '\r';
  buf[n++] = '\n';
  log_write(buf, (uint32_t)n);
#else
  (void)fmt;
  (void)ap;
#endif
}

void log_printf(const char *fmt, ...)
{
  va_list ap;
  va_start(ap, fmt);
  log_vprintf(fmt, ap);
  va_end(ap);
}

void log_flush(uint32_t timeout_ms)
{
  uint32_t t0 = HAL_GetTick();
  while ((s_busy || s_head != s_tail) && (HAL_GetTick() - t0) < timeout_ms)
  {
  }
}

/* ---------------- HAL callbacks (USART1 IRQ) -------------------------------- */
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART1)
  {
    s_tail = (s_tail + s_tx_len) % LOG_RING_SIZE;
    s_busy = 0;
    kick();
  }
}

static void push_event(uint8_t type, uint8_t code, uint8_t flags)
{
  InputEvent e = { type, code, flags, SRC_UART, 0, 0 };
  if (g_inputQueue != NULL)
  {
    (void)osMessageQueuePut(g_inputQueue, &e, 0, 0);
  }
}

static void handle_key(uint8_t c)
{
  /* arrow keys arrive as ESC [ A/B/C/D */
  if (s_esc == 1) { s_esc = (c == '[') ? 2 : 0; return; }
  if (s_esc == 2)
  {
    s_esc = 0;
    switch (c)
    {
      case 'A': push_event(IN_DIR, DIR_UP, 0); break;
      case 'B': push_event(IN_DIR, DIR_DOWN, 0); break;
      case 'C': push_event(IN_DIR, DIR_RIGHT, 0); break;
      case 'D': push_event(IN_DIR, DIR_LEFT, 0); break;
      default: break;
    }
    return;
  }
  switch (c)
  {
    case 0x1B: s_esc = 1; break;
    case 'w': case 'W': push_event(IN_DIR, DIR_UP, 0); break;
    case 's': case 'S': push_event(IN_DIR, DIR_DOWN, 0); break;
    case 'a': case 'A': push_event(IN_DIR, DIR_LEFT, 0); break;
    case 'd': case 'D': push_event(IN_DIR, DIR_RIGHT, 0); break;
    case ' ': case '\r': case 'e': push_event(IN_BTN, BTN_SW, 0); break;
    case 'b': case 'p': push_event(IN_BTN, BTN_B1, 0); break;
    case 'B': push_event(IN_BTN, BTN_B1, IN_FLAG_LONG); break;
    case 'i': case 'h': case '?': push_event(IN_CMD, CMD_INFO, 0); break;
    case 'z': push_event(IN_CMD, CMD_STANDBY, 0); break;
    case 'X': push_event(IN_CMD, CMD_CLEAR_SCORES, 0); break;
    default: break;
  }
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART1)
  {
    handle_key(s_rx_byte);
    (void)HAL_UART_Receive_IT(&huart1, &s_rx_byte, 1);
  }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART1)
  {
    /* overrun/noise only aborts the reception: restart it */
    (void)HAL_UART_Receive_IT(&huart1, &s_rx_byte, 1);
  }
}

void log_start_rx(void)
{
  (void)HAL_UART_Receive_IT(&huart1, &s_rx_byte, 1);
}
