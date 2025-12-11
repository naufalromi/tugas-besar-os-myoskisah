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
static uint8_t prev_cursor_row = 0;
static uint8_t prev_cursor_col = 0;

#define CHAR_WIDTH 8
#define CHAR_HEIGHT 8
#define TEXT_COLS (SCREEN_WIDTH / CHAR_WIDTH)
#define TEXT_ROWS (SCREEN_HEIGHT / CHAR_HEIGHT)

void draw_cursor() {
    volatile uint8_t *vga = (volatile uint8_t *)0xC00A0000;
    
    // Clear old cursor position (draw 8 black pixels)
    if (prev_cursor_row < TEXT_ROWS && prev_cursor_col < TEXT_COLS) {
        uint16_t old_x = prev_cursor_col * CHAR_WIDTH;
        uint16_t old_y = prev_cursor_row * CHAR_HEIGHT + CHAR_HEIGHT - 1;
        uint32_t offset = old_y * (SCREEN_WIDTH / 8) + (old_x / 8);
        
        // Write black to all planes (faster batched approach)
        for (uint8_t plane = 0; plane < 4; plane++) {
            __asm__ volatile(
                "movb $0x02, %%al\n"
                "movw $0x3C4, %%dx\n"
                "outb %%al, %%dx\n"
                "incw %%dx\n"
                "movb %0, %%al\n"
                "outb %%al, %%dx"
                : : "r"((uint8_t)(1 << plane)) : "al", "dx"
            );
            vga[offset] = 0x00;
        }
    }
    
    // Draw new cursor (8 white pixels)
    uint16_t x = cursor_col * CHAR_WIDTH;
    uint16_t y = cursor_row * CHAR_HEIGHT + CHAR_HEIGHT - 1;
    uint32_t offset = y * (SCREEN_WIDTH / 8) + (x / 8);
    
    // Write white to all planes
    for (uint8_t plane = 0; plane < 4; plane++) {
        __asm__ volatile(
            "movb $0x02, %%al\n"
            "movw $0x3C4, %%dx\n"
            "outb %%al, %%dx\n"
            "incw %%dx\n"
            "movb %0, %%al\n"
            "outb %%al, %%dx"
            : : "r"((uint8_t)(1 << plane)) : "al", "dx"
        );
        vga[offset] = 0xFF;
    }
    
    // Restore Map Mask to all planes
    __asm__ volatile(
        "movb $0x02, %%al\n"
        "movw $0x3C4, %%dx\n"
        "outb %%al, %%dx\n"
        "incw %%dx\n"
        "movb $0x0F, %%al\n"
        "outb %%al, %%dx"
        : : : "al", "dx"
    );
    
    // Update previous cursor position
    prev_cursor_row = cursor_row;
    prev_cursor_col = cursor_col;
}

void framebuffer_set_cursor(uint8_t r, uint8_t c) {
    if (r < TEXT_ROWS && c < TEXT_COLS) {
        cursor_row = r;
        cursor_col = c;
        draw_cursor();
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
        if (cursor_row >= TEXT_ROWS) {
            cursor_row = TEXT_ROWS - 1;
            // Don't move cursor awkwardly, just stay at last row
        }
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