#pragma once
#include <stdint.h>

void fb_putchar(char c, uint8_t fg, uint8_t bg);
void kprintf(const char *fmt, ...);