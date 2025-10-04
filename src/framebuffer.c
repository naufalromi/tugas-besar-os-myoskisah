#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/text/framebuffer.h"
#include "header/stdlib/string.h"
#include "header/cpu/portio.h"

#define FRAMEBUFFER_WIDTH  80
#define FRAMEBUFFER_HEIGHT 25
#define VGA_COMMAND_PORT 0x3D4
#define VGA_DATA_PORT    0x3D5

void framebuffer_set_cursor(uint8_t r, uint8_t c) {
    uint16_t position = r * FRAMEBUFFER_WIDTH + c; 

    out(VGA_COMMAND_PORT, 0x0E); // High Byte Cursor Location
    out(VGA_DATA_PORT, (uint8_t)((position >> 8) & 0xFF));

    // Kirim Low Byte
    out(VGA_COMMAND_PORT, 0x0F); // Low Byte Cursor Location
    out(VGA_DATA_PORT, (uint8_t)(position & 0xFF));
}


void framebuffer_write(uint8_t row, uint8_t col, char c, uint8_t fg, uint8_t bg) {
    uint16_t i =  2*(FRAMEBUFFER_WIDTH * row + col);
    FRAMEBUFFER_MEMORY_OFFSET[i] = c;
    FRAMEBUFFER_MEMORY_OFFSET[i+1] = ((bg & 0x0F) << 4) | (fg & 0x0F);
}

void framebuffer_clear(void) {
    int total_cell = FRAMEBUFFER_WIDTH * FRAMEBUFFER_HEIGHT;
    for (int i = 0; i < total_cell*2; i+=2) {
        FRAMEBUFFER_MEMORY_OFFSET[i]   = 0x00; 
        FRAMEBUFFER_MEMORY_OFFSET[i+1] = 0x00; 
    }
}
