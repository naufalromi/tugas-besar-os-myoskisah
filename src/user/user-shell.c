#include "header/filesystem/ext2.h"
#include "header/user/user-shell.h"
#include "header/user/command.h" 
#include "header/user/sys-wrapper.h"
#include "header/stdlib/string.h"

int cursor_row = 0;
int cursor_col = 0;

char cwd[256] = "/";
uint32_t current_inode = 2;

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
        // Print character using the stateless system call
        putc(c, color, cursor_row, cursor_col);
        
        // Advance cursor
        cursor_col++;
        if (cursor_col >= 80) { // Line wrap
            cursor_col = 0;
            cursor_row++;
        }
        putc(' ', color, cursor_row, cursor_col);
        set_cursor(cursor_row, cursor_col);
    }

    // Basic Scrolling (Clear screen if we hit bottom)
    if (cursor_row >= 25) {
        cursor_row = 0;
        cursor_col = 0;
        syscall(9, 0, 0, 0); // Clear Screen
    }
}

void puts_user(char *str, uint8_t color) {
    while (*str != '\0') {
        putc_user(*str, color);
        str++;
    }
}

// --- COMMAND HANDLING ---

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

void run_command(char command[]){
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
        exec("bin/clock");
    }
    else if ((cmd_len = is_command(&command[i], "export"))) {
        i += cmd_len; while (command[i] == ' ') i++;
        if (memcmp(&command[i], "PATH=", 5) == 0) {
            char* new_path = &command[i] + 5;
            if (strlen(new_path) < 256) {
                memset(current_path_var, 0, 256);
                strcpy(current_path_var, new_path);
                save_path();
                puts_user("Environment variable saved.\n", GREEN);
            } else {
                puts_user("Error: Path too long.\n", RED);
            }
        } else {
            puts_user("Usage: export PATH=/dir1;/dir2\n", RED);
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

    // Initialize Keyboard
    syscall(7, 0, 0, 0); 
    // Clear screen to ensure 0,0 alignment at startup
    syscall(9, 0, 0, 0);
    // Load path
    load_path();

    char buf = '\0';

    char command[MAX_COMMAND_SIZE];
    int command_size = 0;

    shell_prompt();

    while (true) {
        buf = getc();

        // 1. Check for invalid input
        if (buf == 0) continue;

        // 2. Handle Backspace
        if (buf == '\b') {
            if (command_size > 0) {
                putc_user('\b', WHITE); 
                command_size--;
                command[command_size] = '\0'; 
            }
            continue; 
        }

        // 3. Handle Newline (Execute Command)
        if (buf == '\n') {
            putc_user('\n', WHITE); 
            command[command_size] = '\0'; 
            run_command(command);
            memset(command, 0, MAX_COMMAND_SIZE);
            command_size = 0;
            shell_prompt();
            continue;
        }

        // 4. Handle Normal Characters
        if (command_size < MAX_COMMAND_SIZE - 1) {
            putc_user(buf, WHITE);      // Show it
            command[command_size] = buf; // Store it
            command_size++;
        }
    }
    return 0;
}