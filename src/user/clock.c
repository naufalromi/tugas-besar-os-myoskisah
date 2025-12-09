#include "header/user/sys-wrapper.h"
#include "header/stdlib/string.h" 

// Must match the struct in your Kernel's cmos.h
struct Time {
    uint32_t second;
    uint32_t minute;
    uint32_t hour;
    uint32_t day;
    uint32_t month;
    uint32_t year;
};

// Helper: Converts int to 2-digit string (e.g., 5 -> "05")
void int_to_str_padded(int n, char* buf) {
    if (n < 0) n = 0;
    if (n > 99) n = 99;

    buf[0] = (n / 10) + '0'; // Tens place
    buf[1] = (n % 10) + '0'; // Ones place
}

// Simple busy-wait since we don't have sleep() syscall yet
void delay(uint32_t count) {
    for (volatile uint32_t i = 0; i < count; i++);
}

int main(void) {
    struct Time t;
    char time_str[] = "00:00:00"; // Buffer for HH:MM:SS
    
    // Position: Row 24 (Bottom), Col 71 (Right side)
    // 80 columns total - 8 chars for time - 1 margin = 71
    uint8_t row = 24;
    uint8_t col = 71;

    while (1) {
        // 1. Syscall to read time (assuming syscall 11 is get_time)
        // Note: You need to cast to generic pointer if your wrapper expects void*
        // Or if you added a specific wrapper "get_time(&t)" use that.
        // Here I use the raw syscall for clarity:
        syscall(14, (uint32_t)&t, 0, 0);

        // 2. Convert UTC to WIB (UTC + 7)
        // Note: This simple math wraps the hour but doesn't fix the Date/Day if it crosses midnight.
        // For a simple clock project, this is usually acceptable.
        uint32_t hour_wib = (t.hour + 7) % 24;

        // 3. Format the string
        int_to_str_padded(hour_wib,   &time_str[0]); // HH
        int_to_str_padded(t.minute, &time_str[3]);   // MM
        int_to_str_padded(t.second, &time_str[6]);   // SS

        // 4. Print Statelessly
        // 0xE = Yellow color
        puts(time_str, 8, 0x0E, row, col);

        // 5. Wait a bit so we don't spam the CPU 
        // (Adjust this number based on your emulator speed)
        delay(5000000); 
    }

    return 0;
}