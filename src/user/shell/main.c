#include "header/filesystem/ext2.h"
#include "header/user/user-shell.h"
#include "header/user/command.h" 
#include "header/user/sys-wrapper.h"
#include "header/stdlib/string.h"

int cursor_row = 0;
int cursor_col = 0;

char cwd[256] = "/";
uint32_t current_inode = 2;

char history[MAX_HISTORY_SIZE][MAX_COMMAND_SIZE];
int history_count = 0;
int current_history_index = -1;

#define PATH_FILE "/path.cfg"
#define DEFAULT_PATH "/bin" 

char current_path_var[256];

void putc_user(char c, uint8_t color) {
    if (c == '\n') {
        cursor_row++;
        cursor_col = 0;
    } 
    else if (c == '\b') {
        if (cursor_col > 0) {
            cursor_col--;
            putc(' ', color, cursor_row, cursor_col);
            set_cursor(cursor_row, cursor_col);
        }
    } 
    else {
        putc(c, color, cursor_row, cursor_col);
        cursor_col++;
        if (cursor_col >= 80) { 
            cursor_col = 0;
            cursor_row++;
        }
        putc(' ', color, cursor_row, cursor_col);
        set_cursor(cursor_row, cursor_col);
    }

    // Basic Scrolling (Clear screen if we hit bottom)
    if (cursor_row >= 60) {  // 640x480 with 8x8 chars = 80x60 grid
        cursor_row = 0;
        cursor_col = 0;
        syscall(9, 0, 0, 0); 
    }
}

void puts_user(char *str, uint8_t color) {
    while (*str != '\0') {
        putc_user(*str, color);
        str++;
    }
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

void shell_prompt(void) {
    puts_user("MyOSKisah:", LIGHT_PURPLE);
    puts_user(cwd, LIGHT_PURPLE);
    puts_user("$", LIGHT_PURPLE);
    putc_user(' ', WHITE);
}

void save_path() {
    struct EXT2DriverRequest req = {
        .buf = current_path_var,
        .name = PATH_FILE,
        .name_len = strlen(PATH_FILE),
        .buffer_size = strlen(current_path_var),
    };
    int32_t ret = 0;
    syscall(3, (uint32_t)&req, 0, (uint32_t)&ret);
    syscall(2, (uint32_t)&req, 0, (uint32_t)&ret);
}

int32_t path_exec(char *path) {
    int32_t retcode;
    uint32_t target_parent_inode = current_inode;
    char* filename_to_exec = path;
    
    int last_slash_idx = find_last_slash(path);
    
    if (last_slash_idx != -1) {
        path[last_slash_idx] = '\0';
        char* dir_path = path;
        
        if (last_slash_idx == 0) {
            target_parent_inode = 2;
        } else {
            target_parent_inode = resolve_path(dir_path);
        }

        filename_to_exec = path + last_slash_idx + 1;
        
        if (target_parent_inode == 0) {
            path[last_slash_idx] = '/'; 
            return -1;
        }
    }

    syscall(11, (uint32_t) filename_to_exec, target_parent_inode, (uint32_t) &retcode);

    if (last_slash_idx != -1) {
        path[last_slash_idx] = '/';
    }

    return retcode;
}

void load_path() {
    struct EXT2DriverRequest req = {
        .buf = current_path_var,
        .name = PATH_FILE,
        .name_len = strlen(PATH_FILE),
        .buffer_size = 256,
    };
    
    int32_t ret = 0;
    syscall(0, (uint32_t)&req, 0, (uint32_t)&ret);

    if (ret != 0) {
        memcpy(current_path_var, DEFAULT_PATH, strlen(DEFAULT_PATH));
        current_path_var[strlen(DEFAULT_PATH)] = '\0';
        save_path();
    }
}

void run_command(char command[], int *check_invalid){
    int i = 0;
    while (command[i] == ' ') i++;
    if (command[i] == '\0') return;

    int cmd_len = 0;

    if ((cmd_len = is_command(&command[i], "cd"))) {
        i += cmd_len;
        while (command[i] == ' ') i++;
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
    else if ((cmd_len = is_command(&command[i], "mv"))) {
        i += cmd_len;
        while (command[i] == ' ') i++;
        mv(&command[i]);
    }
    else if ((cmd_len = is_command(&command[i], "find"))) {
        i += cmd_len;
        while (command[i] == ' ') i++;
        find(&command[i]);
    }
    else if ((cmd_len = is_command(&command[i], "grep"))) {
        i += cmd_len;
        while (command[i] == ' ') i++;
        grep(&command[i]);
    }
    else if ((cmd_len = is_command(&command[i], "echo"))) {
        i += cmd_len;
        while (command[i] == ' ') i++;
        puts_user(&command[i], WHITE);
        puts_user("\n", WHITE);
    } 
    else if ((cmd_len = is_command(&command[i], "clear"))) {
        syscall(9, 0, 0, 0); 
        cursor_row = 0;      
        cursor_col = 0;
        set_cursor(0, 0); 
    } 
    else if ((cmd_len = is_command(&command[i], "exit"))) {
        syscall(10, 0, 0, 0);
    }
    else if ((cmd_len = is_command(&command[i], "exec"))) {
        i += cmd_len;
        while (command[i] == ' ') i++;
        int32_t child_pid = exec(&command[i]);

        if (child_pid > 0) {
            syscall(15, child_pid, 0, 0);
            syscall(9, 0, 0, 0); 
            cursor_row = 0;      
            cursor_col = 0;
            set_cursor(0, 0);
        }
    }
    else if ((cmd_len = is_command(&command[i], "kill"))) {
        i += cmd_len;
        while (command[i] == ' ') i++;
        kill(&command[i]);
    }
    else if ((cmd_len = is_command(&command[i], "ps"))) {
        ps();
    }
    else if ((cmd_len = is_command(&command[i], "clock"))) {
        exec("/clock");
    }
    else if ((cmd_len = is_command(&command[i], "snake"))) {
        int32_t child_pid = exec("/snake");

        if (child_pid > 0) {
            syscall(15, child_pid, 0, 0);
            syscall(9, 0, 0, 0);
            cursor_row = 0;
            cursor_col = 0;
            set_cursor(0, 0);
        }
    }
    else if ((cmd_len = is_command(&command[i], "bad_apple"))) {
        i += cmd_len;
        while (command[i] == ' ') i++;
        bad_apple(&command[i]);
    }
    else if ((cmd_len = is_command(&command[i], "export"))) {
        i += cmd_len; while (command[i] == ' ') i++;
        if (memcmp(&command[i], "path=", 5) == 0) {
            char* new_path = &command[i] + 5;
            if (strlen(new_path) < 256) {
                memset(current_path_var, 0, 256);
                strcpy(current_path_var, new_path);
                save_path();
                puts_user("Environment variable saved.\n", GREEN);
            } else {
                puts_user("Error: path too long.\n", RED);
            }
        } else {
            puts_user("Usage: export path=/dir1;/dir2\n", RED);
        }
    }
    else {
        int32_t pid = -1;
        bool is_absolute_or_relative = false;
        for (int k = 0; command[i + k] != '\0'; k++) {
            if (command[i + k] == '/') {
                is_absolute_or_relative = true;
                break;
            }
        }

        if (is_absolute_or_relative) {
            pid = path_exec(&command[i]);
        } 
        else {
            char full_path[128];
            int var_idx = 0;
            int path_start = 0;
            while (true) {
                char c = current_path_var[var_idx];
                if (c == ';' || c == '\0') {
                    int dir_len = var_idx - path_start;
                    if (dir_len > 0 && dir_len < 64) {
                        memcpy(full_path, &current_path_var[path_start], dir_len);
                        full_path[dir_len] = '/';
                        strcpy(&full_path[dir_len + 1], &command[i]);
                        pid = path_exec(full_path);
                        if (pid > 0) break;
                    }
                    if (c == '\0') break;
                    path_start = var_idx + 1;
                }
                var_idx++;
            }
        }
        if (pid > 0) {
            syscall(15, pid, 0, 0);
            syscall(9, 0, 0, 0); 
            cursor_row = 0;      
            cursor_col = 0;
            set_cursor(0, 0);
        } 
        else {
            puts_user("Unknown command: ", RED);
            puts_user(&command[i], RED);
            puts_user("\n", RED);
            *check_invalid = 1;
        }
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

    syscall(7, 0, 0, 0); 
    syscall(9, 0, 0, 0);

    load_path();

    char buf = '\0';

    char command[MAX_COMMAND_SIZE];
    int command_size = 0;
    int cursor_pos = 0;

    // TAB autocomplete state
    char* commands[] = {
        "cd", "ls", "mkdir", "cat", "cp", "rm", 
        "mv","find","grep","echo", "clear", "exit", "exec", "kill", "ps", "clock", "snake", "bad_apple"
    };
    int num_commands = 18;
    
    // Sublist of matching commands/files for current TAB session
    char* matching_commands[20];
    int matching_count = 0;
    int current_match_index = 0;
    int tab_active = 0;  // 1 if we have an active autocomplete sublist, 0 otherwise
    
    // For directory/file autocomplete
    char matching_files[20][256];
    int matching_files_count = 0;

    shell_prompt();

    while (true) {
        buf = getc();
        if (buf == 0) continue;
        if (buf == '\t') {
            // Extract current prefix (everything typed so far)
            char current_prefix[256];
            int prefix_len = cursor_pos;
            if (prefix_len > 255) prefix_len = 255;
            strncpy(current_prefix, command, prefix_len);
            current_prefix[prefix_len] = '\0';
            
            // Check if we're at command position (only first word, no spaces before)
            int has_space = 0;
            int last_space_pos = 0;
            for (int i = 0; i < prefix_len; i++) {
                if (current_prefix[i] == ' ') {
                    has_space = 1;
                    last_space_pos = i + 1;
                }
            }
            
            if (!has_space && prefix_len > 0) {
                // First TAB press: build sublist of matching commands
                if (!tab_active) {
                    matching_count = 0;
                    current_match_index = 0;
                    
                    // Find all commands starting with current prefix
                    for (int i = 0; i < num_commands && matching_count < 20; i++) {
                        if (memcmp(commands[i], current_prefix, prefix_len) == 0) {
                            matching_commands[matching_count] = commands[i];
                            matching_count++;
                        }
                    }
                    
                    if (matching_count == 0) {
                        // No matches found
                        continue;
                    }
                    
                    tab_active = 1;
                } else {
                    // Subsequent TAB press: cycle to next match in sublist
                    current_match_index = (current_match_index + 1) % matching_count;
                }
                
                // Apply the current match
                char* matched_command = matching_commands[current_match_index];
                
                // Clear the current display by backspacing
                for (int i = 0; i < cursor_pos; i++) {
                    putc_user('\b', WHITE);
                }
                
                // Update command buffer with the matched command
                strncpy(command, matched_command, MAX_COMMAND_SIZE - 1);
                command_size = strlen(matched_command);
                cursor_pos = command_size;
                
                // Display the completed command
                for (int i = 0; i < command_size; i++) {
                    putc_user(command[i], WHITE);
                }
            } else if (has_space && prefix_len > last_space_pos) {
                // Extract the argument part (after the space)
                char arg_prefix[256];
                int arg_len = prefix_len - last_space_pos;
                strncpy(arg_prefix, &current_prefix[last_space_pos], arg_len);
                arg_prefix[arg_len] = '\0';
                
                // First TAB press: build sublist of matching files
                if (!tab_active) {
                    matching_files_count = 0;
                    current_match_index = 0;
                    
                    // Read directory contents
                    uint8_t buffer[0x800];
                    struct EXT2DriverRequest req = {
                        .buf = buffer,
                        .parent_inode = current_inode,
                        .name = ".",
                        .name_len = 1,
                        .buffer_size = sizeof(buffer)
                    };
                    
                    int ret;
                    syscall(1, (uint32_t)&req, (uint32_t)&ret, 0);
                    
                    if (ret == 0) {
                        // Successfully read directory, now find matching entries
                        struct EXT2DirectoryEntry *entry = (struct EXT2DirectoryEntry *) buffer;
                        uint32_t offset = 0;
                        
                        while (offset < req.buffer_size && entry->inode != 0 && matching_files_count < 20) {
                            char file_name[256];
                            memcpy(file_name, (char*)((uint8_t *)entry + sizeof(struct EXT2DirectoryEntry)), entry->name_len);
                            file_name[entry->name_len] = '\0';
                            
                            // Check if filename starts with arg_prefix
                            if (memcmp(file_name, arg_prefix, arg_len) == 0) {
                                strncpy(matching_files[matching_files_count], file_name, 255);
                                matching_files_count++;
                            }
                            
                            offset += entry->rec_len;
                            entry = (struct EXT2DirectoryEntry *) ((uint8_t *)entry + entry->rec_len);
                        }
                    }
                    
                    if (matching_files_count == 0) {
                        // No matches found
                        continue;
                    }
                    
                    tab_active = 1;
                } else {
                    // Subsequent TAB press: cycle to next match
                    current_match_index = (current_match_index + 1) % matching_files_count;
                }
                
                // Apply the current file match
                char* matched_file = matching_files[current_match_index];
                
                // Clear the argument part by backspacing
                for (int i = 0; i < arg_len; i++) {
                    putc_user('\b', WHITE);
                }
                
                // Update command buffer - replace argument with matched file
                int new_size = last_space_pos + strlen(matched_file);
                if (new_size < MAX_COMMAND_SIZE) {
                    strncpy(&command[last_space_pos], matched_file, MAX_COMMAND_SIZE - last_space_pos - 1);
                    command_size = new_size;
                    cursor_pos = command_size;
                    
                    // Display the matched file
                    for (int i = 0; i < strlen(matched_file); i++) {
                        putc_user(matched_file[i], WHITE);
                    }
                }
            }
            continue;
        }
        
        // Reset tab session on any non-TAB key
        tab_active = 0;

        // 2. Handle Arrow Keys (visual cursor movement, not command buffer)
        if (buf == 0x4B) {  // LEFT arrow
            if (cursor_pos > 0) {
                cursor_pos--;
                cursor_col--;
                if (cursor_col < 0) {
                    cursor_col = 79;
                    cursor_row--;
                }
                set_cursor(cursor_row, cursor_col);
            }
            continue;
        }
        if (buf == 0x4D) {  // RIGHT arrow
            if (cursor_pos < command_size) {
                cursor_col++;
                if (cursor_col >= 80) {
                    cursor_col = 0;
                    cursor_row++;
                }
                set_cursor(cursor_row, cursor_col);
                cursor_pos++;
            }
            continue;
        }
        if (buf == 0x48) { // UP arrow
            if (current_history_index <history_count-1){
                current_history_index++;
                // Clear current command from screen
                while (command_size > 0) {
                    putc_user('\b', WHITE);
                    putc_user(' ', WHITE);
                    putc_user('\b', WHITE);
                    command_size--;
                }
                // Load history command
                strncpy(command, history[history_count - 1 - current_history_index], MAX_COMMAND_SIZE - 1);
                command_size = strlen(command);
                cursor_pos = command_size;
                // Print the command
                for (int i = 0; i < command_size; i++) {
                    putc_user(command[i], WHITE);
                }
            }
            continue;
        }
        if (buf == 0x50) {      // DOWN arrow
            if (current_history_index >= 0){
                current_history_index--;
                // Clear current command from screen
                while (command_size > 0) {
                    putc_user('\b', WHITE);
                    putc_user(' ', WHITE);
                    putc_user('\b', WHITE);
                    command_size--;
                }
                if (current_history_index == -1){
                    // Empty command
                    memset(command, 0, MAX_COMMAND_SIZE);
                    command_size = 0;
                    cursor_pos = 0;
                } else {
                    // Load history command
                    strncpy(command, history[history_count - 1 - current_history_index], MAX_COMMAND_SIZE - 1);
                    command_size = strlen(command);
                    cursor_pos = command_size;
                }
                // Print the command
                for (int i = 0; i < command_size; i++) {
                    putc_user(command[i], WHITE);
                }
            }
            continue;
            }

        // 3. Handle Backspace
        if (buf == '\b') {
            if (cursor_pos > 0) {
                cursor_pos--;
                // Shift characters left to fill the gap
                for (int i = cursor_pos; i < command_size - 1; i++) {
                    command[i] = command[i + 1];
                }
                command_size--;
                command[command_size] = '\0';
                
                // Visual: backspace and redraw from cursor to end
                putc_user('\b', WHITE);
                // Redraw remaining characters
                for (int i = cursor_pos; i < command_size; i++) {
                    putc_user(command[i], WHITE);
                }
                // Overwrite the last character with space and move cursor back
                putc_user(' ', WHITE);
                // Move cursor back to original position
                int chars_after = command_size - cursor_pos + 1;
                for (int i = 0; i < chars_after; i++) {
                    cursor_col--;
                    if (cursor_col < 0) {
                        cursor_col = 79;
                        cursor_row--;
                    }
                }
                set_cursor(cursor_row, cursor_col);
            }
            continue; 
        }

        // 4. Handle Newline (Execute Command)
        if (buf == '\n') {
            putc_user('\n', WHITE); 
            command[command_size] = '\0'; 
            int check_invalid = 0;
            run_command(command,&check_invalid);
            if(command_size>0 && check_invalid == 0){
                if(history_count < MAX_HISTORY_SIZE){
                    strncpy(history[history_count], command, MAX_COMMAND_SIZE - 1);
                    history_count++;
                } else {
                    for(int h=1; h<MAX_HISTORY_SIZE; h++){
                        strncpy(history[h-1], history[h], MAX_COMMAND_SIZE - 1);
                    }
                    strncpy(history[MAX_HISTORY_SIZE-1], command, MAX_COMMAND_SIZE - 1);
                }
                current_history_index = -1;
            }
            memset(command, 0, MAX_COMMAND_SIZE);
            command_size = 0;
            cursor_pos = 0;
            shell_prompt();
            continue;
        }

        // 5. Handle Normal Characters
        if (command_size < MAX_COMMAND_SIZE - 1) {
            // Shift characters right to make room
            for (int i = command_size; i > cursor_pos; i--) {
                command[i] = command[i - 1];
            }
            command[cursor_pos] = buf;
            command_size++;
            
            // Redraw from cursor position to end
            for (int i = cursor_pos; i < command_size; i++) {
                putc_user(command[i], WHITE);
            }
            
            // Move cursor back to position after inserted character
            int chars_after = command_size - cursor_pos - 1;
            for (int i = 0; i < chars_after; i++) {
                cursor_col--;
                if (cursor_col < 0) {
                    cursor_col = 79;
                    cursor_row--;
                }
            }
            set_cursor(cursor_row, cursor_col);
            cursor_pos++;
        }
    }
    return 0;
}
