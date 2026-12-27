/**
 * @file    log.h
 * @brief   Debug telemetry on USART1 (ST-LINK virtual COM port, 115200 8N1).
 *          Non-blocking: lines go into a ring buffer sent by interrupts.
 *          Also receives single-key commands (w/a/s/d, space, b, p, i, z).
 */
#ifndef LOG_H
#define LOG_H

#include <stdint.h>
#include <stdarg.h>

void log_init(void);
void log_start_rx(void);                 /* after the input queue exists      */
void log_printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void log_vprintf(const char *fmt, va_list ap);
void log_flush(uint32_t timeout_ms);     /* wait until everything is sent      */

#endif /* LOG_H */
