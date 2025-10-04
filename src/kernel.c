#include <stdint.h>
#include "header/cpu/gdt.h"
#include "header/kernel-entrypoint.h"
#include "header/idt.h"
#include "header/interrupt.h"
#include "header/stdlib/string.h"
#include "header/cpu/portio.h"

void kernel_setup(void) {
    load_gdt(&_gdt_gdtr);
    pic_remap();
    initialize_idt();
    __asm__("int $0x4");
    while (1);
}