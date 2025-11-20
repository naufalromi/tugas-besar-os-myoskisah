#ifndef _SHELL_H
#define _SHELL_H

#include <stdint.h>
#include "header/filesystem/ext2.h"

#define BLOCK_COUNT 16

#define MAX_COMMAND_SIZE 256

#define BLACK 0x00
#define DARK_BLUE 0x01
#define DARK_GREEN 0x2
#define DARK_AQUA 0x3
#define DARK_RED 0x4
#define DARK_PURPLE 0x5
#define GOLD 0x6
#define GRAY 0x7
#define DARK_GRAY 0x8
#define BLUE 0x09
#define GREEN 0x0A
#define AQUA 0x0B
#define RED 0x0C
#define LIGHT_PURPLE 0x0D
#define YELLOW 0x0E
#define WHITE 0x0F 

extern char cwd[256];
extern uint32_t current_inode;

void syscall(uint32_t eax, uint32_t ebx, uint32_t ecx, uint32_t edx);

void putc_user(char c, uint8_t color);

void puts_user(char* c, uint8_t color);

char getc();

void run_command(char command[]);

int main(void);

#endif