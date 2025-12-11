#ifndef _VGA_H
#define _VGA_H

#include <stdint.h>

// Display dimensions for Mode 13h (modified to 640x480)
#define SCREEN_WIDTH 640
#define SCREEN_HEIGHT 480
#define SCREEN_SIZE (SCREEN_WIDTH * SCREEN_HEIGHT / 8)  // 16-color planar: 8 pixels per byte

// Color manipulation macros for RRRGGGBB format
#define RGB_TO_COLOR(_r, _g, _b) ((uint8_t)( \
    (((_r) & 0x7) << 5) |                    \
    (((_g) & 0x7) << 2) |                    \
    (((_b) & 0x3) << 0)))

#define EXTRACT_RED(_c)   (((_c) >> 5) & 0x7)
#define EXTRACT_GREEN(_c) (((_c) >> 2) & 0x7)
#define EXTRACT_BLUE(_c)  (((_c) >> 0) & 0x3)

// Legacy color macro for compatibility
#define COLOR(_r, _g, _b) RGB_TO_COLOR(_r, _g, _b)

#define COLOR_R(_index) EXTRACT_RED(_index)
#define COLOR_G(_index) EXTRACT_GREEN(_index)
#define COLOR_B(_index) EXTRACT_BLUE(_index)

#define CLAMP(_val, _min, _max) \
    (((_val) < (_min)) ? (_min) : (((_val) > (_max)) ? (_max) : (_val)))

#define ADJUST_COLOR(_base, _delta) __extension__({     \
        __typeof__(_base) _color = (_base);             \
        __typeof__(_delta) _adjust = (_delta);          \
        RGB_TO_COLOR(                                   \
            CLAMP(EXTRACT_RED(_color) + _adjust, 0, 7), \
            CLAMP(EXTRACT_GREEN(_color) + _adjust, 0, 7), \
            CLAMP(EXTRACT_BLUE(_color) + _adjust, 0, 3)  \
        );})

// Backward compatibility
#define COLOR_ADD(_index, _d) ADJUST_COLOR(_index, _d)

// Double buffer management
extern uint8_t _sbuffers[2][SCREEN_SIZE];
extern uint8_t _sback;

#define get_screen_buffer() (_sbuffers[_sback])

// For planar mode: write to specific planes
static inline void draw_pixel(uint8_t color, uint16_t x, uint16_t y) {
    if (x >= SCREEN_WIDTH || y >= SCREEN_HEIGHT) return;
    
    volatile uint8_t *vga = (volatile uint8_t *)0xC00A0000;
    uint32_t offset = y * (SCREEN_WIDTH / 8) + (x / 8);
    uint8_t bit = 0x80 >> (x & 7);
    
    // Ensure color is in valid 4-bit range
    color &= 0x0F;
    
    // Write to each plane based on color bits
    for (uint8_t plane = 0; plane < 4; plane++) {
        // Set Read Map Select to read from current plane (Graphics Controller 0x04)
        __asm__ volatile(
            "movb $0x04, %%al\n"
            "movw $0x3CE, %%dx\n"
            "outb %%al, %%dx\n"
            "incw %%dx\n"
            "movb %0, %%al\n"
            "outb %%al, %%dx"
            : : "r"(plane) : "al", "dx"
        );
        
        // Read current value from this plane
        uint8_t old = vga[offset];
        
        // Set Map Mask to write to current plane (Sequencer 0x02)
        __asm__ volatile(
            "movb $0x02, %%al\n"
            "movw $0x3C4, %%dx\n"
            "outb %%al, %%dx\n"
            "incw %%dx\n"
            "movb %0, %%al\n"
            "outb %%al, %%dx"
            : : "r"((uint8_t)(1 << plane)) : "al", "dx"
        );
        
        // Modify and write back
        if (color & (1 << plane)) {
            vga[offset] = old | bit;  // Set bit
        } else {
            vga[offset] = old & ~bit; // Clear bit
        }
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
}

#define read_pixel(_x, _y) \
    (get_screen_buffer()[(_y) * SCREEN_WIDTH + (_x)])

#define fill_rect(_color, _x, _y, _width, _height) do { \
        __typeof__(_x) _sx = (_x);                       \
        __typeof__(_y) _sy = (_y);                       \
        __typeof__(_width) _w = (_width);                \
        __typeof__(_y) _ey = _sy + (_height);            \
        __typeof__(_color) _fill = (_color);             \
        for (; _sy < _ey; _sy++) {                       \
            memset(&get_screen_buffer()[_sy * SCREEN_WIDTH + _sx], _fill, _w); \
        }                                                \
    } while (0)

// Legacy compatibility macros
#define screen_buffer() get_screen_buffer()
#define screen_set(_p, _x, _y) draw_pixel(_p, _x, _y)
#define screen_offset(_x, _y) read_pixel(_x, _y)
#define screen_fill(_c, _x, _y, _w, _h) fill_rect(_c, _x, _y, _w, _h)

// Public API functions
void screen_swap();
void screen_clear(uint8_t color);
void screen_init();

// Text rendering functions
void vga_putchar(char c, uint16_t x, uint16_t y, uint8_t color);
void vga_draw_string(const char *str, uint16_t x, uint16_t y, uint8_t color);

#endif