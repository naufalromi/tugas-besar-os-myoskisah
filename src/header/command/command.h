#ifndef _COMMAND_H
#define _COMMAND_H

#include <stdint.h>
#include <stdbool.h>
#include "../user-shell.h"
#include "../stdlib/string.h"

// parser argument
int get_next_token(char** ptr, char* token);

uint32_t resolve_path(char *path);

// Returns index of last slash, or -1 if none
int find_last_slash(char* str);

// Memisahkan "source destination" menjadi dua string pointer.
// PERHATIAN: Fungsi ini memodifikasi string asli dengan menyisipkan '\0'
void split_args(char *input, char **arg1, char **arg2);

void cd(char *argument);

void ls(char *argument);

void mkdir(char *argument);

void cat(char *argument);

void cp(char *argument);

void rm(char *argument);

void mv(char *argument);

void find(char *argument);

void grep(char *argument);

void bad_apple(char *argument);

#endif