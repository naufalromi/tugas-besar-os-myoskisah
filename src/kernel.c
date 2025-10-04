#include <stdint.h>
#include "header/cpu/gdt.h"
#include "header/kernel-entrypoint.h"
#include "header/text/framebuffer.h"

// void kernel_setup(void) {
//     uint32_t a;
//     uint32_t volatile b = 0x0000BABE;
//     __asm__("mov $0xCAFE0000, %0" : "=r"(a));
//     while (1) b += 1;
// }

void kernel_setup(void) {
    load_gdt(&_gdt_gdtr);
    framebuffer_clear();
    framebuffer_write(3, 7,  ' ', 0xC, 0);
    framebuffer_write(3, 8,  'H', 0xC, 0);
    framebuffer_write(3, 9,  'E', 0xE, 0);
    framebuffer_write(3, 10, 'L', 0xA, 0);
    framebuffer_write(3, 11, 'L', 0xB, 0);
    framebuffer_write(3, 12, 'O', 0x9, 0);
    framebuffer_write(3, 13, ' ', 0xD, 0);
    framebuffer_write(3, 14, 'W', 0xC, 0);
    framebuffer_write(3, 15, 'O', 0xE, 0);
    framebuffer_write(3, 16, 'R', 0xA, 0);
    framebuffer_write(3, 17, 'L', 0xB, 0);
    framebuffer_write(3, 18, 'D', 0x9, 0);
    framebuffer_write(3, 19, '!', 0xD, 0);
    framebuffer_set_cursor(3, 10);
    while (1);
}