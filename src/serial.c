/* serial.c — COM1 (0x3F8) polling UART at 115200 8N1 and a minimal kprintf. */

#include <stdarg.h>
#include "types.h"
#include "serial.h"

static void outb(u16 port, u8 v) {
    __asm__ volatile("outb %0, %1" : : "a"(v), "Nd"(port));
}
static u8 inb(u16 port) {
    u8 v;
    __asm__ volatile("inb %1, %0" : "=a"(v) : "Nd"(port));
    return v;
}

void serial_init(void) {
    outb(COM1 + 1, 0x00);            /* disable interrupts */
    outb(COM1 + 3, 0x80);            /* DLAB on */
    outb(COM1 + 0, 0x01);            /* 115200 = divisor 1 */
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x03);            /* 8N1, DLAB off */
    outb(COM1 + 2, 0xC7);            /* FIFO clear/enable */
    outb(COM1 + 4, 0x0B);            /* IRQs, RTS/DSR set */
}

static bool tx_empty(void) { return (inb(COM1 + 5) & 0x20) != 0; }

void serial_putc(char c) {
    if (c == '\n') serial_putc('\r');
    while (!tx_empty()) __asm__ volatile("pause");
    outb(COM1, (u8)c);
}

void serial_puts(const char *s) { while (*s) serial_putc(*s++); }

void serial_write_hex(u64 v) {
    static const char hx[] = "0123456789abcdef";
    char buf[18];
    int i = 0;
    if (v == 0) { serial_putc('0'); return; }
    while (v) { buf[i++] = hx[v & 0xF]; v >>= 4; }
    while (i) serial_putc(buf[--i]);
}

void serial_write_dec(u64 v, bool neg) {
    char buf[24];
    int i = 0;
    if (neg) serial_putc('-');
    if (v == 0) { serial_putc('0'); return; }
    while (v) { buf[i++] = (char)('0' + (v % 10)); v /= 10; }
    while (i) serial_putc(buf[--i]);
}

static void write_long(u64 v) { serial_write_hex(v); }

void kprintf(const char *fmt, ...) {
    va_list args;
    __builtin_va_start(args, fmt);
    for (const char *p = fmt; *p; p++) {
        if (*p != '%') { serial_putc(*p); continue; }
        p++;
        switch (*p) {
        case 's': serial_puts(__builtin_va_arg(args, char *)); break;
        case 'c': serial_putc((char)__builtin_va_arg(args, int)); break;
        case 'd': {
            i64 v = __builtin_va_arg(args, i64);
            serial_write_dec(v < 0 ? (u64)-v : (u64)v, v < 0);
            break;
        }
        case 'u': serial_write_dec(__builtin_va_arg(args, u32), false); break;
        case 'x': write_long(__builtin_va_arg(args, u32) & 0xFFFFFFFF); break;
        case 'l':
            if (*(p + 1) == 'l') { p++; write_long(__builtin_va_arg(args, u64)); }
            else write_long(__builtin_va_arg(args, u32) & 0xFFFFFFFF);
            break;
        case 'p': write_long(__builtin_va_arg(args, u64)); break;
        default:  serial_putc(*p); break;
        }
    }
    __builtin_va_end(args);
}
