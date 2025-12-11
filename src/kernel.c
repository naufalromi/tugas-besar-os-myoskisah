#include <stdint.h>
#include "stdbool.h"
#include "header/cpu/gdt.h"
#include "header/kernel-entrypoint.h"
#include "header/idt.h"
#include "header/cpu/interrupt.h"
#include "header/stdlib/string.h"
#include "header/cpu/portio.h"
#include "header/text/framebuffer.h"
#include "header/driver/keyboard.h"
#include "header/driver/disk.h"
#include "header/filesystem/ext2.h"
#include "header/text/kprintf.h"
#include "header/memory/paging.h"
#include "header/memory/test_paging.h"
#include "header/process/process.h"
#include "header/driver/vga.h"

void kernel_setup(void) {
    load_gdt(&_gdt_gdtr);
    pic_remap();
    initialize_idt();
    activate_keyboard_interrupt();

    screen_init();
    framebuffer_clear();
    framebuffer_set_cursor(0, 0);

    initialize_filesystem_ext2();
    gdt_install_tss();
    set_tss_register();

    // Allocate first 4 MiB virtual memory
    paging_allocate_user_page_frame(&_paging_kernel_page_directory, (uint8_t*) 0);
    
    // Allocate additional memory for kernel data (16 MiB total)
    for (uint32_t i = 1; i < 8; i++) {
        paging_allocate_user_page_frame(&_paging_kernel_page_directory, (uint8_t*)(i * 0x400000));
    }

    // Write shell into memory
    struct EXT2DriverRequest request = {
        .buf                   = (uint8_t*) 0,
        .name                  = "shell",
        .parent_inode          = 2,
        .buffer_size           = 0x100000,
        .name_len              = 5,
    };
    int8_t read1 = read(request);
    (void) read1;

    // Set TSS.esp0 for interprivilege interrupt
    set_tss_kernel_current_stack();

    // Create & execute process 0
    process_create_user_process(request);
    paging_use_page_directory(_process_list[0].context.page_directory_virtual_addr);
    kernel_execute_user_program((void*) 0x0);

    while (true);
}