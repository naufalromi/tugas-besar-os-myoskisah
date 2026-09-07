#include <stdarg.h>
#include <stdbool.h>
#include "header/text/framebuffer.h"
#include "header/text/kprintf.h"

static uint8_t cursor_row = 0;
static uint8_t cursor_col = 0;

void fb_putchar(char c, uint8_t fg, uint8_t bg) {
    if (c == '\n') {
        cursor_row++;
        cursor_col = 0;
    } else {
        framebuffer_write(cursor_row, cursor_col, c, fg, bg);
        cursor_col++;
        if (cursor_col >= FRAMEBUFFER_WIDTH) {
            cursor_col = 0;
            cursor_row++;
        }
    }
    if (cursor_row >= FRAMEBUFFER_HEIGHT) {
        cursor_row = 0; // (optional: scroll)
    }
    framebuffer_set_cursor(cursor_row, cursor_col);
}

static void print_decimal(int value, uint8_t fg, uint8_t bg) {
    char buf[12];
    uint32_t i = 0;
    bool negative = false;
    if (value == 0) {
        fb_putchar('0', fg, bg);
        return;
    }
    if (value < 0) {
        negative = true;
        value = -value;
    }
    while (value > 0 && i < sizeof(buf)) {
        buf[i++] = '0' + (value % 10);
        value /= 10;
    }
    if (negative) fb_putchar('-', fg, bg);
    while (i--) fb_putchar(buf[i], fg, bg);
}

static void print_hex(uint32_t value, uint8_t fg, uint8_t bg) {
    const char *hex = "0123456789ABCDEF";
    fb_putchar('0', fg, bg);
    fb_putchar('x', fg, bg);
    for (int i = 28; i >= 0; i -= 4)
        fb_putchar(hex[(value >> i) & 0xF], fg, bg);
}

void kprintf(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    for (const char *p = fmt; *p; p++) {
        if (*p != '%') {
            fb_putchar(*p, 0x0F, 0x00);
            continue;
        }
        p++;
        switch (*p) {
            case 's': {
                char *s = va_arg(args, char *);
                while (*s)
                    fb_putchar(*s++, 0x0F, 0x00);
                break;
            }
            case 'd': {
                int val = va_arg(args, int);
                print_decimal(val, 0x0F, 0x00);
                break;
            }
            case 'x': {
                uint32_t val = va_arg(args, uint32_t);
                print_hex(val, 0x0F, 0x00);
                break;
            }
            case 'c': {
                char c = (char)va_arg(args, int);
                fb_putchar(c, 0x0F, 0x00);
                break;
            }
            case '%': {
                fb_putchar('%', 0x0F, 0x00);
                break;
            }
        }
    }
    va_end(args);
}