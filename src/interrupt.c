#include "header/cpu/interrupt.h"
#include "header/cpu/portio.h"
#include "header/driver/keyboard.h"
#include "header/cpu/gdt.h"
#include "header/text/framebuffer.h"
#include "header/filesystem/ext2.h"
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
    // Setup PIT to fire at 1000Hz (1ms intervals)
    uint32_t divisor = 1193182 / 1000;  // PIT frequency / desired frequency
    out(0x43, 0x36);  // Command: channel 0, lo/hi byte, rate generator
    out(0x40, (uint8_t)(divisor & 0xFF));
    out(0x40, (uint8_t)((divisor >> 8) & 0xFF));
    
    // Activate the timer interrupt
    out(PIC1_DATA, in(PIC1_DATA) & ~(1 << IRQ_TIMER));
    __asm__ volatile("sti");
}

void syscall(struct InterruptFrame frame) {
    switch (frame.cpu.general.eax) {
        // read
        case 0:
            *((int8_t*) frame.cpu.general.ecx) = read(*(struct EXT2DriverRequest*) frame.cpu.general.ebx);
            break;
        // read directory
        case 1:
            *((int8_t*) frame.cpu.general.ecx) = read_directory((struct EXT2DriverRequest*) frame.cpu.general.ebx);
            break;
        // write
        case 2:
            *((int8_t*) frame.cpu.general.ecx) = write((struct EXT2DriverRequest*) frame.cpu.general.ebx);
            break;
        // delete
        case 3:
            *((int8_t*) frame.cpu.general.ecx) = delete(*(struct EXT2DriverRequest*) frame.cpu.general.ebx);
            break;
        // getc    
        case 4:
            get_keyboard_buffer((char*) frame.cpu.general.ebx);
            break;
        // putc
        case 5:
            putc((char) frame.cpu.general.ebx, frame.cpu.general.ecx);
            screen_swap();
            break;
        // puts
        case 6:
            puts(
                (char*) frame.cpu.general.ebx, 
                frame.cpu.general.ecx, 
                frame.cpu.general.edx
            );
            break;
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
    }
}


// Timer tick counter (1ms resolution at 1000Hz)
extern volatile uint32_t timer_ticks;

void main_interrupt_handler(struct InterruptFrame frame) {
    switch (frame.int_number) {
        case PAGE_FAULT:
            kprintf("Page fault handler reached\n");
            kprintf("Error code: %d\n", frame.int_stack.error_code);
            __asm__("hlt");
            break;
        case PIC1_OFFSET + IRQ_TIMER:
            timer_ticks++;
            pic_ack(IRQ_TIMER);
            break;
        case PIC1_OFFSET + IRQ_KEYBOARD:
            keyboard_isr();
            break;
        case 0x30:
            syscall(frame);
            break;
        default:
            kprintf("Interrupt number: %d\n", frame.int_number);
            break;
    }
}