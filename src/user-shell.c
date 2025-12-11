#include <stdint.h>
#include "header/user-shell.h"
#include "header/command/command.h" 
#include "header/stdlib/string.h"

char cwd[256] = "/";
uint32_t current_inode = 2;

void syscall(uint32_t eax, uint32_t ebx, uint32_t ecx, uint32_t edx) {
    __asm__ volatile("mov %0, %%ebx" : /* <Empty> */ : "r"(ebx));
    __asm__ volatile("mov %0, %%ecx" : /* <Empty> */ : "r"(ecx));
    __asm__ volatile("mov %0, %%edx" : /* <Empty> */ : "r"(edx));
    __asm__ volatile("mov %0, %%eax" : /* <Empty> */ : "r"(eax));
    // Note : gcc usually use %eax as intermediate register,
    //        so it need to be the last one to mov
    __asm__ volatile("int $0x30");
}

void putc_user(char c, uint8_t color){
    syscall(5, (uint32_t) c, color, 0);
}

void puts_user(char* c, uint8_t color){
    syscall(6, (uint32_t) c, strlen(c), color);
}

char getc(){
    char buf;
    syscall(4, (uint32_t) &buf, 0, 0);
    return buf;
}

int is_command(char *input, char *cmd_str) {
    int len = strlen(cmd_str);
    if (memcmp(input, cmd_str, len) == 0) {
        if (input[len] == ' ' || input[len] == '\0') {
            return len;
        }
    }
    return 0;
}

void run_command(char command[]){
    int i = 0;

    while (command[i] == ' ') i++;
    
    if (command[i] == '\0') return;

    int cmd_len = 0;

    if ((cmd_len = is_command(&command[i], "cd"))) {
        i += cmd_len;
        while (command[i] == ' ') i++; // Only skip spaces, stop at \0
        cd(&command[i]);
    } 
    else if ((cmd_len = is_command(&command[i], "ls"))) {
        i += cmd_len;
        while (command[i] == ' ') i++;
        ls(&command[i]);
    } 
    else if ((cmd_len = is_command(&command[i], "mkdir"))) {
        i += cmd_len;
        while (command[i] == ' ') i++;
        mkdir(&command[i]);
    } 
    else if ((cmd_len = is_command(&command[i], "cat"))) {
        i += cmd_len;
        while (command[i] == ' ') i++;
        cat(&command[i]);
    } 
    else if ((cmd_len = is_command(&command[i], "cp"))) {
        i += cmd_len;
        while (command[i] == ' ') i++;
        cp(&command[i]);
    } 
    else if ((cmd_len = is_command(&command[i], "rm"))) {
        i += cmd_len;
        while (command[i] == ' ') i++;
        rm(&command[i]);
    } 
    else if ((cmd_len = is_command(&command[i], "echo"))) {
        i += cmd_len;
        while (command[i] == ' ') i++;
        puts_user(&command[i], WHITE);
        puts_user("\n", WHITE);
    } 
    else if ((cmd_len = is_command(&command[i], "clear"))) {
        syscall(9, 0, 0, 0);
    } 
    else if ((cmd_len = is_command(&command[i], "bad_apple"))) {
        i += cmd_len;
        while (command[i] == ' ') i++;
        bad_apple(&command[i]);
    } 
    else {
        puts_user("Unknown command: ", RED);
        puts_user(&command[i], RED);
        puts_user("\n", RED);
    }
} 

int main(void) {
    struct BlockBuffer      bl[2]   = {0};
    struct EXT2DriverRequest request = {
        .buf                   = &bl,
        .name                  = "shell",
        .parent_inode          = 2,
        .buffer_size           = BLOCK_SIZE * BLOCK_COUNT,
        .name_len = 5,
    };
    int32_t retcode;
    syscall(0, (uint32_t) &request, (uint32_t) &retcode, 0);

    char buf = '\0';
    syscall(7, 0, 0, 0);
    puts_user("MyOSKisah:", LIGHT_PURPLE);
    puts_user(cwd, LIGHT_PURPLE);
    puts_user("$ ", LIGHT_PURPLE);

    char command[MAX_COMMAND_SIZE];
    int command_size = 0;

    while (true) {
        buf = getc();

        // 1. Check for invalid input
        if (buf == 0) continue;

        // 2. Handle Backspace
        if (buf == '\b') {
            if (command_size > 0) {
                // Only backspace if there are characters to remove
                putc_user('\b', WHITE); 
                command_size--;
                command[command_size] = '\0'; // Clear the char from memory
            }
            // If command_size == 0, we do NOTHING (protects the prompt)
            continue; 
        }

        // 3. Handle Newline (Execute Command)
        if (buf == '\n') {
            putc_user('\n', WHITE); // Move screen to next line
            
            // Ensure string is null-terminated at the correct spot
            command[command_size] = '\0'; 
            
            run_command(command);

            // Reset buffer
            memset(command, 0, MAX_COMMAND_SIZE);
            command_size = 0;

            // Reprint Prompt
            puts_user("MyOSKisah:", LIGHT_PURPLE);
            puts_user(cwd, LIGHT_PURPLE);
            puts_user("$ ", LIGHT_PURPLE);
            continue;
        }

        // 4. Handle Normal Characters (Limit Check)
        // Only print and store if we have space left
        if (command_size < MAX_COMMAND_SIZE - 1) {
            putc_user(buf, WHITE);       // 1. Show it
            command[command_size] = buf; // 2. Store it
            command_size++;              // 3. Move index
        }
        // If command_size is full, we do nothing. 
        // The user types, but nothing appears on screen until they backspace.
    }
    return 0;
}
