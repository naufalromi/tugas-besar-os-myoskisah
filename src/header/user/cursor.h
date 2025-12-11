#ifndef _CURSOR_H
#define _CURSOR_H

#include <stdint.h>

typedef union {
    struct {
        uint8_t col; 
        uint8_t row; 
    } parts;
    uint16_t packed;
} CursorPosition;

#endif