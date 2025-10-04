#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/text/framebuffer.h"
#include "header/stdlib/string.h"
#include "header/cpu/portio.h"

void framebuffer_set_cursor(uint8_t r, uint8_t c) {
    uint16_t pos = r * 80 + c;
    out(0x3D4, 0x0E);
    out(0x3D5, (pos >> 8) & 0xFF);
    out(0x3D4, 0x0F);
    out(0x3D5, pos & 0xFF);
}

void framebuffer_write(uint8_t row, uint8_t col, char c, uint8_t fg, uint8_t bg) {
    int position = (row*80) + col;
    int offset = position*2;
    FRAMEBUFFER_MEMORY_OFFSET[offset] = c;
    FRAMEBUFFER_MEMORY_OFFSET[offset+1] = fg | bg;
}

void framebuffer_clear(void) {
    char space = ' ';
    uint8_t attribute = (0x0 << 4) | (0xF & 0x0F);
    for (int i = 0; i < 80 * 25; i++) {
        FRAMEBUFFER_MEMORY_OFFSET[i * 2] = space;
        FRAMEBUFFER_MEMORY_OFFSET[i * 2 + 1] = attribute;
    }
    framebuffer_set_cursor(0, 0);
}
