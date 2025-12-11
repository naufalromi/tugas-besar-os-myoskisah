#ifndef _SYS_WRAPPER_H
#define _SYS_WRAPPER_H

#include <stdint.h>

void syscall(uint32_t eax, uint32_t ebx, uint32_t ecx, uint32_t edx);

void putc(char c, uint8_t color, uint8_t row, uint8_t col);

void puts(char *str, uint32_t len, uint8_t color, uint8_t row, uint8_t col);

void set_cursor(uint8_t row, uint8_t col);

char getc();

#endif