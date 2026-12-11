#pragma once
/* serial.h — COM1 (0x3F8) polling UART driver, 115200 8N1, and a small
 * freestanding kprintf supporting %s %c %d %u %x %llx %p. */

#include "types.h"

#define COM1 0x3F8u

void serial_init(void);
void serial_putc(char c);
void serial_puts(const char *s);
void serial_write_hex(u64 v);
void serial_write_dec(u64 v, bool neg);
void kprintf(const char *fmt, ...);
