#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/text/framebuffer.h"
#include "header/stdlib/string.h"
#include "header/driver/vga.h"

// Text positioning state
static uint8_t cursor_row = 0;
static uint8_t cursor_col = 0;
static uint8_t saved_col[25];

#define CHAR_WIDTH 8
#define CHAR_HEIGHT 8
#define TEXT_COLS (SCREEN_WIDTH / CHAR_WIDTH)
#define TEXT_ROWS (SCREEN_HEIGHT / CHAR_HEIGHT)

void framebuffer_set_cursor(uint8_t r, uint8_t c) {
    if (r < TEXT_ROWS && c < TEXT_COLS) {
        cursor_row = r;
        cursor_col = c;
    }
}

void framebuffer_write(uint8_t row, uint8_t col, char c, uint8_t fg, uint8_t bg) {
    (void)bg; // Graphics mode doesn't use background color per character
    
    if (row < TEXT_ROWS && col < TEXT_COLS) {
        vga_putchar(c, col * CHAR_WIDTH, row * CHAR_HEIGHT, fg);
    }
}

void framebuffer_clear(void) {
    screen_clear(0);
    screen_swap();
    cursor_row = 0;
    cursor_col = 0;
}

void putc(char c, uint32_t color){
    switch (c) {
    case '\n':
        saved_col[cursor_row] = cursor_col;
        cursor_col = 0;
        cursor_row++;
        if (cursor_row >= TEXT_ROWS) cursor_row = TEXT_ROWS - 1;
        framebuffer_set_cursor(cursor_row, cursor_col);
        break;
    case '\t':
        for (int i = 0; i < 4 && cursor_col < TEXT_COLS; i++) {
            framebuffer_write(cursor_row, cursor_col++, ' ', color, 0);
        }
        framebuffer_set_cursor(cursor_row, cursor_col);
        break;
    case '\b':
        if (cursor_col != 0) {
            cursor_col--;
            framebuffer_write(cursor_row, cursor_col, ' ', color, 0);
        } else if (cursor_row > 0) {
            cursor_row--;
            cursor_col = saved_col[cursor_row];
            framebuffer_write(cursor_row, cursor_col, ' ', color, 0);
        }
        framebuffer_set_cursor(cursor_row, cursor_col);
        break;
    default:
        if (c != '\0') {
            framebuffer_write(cursor_row, cursor_col++, c, color, 0);
            if (cursor_col >= TEXT_COLS) {
                saved_col[cursor_row] = TEXT_COLS - 1;
                cursor_row++;
                cursor_col = 0;
                if (cursor_row >= TEXT_ROWS) cursor_row = TEXT_ROWS - 1;
            }
            framebuffer_set_cursor(cursor_row, cursor_col);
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
    screen_swap();
}

uint32_t get_row(){
    return cursor_row;
}

uint32_t get_col(){
    return cursor_col;
}