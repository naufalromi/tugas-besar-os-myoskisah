#include "header/cpu/interrupt.h"
#include "header/cpu/portio.h"
#include "header/driver/keyboard.h"
#include "header/cpu/gdt.h"
#include "header/text/framebuffer.h"
#include "header/filesystem/ext2.h"
#include "header/scheduler/scheduler.h"
#include "header/stdlib/string.h"
#include "header/user/cursor.h"
#include "header/driver/cmos.h"
#include "header/text/kprintf.h"
#include "header/driver/vga.h"
#include "header/bad_apple_kernel.h"

struct TSSEntry _interrupt_tss_entry = {
    .ss0  = GDT_KERNEL_DATA_SEGMENT_SELECTOR,
};  

void set_tss_kernel_current_stack(void) {
    uint32_t stack_ptr;
    // Reading base stack frame instead esp
    __asm__ volatile ("mov %%ebp, %0": "=r"(stack_ptr) : /* <Empty> */);
    // Add 8 because 4 for ret address and other 4 is for stack_ptr variable
    _interrupt_tss_entry.esp0 = stack_ptr + 8; 
}

void io_wait(void) {
    out(0x80, 0);
}

void pic_ack(uint8_t irq) {
    if (irq >= 8) out(PIC2_COMMAND, PIC_ACK);
    out(PIC1_COMMAND, PIC_ACK);
}

void pic_remap(void) {
    // Starts the initialization sequence in cascade mode
    out(PIC1_COMMAND, ICW1_INIT | ICW1_ICW4); 
    io_wait();
    out(PIC2_COMMAND, ICW1_INIT | ICW1_ICW4);
    io_wait();
    out(PIC1_DATA, PIC1_OFFSET); // ICW2: Master PIC vector offset
    io_wait();
    out(PIC2_DATA, PIC2_OFFSET); // ICW2: Slave PIC vector offset
    io_wait();
    out(PIC1_DATA, 0b0100); // ICW3: tell Master PIC, slave PIC at IRQ2 (0000 0100)
    io_wait();
    out(PIC2_DATA, 0b0010); // ICW3: tell Slave PIC its cascade identity (0000 0010)
    io_wait();

    out(PIC1_DATA, ICW4_8086);
    io_wait();
    out(PIC2_DATA, ICW4_8086);
    io_wait();

    // Disable all interrupts
    out(PIC1_DATA, PIC_DISABLE_ALL_MASK);
    out(PIC2_DATA, PIC_DISABLE_ALL_MASK);
}

void activate_keyboard_interrupt(void) {
    out(PIC1_DATA, in(PIC1_DATA) & ~(1 << IRQ_KEYBOARD));
}

void activate_timer_interrupt(void) {
    __asm__ volatile("cli");
    // Setup how often PIT fire
    uint32_t pit_timer_counter_to_fire = PIT_TIMER_COUNTER;
    out(PIT_COMMAND_REGISTER_PIO, PIT_COMMAND_VALUE);
    out(PIT_CHANNEL_0_DATA_PIO, (uint8_t) (pit_timer_counter_to_fire & 0xFF));
    out(PIT_CHANNEL_0_DATA_PIO, (uint8_t) ((pit_timer_counter_to_fire >> 8) & 0xFF));

    // Activate the interrupt
    out(PIC1_DATA, in(PIC1_DATA) & ~(1 << IRQ_TIMER));
}

void syscall(struct InterruptFrame frame) {
    struct ProcessControlBlock *current = process_get_current_running_pcb_pointer();
    struct Context ctx = {
        .cpu = frame.cpu,
        .eip = frame.int_stack.eip,
        .cs  = frame.int_stack.cs,
        .eflags = frame.int_stack.eflags,
        .esp = frame.cpu.stack.esp, 
        .ss  = 0x20 | 0x3, 
        .page_directory_virtual_addr = paging_get_current_page_directory_addr()
    };
    scheduler_save_context_to_current_running_pcb(ctx);

    switch (frame.cpu.general.eax) {
        // read
        case 0:
            *((int32_t*) frame.cpu.general.ecx) = read(*(struct EXT2DriverRequest*) frame.cpu.general.ebx);
            break;
        // read directory
        case 1:
            *((int32_t*) frame.cpu.general.ecx) = read_directory((struct EXT2DriverRequest*) frame.cpu.general.ebx);
            break;
        // write
        case 2:
            *((int32_t*) frame.cpu.general.ecx) = write((struct EXT2DriverRequest*) frame.cpu.general.ebx);
            break;
        // delete
        case 3:
            *((int32_t*) frame.cpu.general.ecx) = delete(*(struct EXT2DriverRequest*) frame.cpu.general.ebx);
            break;
        // getc    
        case 4:
            get_keyboard_buffer((char*) frame.cpu.general.ebx);
            break;
        // putc
        case 5: {
            CursorPosition pos;
            pos.packed = (uint16_t) frame.cpu.general.edx;
            uint8_t fg = (uint8_t)(frame.cpu.general.ecx & 0xFF);
            uint8_t bg = (uint8_t)((frame.cpu.general.ecx >> 8) & 0xFF);
            framebuffer_write(pos.parts.row, pos.parts.col, (char)frame.cpu.general.ebx, fg, bg);
            screen_swap();
            break;
        }
        // set cursor
        case 6: {
            CursorPosition cursor_pos;
            cursor_pos.packed = (uint16_t) frame.cpu.general.edx;
            framebuffer_set_cursor(cursor_pos.parts.row, cursor_pos.parts.col);
            break;
        }
        // start keyboard
        case 7: 
            keyboard_state_activate();
            break;
        // bad apple
        case 8:
            kernel_bad_apple();
            break;
        // clear screen
        case 9:
            framebuffer_clear();
            break;
        // exit
        case 10:
            process_exit((int) frame.cpu.general.ebx);
            break;
        // exec
        case 11: {
            char *filename = (char *) frame.cpu.general.ebx;
            struct EXT2DriverRequest exec_request = {
                .name = filename,
                .name_len = strlen(filename),
                .parent_inode = frame.cpu.general.ecx, 
                .buf = (void*) 0,                       
                .buffer_size = 0x100000               
            };

            int32_t ret = process_create_user_process(exec_request);

            *((int32_t*) frame.cpu.general.edx) = ret;
            break;
        }
        // kill
        case 12: {
            uint32_t pid_to_kill = frame.cpu.general.ebx;
            
            bool success = process_destroy(pid_to_kill);
            
            *((int32_t*) frame.cpu.general.ecx) = success ? 0 : -1;

            break;
        }
        // ps
        case 13: {
            int32_t process_count = process_list_info(
                (struct ProcessMetadata*) frame.cpu.general.ebx,
                frame.cpu.general.ecx
            );

            *((int32_t*) frame.cpu.general.edx) = process_count;
            break;
        }
        // get current RTC time
        case 14:
            read_rtc((struct Time*) frame.cpu.general.ebx);
            break;
        // wait
        case 15: {
            uint32_t pid_to_wait = frame.cpu.general.ebx;
            process_wait(pid_to_wait);
            if (current->metadata.state != PROCESS_RUNNING) {
            scheduler_switch_to_next_process();
            }
            break;
        }
        case 16:
            *((int32_t*) frame.cpu.general.edx) = mv_kernel(
                (struct EXT2DriverRequest*) frame.cpu.general.ebx, 
                (struct EXT2DriverRequest*) frame.cpu.general.ecx
            );
            break;
    }
}


// Timer tick counter (1ms resolution at 1000Hz)
extern volatile uint32_t timer_ticks;

void main_interrupt_handler(struct InterruptFrame frame) {
    switch (frame.int_number) {
        case PAGE_FAULT:
            __asm__("hlt");
            break;
        case PIC1_OFFSET + IRQ_TIMER:
            timer_isr(frame);
            break;
        case PIC1_OFFSET + IRQ_KEYBOARD:
            keyboard_isr();
            break;
        case 0x30:
            syscall(frame);
            break;
        default:
            break;
    }
}
