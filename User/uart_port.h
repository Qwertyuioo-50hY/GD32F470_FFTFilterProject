#ifndef UART_PORT_H
#define UART_PORT_H

#include <stdint.h>
#include <stdbool.h>

void     tjc_init(void);
uint32_t tjc_connect(uint32_t target_baud);
bool     tjc_poll_touch(uint16_t *x, uint16_t *y);
void     tjc_cmd(const char *cmd);
void     tjc_cmdf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

void  dbg_init(void);
void  dbg_printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
int   dbg_getc(void);
char *fmt_fixed(char *buf, float v, uint32_t decimals);

#endif
