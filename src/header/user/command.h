#ifndef _COMMAND_H
#define _COMMAND_H

#include <stdint.h>
#include <stdbool.h>
#include "user-shell.h"
#include "../stdlib/string.h"

int get_next_token(char** ptr, char* token);

uint32_t resolve_path(char *path);

int find_last_slash(char* str);

void split_args(char *input, char **arg1, char **arg2);

void find_recursive(uint32_t start_inode, char *name_to_find, char *current_path);

void cd(char *argument);

void ls(char *argument);

void mkdir(char *argument);

void cat(char *argument);

void cp(char *argument);

void rm(char *argument);

int32_t exec(char* path);

void kill(char* pid_str);

void ps();

void mv(char *argument);

void find(char *argument);

void grep(char *argument);

void bad_apple(char *argument);

#endif