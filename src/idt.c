#include "header/idt.h"
#include "header/cpu/gdt.h"

struct interrupt_descriptor_table interrupt_descriptor_table;
struct IDTR _idt_idtr;

void initialize_idt(void) {
    _idt_idtr.size = (sizeof(struct IDTGate) * IDT_MAX_ENTRY_COUNT) - 1;
    _idt_idtr.address  = (uint32_t) &interrupt_descriptor_table;

    for (uint8_t i = 0; i < ISR_STUB_TABLE_LIMIT; i++){
        if (i == 0x30) {
            set_interrupt_gate(i, isr_stub_table[i], GDT_KERNEL_CODE_SEGMENT_SELECTOR, 0x3);
        } else {
            set_interrupt_gate(i, isr_stub_table[i], GDT_KERNEL_CODE_SEGMENT_SELECTOR, 0);
        }
    }

    __asm__ volatile("lidt %0" : : "m"(_idt_idtr));
    __asm__ volatile("sti");
}

void set_interrupt_gate(
    uint8_t  int_vector, 
    void     *handler_address, 
    uint16_t gdt_seg_selector, 
    uint8_t  privilege
) {
    struct IDTGate *idt_int_gate = &interrupt_descriptor_table.table[int_vector];
    uint32_t base = (uint32_t) handler_address;
    idt_int_gate->offset_low = base & 0xFFFF;
    idt_int_gate->offset_high = (base >> 16) & 0xFFFF;
    idt_int_gate->segment = gdt_seg_selector;
    idt_int_gate->always_zero = 0;
    idt_int_gate->DPL = privilege;
    idt_int_gate->P = 1;
    idt_int_gate->S = 0;
    idt_int_gate->gate_type = 0xE;
}