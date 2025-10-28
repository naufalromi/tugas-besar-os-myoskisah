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

void kernel_setup(void) {
    load_gdt(&_gdt_gdtr);
    pic_remap();
    activate_keyboard_interrupt();
    initialize_idt();
    activate_keyboard_interrupt();
    framebuffer_clear();
    framebuffer_set_cursor(0, 0);
    __asm__("int $0x4");

    initialize_filesystem_ext2();
    kprintf("Kernel initialized!\n");

    struct EXT2DriverRequest wreq = {
        .buf = "abc",
        .name = "file1",
        .name_len = 5,
        .parent_inode = 1,
        .buffer_size = 4,
        .is_directory = false
    };

    int8_t wres = write(&wreq);
    kprintf("write() = %d\n", wres);

    char buf[16] = {0};
    struct EXT2DriverRequest rreq = {
        .buf = buf,
        .name = "file1",
        .name_len = 5,
        .parent_inode = 1,
        .buffer_size = sizeof(buf),
        .is_directory = false
    };

    int8_t rres = read(rreq);
    kprintf("read() = %d, content = '%s'\n", rres, buf);

    struct EXT2DriverRequest dreq = {
        .buf = buf,
        .name = "file1",
        .name_len = 5,
        .parent_inode = 1,
        .buffer_size = sizeof(buf),
        .is_directory = false
    };

    int8_t dres = delete(dreq);
    kprintf("delete() = %d", dres);

    // int row = 0, col = 0;
    // keyboard_state_activate();
    // while (true) {
    //     char c;
    //     get_keyboard_buffer(&c);
    //     if (c) {
    //         switch (c){
    //             case EXT_SCANCODE_UP:
    //                 if (row>=0 && row<FRAMEBUFFER_HEIGHT) --row;
    //                 break;
    //             case EXT_SCANCODE_DOWN:
    //                 if (row>=0 && row<FRAMEBUFFER_HEIGHT) ++row;
    //                 break;
    //             case EXT_SCANCODE_LEFT:
    //                 if (col>=0 && col<FRAMEBUFFER_WIDTH) --col;
    //                 break;
    //             case EXT_SCANCODE_RIGHT:
    //                 if (col>=0 && col<FRAMEBUFFER_WIDTH) ++col;
    //                 break;
    //             case '\n':
    //                 if (row>=0 && row<FRAMEBUFFER_HEIGHT-1){
    //                     ++row;
    //                     col = 0;
    //                 }
    //                 break;
    //             case '\b':
    //                 if (!(col == 0 && row ==0)){
    //                     framebuffer_write(row,col-1,0x00,0xF,0);
    //                     if (col==0){
    //                         --row;
    //                         for(int i=0;i<FRAMEBUFFER_WIDTH;i++){
    //                             uint16_t index =  2*(FRAMEBUFFER_WIDTH * row + i);
    //                             if (FRAMEBUFFER_MEMORY_OFFSET[index]==0x00){
    //                                 col = i+1;
    //                                 break;
    //                             }
    //                         }
    //                     }
    //                     else{
    //                         --col;
    //                     }
    //                 }
    //                 break;
    //             default:
    //                 framebuffer_write(row, col, c, 0xF, 0);
    //                 if (col >= FRAMEBUFFER_WIDTH) {
    //                     ++row;
    //                     col = 0;
    //                 } else {
    //                     ++col;
    //                 }
    //                 break;
                    
    //         }
    //        framebuffer_set_cursor(row, col);
    //     }
    // }
}