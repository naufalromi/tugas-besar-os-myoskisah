#include "header/user/sys-wrapper.h"
#include "header/stdlib/string.h"
#include "header/user/cursor.h"

void syscall(uint32_t eax, uint32_t ebx, uint32_t ecx, uint32_t edx) {
    __asm__ volatile("mov %0, %%ebx" : /* <Empty> */ : "r"(ebx));
    __asm__ volatile("mov %0, %%ecx" : /* <Empty> */ : "r"(ecx));   
    __asm__ volatile("mov %0, %%edx" : /* <Empty> */ : "r"(edx));
    __asm__ volatile("mov %0, %%eax" : /* <Empty> */ : "r"(eax));
    __asm__ volatile("int $0x30");
}

void putc(char c, uint8_t color, uint8_t row, uint8_t col) {
    CursorPosition pos;
    pos.parts.row = row;
    pos.parts.col = col;
    syscall(5, (uint32_t)c, (uint32_t)color, (uint32_t)pos.packed);
}

void puts(char *str, uint32_t len, uint8_t color, uint8_t row, uint8_t col) {
    for (uint32_t i = 0; i < len; i++) {
        if (str[i] == '\0') break;
        putc(str[i], color, row, col + i);
    }
}

void set_cursor(uint8_t row, uint8_t col) {
    CursorPosition pos;
    pos.parts.row = row;
    pos.parts.col = col;
    syscall(6, 0, 0, (uint32_t)pos.packed);
}

char getc(){
    char buf;
    syscall(4, (uint32_t) &buf, 0, 0);
    return buf;
}