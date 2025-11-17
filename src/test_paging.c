#include "header/memory/test_paging.h"

static void read_memory(uint32_t addr) {
    volatile uint32_t *ptr = (uint32_t *)addr;
    uint32_t value = *ptr;

    kprintf("[READ ] Addr=%x  Value=%x\n", addr, value);
}

static void write_memory(uint32_t addr, uint32_t value) {
    volatile uint32_t *ptr = (uint32_t *)addr;

    kprintf("[WRITE] Addr=%x  Value=%x\n", addr, value);
    *ptr = value;
}

static void check_cr3() {
    uint32_t cr3;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(cr3));
    kprintf("[CR3  ] = %x\n", cr3);
}

static void check_cr0() {
    uint32_t cr0;
    __asm__ volatile ("mov %%cr0, %0" : "=r"(cr0));
    kprintf("[CR0  ] = %x\n", cr0);
}

static void check_cr4() {
    uint32_t cr4;
    __asm__ volatile ("mov %%cr4, %0" : "=r"(cr4));
    kprintf("[CR4  ] = %x\n", cr4);
}

void test_paging() {
    kprintf("\n=== Paging Debug Start ===\n");

    // Print registers involved in paging
    check_cr0();
    check_cr3();
    check_cr4();

    // Test read/write in kernel higher-half
    kprintf("\nTesting kernel virtual memory:\n");
    read_memory(0xC0000000);                   // should work (kernel base)
    write_memory(0xC0001000, 0xDEADBEEF);      // should NOT triple fault if mapped

    // // Test identity map (should fault after you remove the mapping)
    // kprintf("\nTesting identity-mapped area:\n");
    // read_memory(0x00000000);                   // should fault if unmapped

    // // Check some random addresses
    // kprintf("\nTesting random addresses:\n");
    // read_memory(0xDEADBEEF);                   // likely unmapped
    // read_memory(0x00100000);                   // GRUB-loaded kernel region

    kprintf("\n=== Paging Debug End ===\n\n");
}