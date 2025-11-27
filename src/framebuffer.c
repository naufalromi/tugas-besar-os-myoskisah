#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/text/framebuffer.h"
#include "header/stdlib/string.h"
#include "header/cpu/portio.h"

#define VGA_COMMAND_PORT 0x3D4
#define VGA_DATA_PORT    0x3D5

uint8_t NEWLINE_POS = 0;
uint8_t COLUMN = 0;
uint8_t COL_TABLE[25];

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
    NEWLINE_POS = 0;
    COLUMN = 0;
}

void putc(char c, uint32_t color){
    switch (c) {
    case '\n':
        COL_TABLE[NEWLINE_POS] = COLUMN;
        COLUMN = 0;
        NEWLINE_POS++;
        framebuffer_set_cursor(NEWLINE_POS, COLUMN);
        framebuffer_write(NEWLINE_POS, COLUMN, '\0', color, 0);
        break;
    case '\t':
        framebuffer_write(NEWLINE_POS, COLUMN++, ' ', color, 0);
        framebuffer_write(NEWLINE_POS, COLUMN++, ' ', color, 0);
        framebuffer_write(NEWLINE_POS, COLUMN++, ' ', color, 0);
        framebuffer_write(NEWLINE_POS, COLUMN++, ' ', color, 0);
        framebuffer_set_cursor(NEWLINE_POS, COLUMN);
        framebuffer_write(NEWLINE_POS, COLUMN, '\0', color, 0);
        break;
    case '\b':
        if (COLUMN != 0) {
            framebuffer_set_cursor(NEWLINE_POS, (COLUMN--)-1);
            framebuffer_write(NEWLINE_POS, COLUMN, '\0', color, 0);
        } else {
            NEWLINE_POS--;
            framebuffer_set_cursor(NEWLINE_POS, COL_TABLE[NEWLINE_POS]);
            framebuffer_write(NEWLINE_POS, COL_TABLE[NEWLINE_POS], '\0', color, 0);
                COLUMN = COL_TABLE[NEWLINE_POS];
        }
        break;
    default:
        if (c != '\0') {
            framebuffer_write(NEWLINE_POS, COLUMN++, c, color, 0);
            framebuffer_write(NEWLINE_POS, COLUMN, '\0', color, 0);
            framebuffer_set_cursor(NEWLINE_POS,COLUMN);
            if(COLUMN > 80){
                COL_TABLE[NEWLINE_POS] = 79;
                NEWLINE_POS++;
                COLUMN = 0;
            }
        }
        break;
    }
}

void puts(char *str, uint32_t count, uint32_t color) {
    for (uint32_t i = 0; i < count; i++) {
        if (str[i] == '\0')
            break;
        putc(str[i], color);
    }
}

uint32_t get_row(){
    return NEWLINE_POS;
}

uint32_t get_col(){
    return COLUMN;
}