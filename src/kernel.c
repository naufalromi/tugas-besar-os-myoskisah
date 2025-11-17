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

    char readbuf[BLOCK_SIZE];
    memset(&readbuf, 0, sizeof(readbuf));
    struct EXT2DriverRequest folder = {
        .buf = readbuf,
        .name = "folder",
        .name_len = 6,
        .parent_inode = 1,
        .buffer_size = sizeof(readbuf),
        .is_directory = true
    };

    char writebuf[100];
    memset(&writebuf, 'A', sizeof(writebuf));
    struct EXT2DriverRequest file = {
        .buf = writebuf,
        .name = "file",
        .name_len = 4,
        .parent_inode = 2,
        .buffer_size = sizeof(writebuf),
        .is_directory = false
    };

    int8_t writefolder1 = write(&folder);
    int8_t writefolder2 = write(&folder);
    int8_t readfolder1 = read_directory(&folder);
    int8_t writefile1 = write(&file);
    int8_t readfile = read(file);
    int8_t writefile2 = write(&file);
    int8_t delfolder1 = delete(folder);
    int8_t delfile = delete(file);
    int8_t delfolder2 = delete(folder);
    int8_t writefolder3 = write(&folder);

    kprintf("%d %d %d %d %d %d %d %d %d %d\n", writefolder1, writefolder2, readfolder1, writefile1, readfile, writefile2, delfolder1, delfile, delfolder2, writefolder3);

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