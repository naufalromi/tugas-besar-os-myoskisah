#include "../header/user/command.h"
#include "../header/stdlib/string.h"
#include "../header/process/process.h"
#include "../header/user/sys-wrapper.h"

int32_t exec(char* path) {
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
            puts_user("Directory not found.\n", RED);
            path[last_slash_idx] = '/'; 
            return -1;
        }
    }

    syscall(11, (uint32_t) filename_to_exec, target_parent_inode, (uint32_t) &retcode);

    if (last_slash_idx != -1) {
        path[last_slash_idx] = '/';
    }

    if (retcode < 0) {
        puts_user("Exec failed.\n", RED);
    }
    
    return retcode;
}

void kill(char* pid_str) {
    uint32_t pid = atoi(pid_str);
    
    int32_t retcode = -999; 
    
    syscall(12, pid, (uint32_t) &retcode, 0);

    if (retcode == 0) {
        puts_user("Process killed.\n", WHITE);
    } else {
        puts_user("Failed to kill process.\n", RED);
    }
}

void ps() {
    struct ProcessMetadata buffer[20];
    int32_t count = 0;

    syscall(13, (uint32_t) buffer, 20, (uint32_t) &count);

    puts_user("PID | Name\n", WHITE);
    
    for (int i = 0; i < count; i++) {
        char pid_str[8];
        itoa(buffer[i].pid, pid_str); 
        
        puts_user(pid_str, WHITE);
        puts_user("   | ", WHITE);
        puts_user(buffer[i].name, WHITE);
        puts_user("\n", WHITE);
    }
}

void find_recursive(uint32_t start_inode, char *name_to_find, char *current_path) {
    uint8_t buffer[2048];
    struct EXT2DriverRequest req = {
        .buf = buffer,
        .parent_inode = start_inode, 
        .name = ".", // Read content of the start_inode directory
        .name_len = 1,
        .buffer_size = 2048
    };

    int ret;
    // Syscall 1 = read_directory
    syscall(1, (uint32_t)&req, (uint32_t)&ret, 0); 

    if (ret != 0) {
        // puts_user("Error reading directory\n", 0x0C); // Silent on error during traversal
        return;
    }

    struct EXT2DirectoryEntry *entry = (struct EXT2DirectoryEntry *) buffer;
    uint32_t offset = 0;
    
    while (offset < req.buffer_size && entry->inode != 0) {
        char file_name[32];
        memcpy(file_name, (char*)((uint8_t *)entry + sizeof(struct EXT2DirectoryEntry)), entry->name_len);
        file_name[entry->name_len] = '\0';

        // Skip "." and ".." to avoid infinite loop
        if (strcmp(file_name, ".") == 0 || strcmp(file_name, "..") == 0) {
            offset += entry->rec_len;
            entry = (struct EXT2DirectoryEntry *) ((uint32_t)buffer + offset);
            continue;
        }

        // 1. Check for Match
        if (strcmp(file_name, name_to_find) == 0) {
            puts_user(current_path, 0x0F);
            if (current_path[strlen(current_path) - 1] != '/') puts_user("/", 0x0F);
            puts_user(file_name, (entry->file_type == 2) ? 0x09 : 0x0F);
            if (entry->file_type == 2) puts_user("/", 0x09);
            puts_user("\n", 0x0F);
        }

        // 2. Recurse into Sub-directories
        if (entry->file_type == 2) {
            char next_path[256];
            int current_path_len = strlen(current_path);

            // Construct next_path: current_path + "/" + file_name
            strncpy(next_path, current_path, 256);
            if (current_path_len > 1 || current_path[0] != '/') {
                strcat(next_path, "/");
            }
            strcat(next_path, file_name);

            // Recursive Call
            find_recursive(entry->inode, name_to_find, next_path);
        }

        offset += entry->rec_len;
        entry = (struct EXT2DirectoryEntry *) ((uint32_t)buffer + offset);
    }
}

int get_next_token(char** ptr, char* token) {
    char* p = *ptr;
    int i = 0;
    
    while (*p == '/') p++;
    
    if (*p == '\0') return 0;

    while (*p != '/' && *p != '\0') {
        token[i++] = *p++;
    }
    token[i] = '\0';
    
    *ptr = p; 
    return 1;
}

uint32_t resolve_path(char *path) {
    uint32_t temp_inode;
    
    if (path == 0 || path[0] == '\0') return current_inode;

    if (path[0] == '/') {
        temp_inode = 2;
    } else {
        temp_inode = current_inode;
    }

    char token[32];
    char *path_ptr = path;
    uint8_t buffer[2048];

    while (get_next_token(&path_ptr, token)) {
        struct EXT2DriverRequest req = {
            .buf = buffer,
            .parent_inode = temp_inode,
            .name = token,
            .name_len = strlen(token),
            .buffer_size = 2048
        };

        int ret;
        syscall(1, (uint32_t)&req, (uint32_t)&ret, 0);

        if (ret != 0) return 0;

        struct EXT2DirectoryEntry *entry = (struct EXT2DirectoryEntry *) buffer;
        if (entry->inode != 0) {
             temp_inode = entry->inode;
        } else {
             return 0;
        }
    }

    return temp_inode;
}

int find_last_slash(char* str) {
    int last = -1;
    for (int i = 0; str[i] != '\0'; i++) {
        if (str[i] == '/') last = i;
    }
    return last;
}

// Memisahkan "source destination" menjadi dua string pointer.
// PERHATIAN: Fungsi ini memodifikasi string asli dengan menyisipkan '\0'
void split_args(char *input, char **arg1, char **arg2) {
    *arg1 = input;
    *arg2 = 0;

    // Cari akhir dari argumen pertama (spasi)
    char *p = input;
    while (*p != ' ' && *p != '\0') {
        p++;
    }

    if (*p == '\0') return; // Cuma ada satu argumen

    *p = '\0'; // Putuskan string di sini
    p++; // Pindah ke karakter setelah spasi

    // Skip spasi ekstra jika ada "cp src    dest"
    while (*p == ' ') p++;

    if (*p != '\0') *arg2 = p;
}

void cd(char *argument) {
    if (argument == 0 || *argument == '\0')
        return;

    uint32_t temp_inode;

    // 2. Absolute vs Relative
    if (argument[0] == '/') {
        temp_inode = 2;
        cwd[0] = '/';
        cwd[1] = '\0';
    } else {
        temp_inode = current_inode;
    }

    char token[32];
    uint8_t buffer[0x800]; 
    char *path = argument;

    while (get_next_token(&path, token)) {
        struct EXT2DriverRequest request = {
            .buf = buffer,
            .parent_inode = temp_inode,
            .name = token,
            .name_len = strlen(token),
            .buffer_size = sizeof(buffer)
        };

        int ret;
        
        syscall(1, (uint32_t)&request, (uint32_t)&ret, 0);

        switch (ret) {
        case 1:
            puts_user("Error: Not a directory\n", RED);
            return;
        case 2:
            puts_user("Error: Folder not found\n", RED);
            return;
        case 3:
            puts_user("Error: Permission denied / IO Error\n", RED);
            return;
        case -1:
            puts_user("Error: Unknown system error\n", RED);
            return;
        case 0:
            break;
        }

        struct EXT2DirectoryEntry *entry = (struct EXT2DirectoryEntry *) buffer;
        
        if (entry->inode != 0) {
             temp_inode = entry->inode;
        } else {
             puts_user("Error: Filesystem corruption\n", 0x0C);
             return;
        }

        // CASE A: Going Back ("..")
        if (token[0] == '.' && token[1] == '.' && token[2] == '\0') {
            int len = strlen(cwd);
            if (len > 1) {
                int i = len - 1;
                while (i > 0 && cwd[i] != '/') {
                    i--;
                }
                
                if (i == 0) { 
                    cwd[1] = '\0'; 
                } else {
                    cwd[i] = '\0'; 
                }
            }
        }
        // CASE B: Current Dir (".")
        else if (token[0] == '.' && token[1] == '\0') {
            // Do nothing to the string
        }
        // CASE C: Normal Folder ("home", "bin", etc.)
        else {
            int len = strlen(cwd);
            
            if (len + strlen(token) + 2 >= 256) {
                puts_user("Error: Path too long\n", RED);
                return; 
            }

            if (len > 1 || cwd[0] != '/') {
                cwd[len] = '/';
                len++;
            } else if (cwd[0] == '/' && cwd[1] == '\0') {
                // Ensure pointer is at end of "/"
                // len is already 1
            }
            int j = 0;
            while (token[j] != '\0') {
                cwd[len + j] = token[j];
                j++;
            }
            cwd[len + j] = '\0';
        }
    }
    current_inode = temp_inode;
}

void ls(char *argument){
    uint32_t target_inode;

    // 1. Resolve the Inode
    if (argument == 0 || argument[0] == '\0') {
        target_inode = current_inode; // ls (no args)
    } else {
        target_inode = resolve_path(argument); // ls /home/user
    }

    if (target_inode == 0) {
        puts_user("ls: No such file or directory\n", 0x0C);
        return;
    }

    // 2. Read the Target Directory CONTENT
    // We pass name="" because we aren't searching for a child anymore,
    // we just want to read 'target_inode' itself.
    // NOTE: Your Kernel 'read_directory' logic might need to handle name="" 
    // or name="." to just dump content without searching.
    
    uint8_t buffer[0x800];
    memset(&buffer, 0x0, sizeof(buffer));
    struct EXT2DriverRequest req = {
        .buf = buffer,
        .parent_inode = target_inode, 
        .name = ".", // Trick: Find "." inside target (which is target itself)
        .name_len = 1,
        .buffer_size = sizeof(buffer)
    };

    int ret;
    syscall(1, (uint32_t)&req, (uint32_t)&ret, 0);

    if (ret != 0) {
        puts_user("ls: Error reading directory\n", 0x0C);
        return;
    }

    struct EXT2DirectoryEntry *entry = (struct EXT2DirectoryEntry *) buffer;
    uint32_t offset = 0;
    
    while (offset < req.buffer_size && entry->inode != 0) {
        char file_name[256];
        memcpy(file_name, (char*)((uint8_t *)entry + sizeof(struct EXT2DirectoryEntry)), entry->name_len);
        file_name[entry->name_len] = '\0';

        uint8_t color = (entry->file_type == 2) ? 0x09 : 0x0F;
        puts_user(file_name, color);
        puts_user("  ", 0x0F);

        offset += entry->rec_len;
        entry = (struct EXT2DirectoryEntry *) ((uint32_t)buffer + offset);
    }
    puts_user("\n", 0x0F);
}

void mkdir(char *argument) {
    if (argument == 0 || argument[0] == '\0') {
        puts_user("mkdir: missing operand\n", 0x0C);
        return;
    }

    uint32_t parent_inode;
    char new_name[32];

    // --- STEP 1: PARSE PATH ---
    int slash_idx = find_last_slash(argument);

    if (slash_idx == -1) {
        // Case: "mkdir folder" (Relative to current)
        parent_inode = current_inode; // Assuming global current_inode
        
        if (strlen(argument) > 31) {
            puts_user("mkdir: Name too long\n", 0x0C); return;
        }
        strncpy(new_name, argument, strlen(argument));
    } 
    else if (slash_idx == 0) {
        // Case: "mkdir /folder" (Directly under root)
        parent_inode = 2; // Root Inode
        
        char* name_ptr = argument + 1; // Skip leading '/'
        if (strlen(name_ptr) > 31) {
            puts_user("mkdir: Name too long\n", 0x0C); return;
        }
        strncpy(new_name, name_ptr, strlen(name_ptr));
    } 
    else {
        // Case: "mkdir /home/user/newfolder"
        char parent_path[256];
        
        // Copy ONLY the parent path part
        strncpy(parent_path, argument, slash_idx);
        
        // Resolve the inode of the parent folder
        parent_inode = resolve_path(parent_path);

        if (parent_inode == 0) {
            puts_user("mkdir: cannot create directory '", 0x0C);
            puts_user(argument, 0x0C);
            puts_user("': No such file or directory\n", 0x0C);
            return;
        }

        // Copy the new name part (after the last slash)
        char* name_ptr = argument + slash_idx + 1;
        if (strlen(name_ptr) > 31) {
             puts_user("mkdir: Name too long\n", 0x0C); return; 
        }
        strncpy(new_name, name_ptr, strlen(name_ptr));
    }

    // --- STEP 2: PREPARE REQUEST ---
    struct EXT2DriverRequest req = {
        .buf = 0,                
        .parent_inode = parent_inode,
        .name = new_name,
        .name_len = strlen(new_name),
        .buffer_size = 0,
        .is_directory = 1       
    };

    // --- STEP 3: SYSCALL ---
    int ret;
    syscall(2, (uint32_t)&req, (uint32_t)&ret, 0); // Syscall 2 = Write

    // --- STEP 4: ERROR HANDLING ---
    if (ret == 0) {
        // Success - Silent (UNIX style)
    } else if (ret == 1) {
        puts_user("mkdir: cannot create directory '", 0x0C);
        puts_user(new_name, 0x0C);
        puts_user("': File exists\n", 0x0C);
    } else if (ret == 2) {
        puts_user("mkdir: invalid parent directory\n", 0x0C);
    } else {
        puts_user("mkdir: creation failed\n", 0x0C);
    }
}

void cat(char *argument) {
    if (argument == 0 || argument[0] == '\0') {
        puts_user("cat: missing operand\n", 0x0C);
        return;
    }

    uint32_t parent_inode;
    char filename[32];

    // --- STEP 1: PARSE PATH (Sama seperti mkdir) ---
    int slash_idx = find_last_slash(argument);

    if (slash_idx == -1) {
        // Case: "cat file.txt" (Relative to current)
        parent_inode = current_inode;
        
        if (strlen(argument) > 31) {
            puts_user("cat: Name too long\n", 0x0C); return;
        }
        strncpy(filename, argument, strlen(argument));
    } 
    else if (slash_idx == 0) {
        // Case: "cat /file.txt" (Under root)
        parent_inode = 2;
        
        char* name_ptr = argument + 1;
        if (strlen(name_ptr) > 31) {
            puts_user("cat: Name too long\n", 0x0C); return;
        }
        strncpy(filename, name_ptr, strlen(name_ptr));
    } 
    else {
        // Case: "cat /home/docs/file.txt"
        char parent_path[256];
        strncpy(parent_path, argument, slash_idx);
        
        parent_inode = resolve_path(parent_path);
        
        if (parent_inode == 0) {
            puts_user("cat: No such file or directory\n", 0x0C);
            return;
        }

        char* name_ptr = argument + slash_idx + 1;
        if (strlen(name_ptr) > 31) {
             puts_user("cat: Name too long\n", 0x0C); return; 
        }
        strncpy(filename, name_ptr, strlen(name_ptr));
    }

    // --- STEP 2: PREPARE BUFFER ---
    // Kita gunakan buffer yang cukup besar (misal 1 Block atau lebih)
    // IMPORTANT: Selalu bersihkan buffer dengan 0 sebelum membaca!
    uint8_t buffer[0x800];
    memset(buffer, 0, 0x800);

    struct EXT2DriverRequest req = {
        .buf = buffer,
        .parent_inode = parent_inode,
        .name = filename,
        .name_len = strlen(filename),
        .buffer_size = sizeof(buffer), // Ukuran maksimal yang mau dibaca
        .is_directory = 0    // Kita mau baca File, bukan Directory
    };

    // --- STEP 3: SYSCALL READ (0) ---
    int ret;
    syscall(0, (uint32_t)&req, (uint32_t)&ret, 0); 

    // --- STEP 4: OUTPUT ---
    if (ret == 0) {
        // Success. Buffer sekarang berisi teks.
        // Karena buffer sudah di-memset 0, dan syscall tidak akan overwrite
        // byte sisa jika file < 2048, maka string ini valid (null terminated).
        
        puts_user((char*)buffer, 0x0F); // Print warna putih
        puts_user("\n", 0x0F);          // Akhiri dengan newline rapi
    } 
    else if (ret == 1) {
        puts_user("cat: Is a directory\n", 0x0C);
    } 
    else if (ret == 2) {
        puts_user("cat: No such file\n", 0x0C);
    } 
    else {
        puts_user("cat: Read error\n", 0x0C);
    }
}

void cp(char *argument) {
    if (argument == 0 || argument[0] == '\0') {
        puts_user("cp: missing file operand\n", 0x0C);
        return;
    }

    // --- STEP 1: PARSE SOURCE & DEST ---
    char *source_path;
    char *dest_path;
    
    split_args(argument, &source_path, &dest_path);

    if (dest_path == 0) {
        puts_user("cp: missing destination file operand\n", 0x0C);
        return;
    }

    // ==========================================
    // PART A: READ SOURCE FILE
    // ==========================================
    uint32_t src_parent_inode;
    char src_filename[32];

    // Logika parsing path Source (Sama seperti cat/mkdir)
    int src_slash = find_last_slash(source_path);
    if (src_slash == -1) {
        src_parent_inode = current_inode;
        strncpy(src_filename, source_path, 32);
    } else if (src_slash == 0) {
        src_parent_inode = 2;
        strncpy(src_filename, source_path + 1, 32);
    } else {
        char temp_path[256];
        strncpy(temp_path, source_path, src_slash);
        src_parent_inode = resolve_path(temp_path);
        strncpy(src_filename, source_path + src_slash + 1, 32);
    }

    if (src_parent_inode == 0) {
        puts_user("cp: source directory not found\n", 0x0C);
        return;
    }

    // Siapkan Buffer dan Baca
    uint8_t file_buffer[0x800]; 
    memset(file_buffer, 0, 0x800);

    struct EXT2DriverRequest read_req = {
        .buf = file_buffer,
        .parent_inode = src_parent_inode,
        .name = src_filename,
        .name_len = strlen(src_filename),
        .buffer_size = sizeof(file_buffer),
        .is_directory = 0
    };

    int ret_read;
    syscall(0, (uint32_t)&read_req, (uint32_t)&ret_read, 0); // Syscall Read

    if (ret_read != 0) {
        puts_user("cp: cannot read source file\n", 0x0C);
        return;
    }

    // ==========================================
    // PART B: WRITE DESTINATION FILE
    // ==========================================
    uint32_t dest_parent_inode;
    char dest_filename[32];

    // Logika parsing path Destination
    int dest_slash = find_last_slash(dest_path);
    if (dest_slash == -1) {
        dest_parent_inode = current_inode;
        strncpy(dest_filename, dest_path, 32);
    } else if (dest_slash == 0) {
        dest_parent_inode = 2;
        strncpy(dest_filename, dest_path + 1, 32);
    } else {
        char temp_path[256];
        strncpy(temp_path, dest_path, dest_slash);
        dest_parent_inode = resolve_path(temp_path);
        strncpy(dest_filename, dest_path + dest_slash + 1, 32);
    }

    if (dest_parent_inode == 0) {
        puts_user("cp: destination directory not found\n", 0x0C);
        return;
    }

    // Siapkan Request Write
    struct EXT2DriverRequest write_req = {
        .buf = file_buffer,          // Isi buffer dari hasil bacaan tadi
        .parent_inode = dest_parent_inode,
        .name = dest_filename,
        .name_len = strlen(dest_filename),
        .buffer_size = sizeof(file_buffer),         // Tulis semua isi buffer
        .is_directory = 0            // Kita buat FILE, bukan folder
    };

    int ret_write;
    syscall(2, (uint32_t)&write_req, (uint32_t)&ret_write, 0); // Syscall Write

    if (ret_write == 0) {
        // Success (Silent)
    } else if (ret_write == 1) {
        puts_user("cp: file already exists\n", 0x0C);
    } else {
        puts_user("cp: write failed\n", 0x0C);
    }
}

void rm(char *argument) {
    if (argument == 0 || argument[0] == '\0') {
        puts_user("rm: missing operand\n", 0x0C);
        return;
    }

    // --- STEP 1: PARSE PATH ---
    // Pisahkan antara Parent Folder dan Target Name
    uint32_t parent_inode;
    char filename[32];
    int slash_idx = find_last_slash(argument);

    if (slash_idx == -1) {
        // "rm file.txt"
        parent_inode = current_inode;
        strncpy(filename, argument, 31);
    } else if (slash_idx == 0) {
        // "rm /file.txt"
        parent_inode = 2;
        strncpy(filename, argument + 1, 31);
    } else {
        // "rm /folder/file.txt"
        char parent_path[256];
        strncpy(parent_path, argument, slash_idx);
        parent_inode = resolve_path(parent_path);
        strncpy(filename, argument + slash_idx + 1, 31);
    }

    if (parent_inode == 0) {
        puts_user("rm: path not found\n", 0x0C);
        return;
    }

    // --- STEP 2: READ PARENT & IDENTIFY TYPE ---
    // Kita perlu tahu target itu File atau Folder untuk set is_directory
    
    uint8_t buffer[0x800];
    // Request untuk membaca isi folder PARENT
    struct EXT2DriverRequest search_req = {
        .buf = buffer,
        .parent_inode = parent_inode,
        .name = ".", // Trik untuk membaca isi parent itu sendiri
        .name_len = 1,
        .buffer_size = sizeof(buffer)
    };

    int ret_read;
    syscall(1, (uint32_t)&search_req, (uint32_t)&ret_read, 0);

    if (ret_read != 0) {
        puts_user("rm: error reading directory structure\n", 0x0C);
        return;
    }

    // Loop isi parent untuk mencari 'filename'
    struct EXT2DirectoryEntry *entry = (struct EXT2DirectoryEntry *) buffer;
    uint32_t offset = 0;
    bool found = false;
    uint8_t target_is_dir = 0; 

    while (offset < search_req.buffer_size && entry->inode != 0) {
        int len = strlen(filename);
        if (entry->name_len == len && 
            memcmp((char*)((uint8_t *)entry + sizeof(struct EXT2DirectoryEntry)), filename, len) == 0) {
            
            // KETEMU! Simpan tipenya.
            // 2 = Directory, 1 = File
            if (entry->file_type == 2) {
                target_is_dir = 1;
            } else {
                target_is_dir = 0;
            }
            found = true;
            break;
        }
        
        offset += entry->rec_len;
        entry = (struct EXT2DirectoryEntry *) ((uint32_t)buffer + offset);
    }

    if (!found) {
        puts_user("rm: cannot remove '", 0x0C);
        puts_user(filename, 0x0C);
        puts_user("': No such file or directory\n", 0x0C);
        return;
    }

    // --- STEP 3: EXECUTE DELETE ---
    struct EXT2DriverRequest del_req = {
        .parent_inode = parent_inode,
        .name = filename,
        .name_len = strlen(filename),
        .is_directory = target_is_dir // Flag otomatis dari hasil Step 2
    };

    int ret_del;
    syscall(3, (uint32_t)&del_req, (uint32_t)&ret_del, 0);

    // --- STEP 4: HANDLE ERROR ---
    switch (ret_del) {
        case 0:
            // Success
            break;
        case 1:
            puts_user("rm: Target not found (Unexpected)\n", 0x0C);
            break;
        case 2:
            // Ini pesan error dari kernel jika folder masih ada isinya
            puts_user("rm: cannot remove '", 0x0C);
            puts_user(filename, 0x0C);
            puts_user("': Is a directory and not empty\n", 0x0C);
            break;
        case 3:
            puts_user("rm: Permission denied or invalid parent\n", 0x0C);
            break;
        default:
            puts_user("rm: Deletion failed\n", 0x0C);
            break;
    }
}

void find(char *argument) {
    if (argument == 0 || argument[0] == '\0') {
        puts_user("find: missing filename operand\n", 0x0C);
        return;
    }

    // Tentukan path awal: mulai dari root "/"
    char initial_path[2] = "/"; 
    uint32_t root_inode = 2; // Inode root selalu 2

    // Panggil fungsi rekursif
    puts_user("Searching for '", 0x0F);
    puts_user(argument, 0x0F);
    puts_user("':\n", 0x0F);

    find_recursive(root_inode, argument, initial_path);
    
    puts_user("Search complete.\n", 0x0F);
}

void mv(char *argument) {
    if (argument == 0 || argument[0] == '\0') {
        puts_user("mv: missing file operand\n", 0x0C);
        return;
    }

    // --- STEP 1: PARSE SOURCE & DEST ---
    char *source_path;
    char *dest_path;
    split_args(argument, &source_path, &dest_path);

    if (dest_path == 0) {
        puts_user("mv: missing destination file operand\n", 0x0C);
        return;
    }

    // ==========================================
    // PART A: RESOLVE SOURCE PATH
    // ==========================================
    uint32_t src_parent_inode;
    char src_filename[32];
    memset(src_filename, 0, sizeof(src_filename));

    int src_slash = find_last_slash(source_path);
    char src_dir_path[256];

    if (src_slash == -1) {
        src_parent_inode = current_inode;
        strncpy(src_filename, source_path, 31);
    } else {
        if (src_slash == 0) {
            strcpy(src_dir_path, "/");
        } else {
            strncpy(src_dir_path, source_path, src_slash);
            src_dir_path[src_slash] = '\0';
        }

        src_parent_inode = resolve_path(src_dir_path);
        strncpy(src_filename, source_path + src_slash + 1, 31);
    }
    src_filename[31] = '\0';

    if (src_parent_inode == 0) {
        puts_user("mv: source path not found\n", 0x0C);
        return;
    }

    // ==========================================
    // PART B: RESOLVE DESTINATION PATH
    // ==========================================
    uint32_t dest_parent_inode;
    char dest_filename[32];
    memset(dest_filename, 0, sizeof(dest_filename));

    uint32_t resolved_dest_inode = resolve_path(dest_path);
    int is_dir_ret = -1;

    if (resolved_dest_inode != 0) {
        struct EXT2DriverRequest dir_check_req = {
            .parent_inode = resolved_dest_inode,
            .name = ".",
            .name_len = 1
        };
        syscall(1, (uint32_t)&dir_check_req, (uint32_t)&is_dir_ret, 0);
    }

    if (resolved_dest_inode != 0 && is_dir_ret == 0) {
        dest_parent_inode = resolved_dest_inode;
        strncpy(dest_filename, src_filename, 31);
    } else {
        // Rename or overwrite
        int dest_slash = find_last_slash(dest_path);

        if (dest_slash == -1) {
            dest_parent_inode = current_inode;
            strncpy(dest_filename, dest_path, 31);
        } else {
            char dest_dir_path[256];

            if (dest_slash == 0) {
                strcpy(dest_dir_path, "/");
            } else {
                strncpy(dest_dir_path, dest_path, dest_slash);
                dest_dir_path[dest_slash] = '\0';
            }

            dest_parent_inode = resolve_path(dest_dir_path);
            if (dest_parent_inode == 0) {
                puts_user("mv: destination directory not found\n", 0x0C);
                return;
            }

            strncpy(dest_filename, dest_path + dest_slash + 1, 31);
        }
    }
    dest_filename[31] = '\0';

    // ==========================================
    // FINAL SELF-MOVE CHECK
    // ==========================================
    if (src_parent_inode == dest_parent_inode &&
        strcmp(src_filename, dest_filename) == 0) {
        puts_user("mv: source and destination are the same file\n", 0x0C);
        return;
    }

    // ==========================================
    // STEP 4: DETERMINE SOURCE TYPE
    // ==========================================
    uint8_t is_dir = 0;
    int ret_read;
    uint8_t buffer_type[0x800];

    struct EXT2DriverRequest type_req = {
        .buf = buffer_type,
        .parent_inode = src_parent_inode,
        .name = src_filename,
        .name_len = strlen(src_filename),
        .buffer_size = sizeof(buffer_type)
    };

    syscall(1, (uint32_t)&type_req, (uint32_t)&ret_read, 0);

    if (ret_read == 0) is_dir = 1;
    else if (ret_read == 1) is_dir = 0;
    else {
        puts_user("mv: source file or directory not found\n", 0x0C);
        return;
    }

    // ==========================================
    // STEP 5: MOVE / RENAME
    // ==========================================
    struct EXT2DriverRequest req1 = {
        .parent_inode = src_parent_inode,
        .name = src_filename,
        .name_len = strlen(src_filename),
        .is_directory = is_dir
    };

    struct EXT2DriverRequest req2 = {
        .parent_inode = dest_parent_inode,
        .name = dest_filename,
        .name_len = strlen(dest_filename),
        .is_directory = is_dir
    };

    int ret_move;
    syscall(16, (uint32_t)&req1, (uint32_t)&req2, (uint32_t)&ret_move);

    switch (ret_move) {
        case 0: break;
        case 1: puts_user("mv: cannot overwrite existing file/folder\n", 0x0C); break;
        case 2: puts_user("mv: source or destination directory not found (parent)\n", 0x0C); break;
        case 3: puts_user("mv: source file/folder not found\n", 0x0C); break;
        case 4: puts_user("mv: target is not a directory\n", 0x0C); break;
        default: puts_user("mv: operation failed\n", 0x0C); break;
    }
}

int match_here(char *regexp, char *text);

int match_star(int c, char *regexp, char *text) {
    do {
        if (match_here(regexp, text)) return 1;
    } while (*text != '\0' && (*text++ == c || c == '.'));
    return 0;
}

int match_here(char *regexp, char *text) {
    if (regexp[0] == '\0')
        return 1;
    if (regexp[1] == '*')
        return match_star(regexp[0], regexp + 2, text);
    if (regexp[0] == '$' && regexp[1] == '\0')
        return *text == '\0' || *text == '\n'; // End of line check
    if (*text != '\0' && (regexp[0] == '.' || regexp[0] == *text))
        return match_here(regexp + 1, text + 1);
    return 0;
}

int regex_match(char *regexp, char *text) {
    if (regexp[0] == '^')
        return match_here(regexp + 1, text);
    do {
        if (match_here(regexp, text)) return 1;
    } while (*text++ != '\0');
    return 0;
}

void grep(char *argument) {
    if (argument == 0 || argument[0] == '\0') {
        puts_user("grep: missing pattern operand\n", 0x0C);
        return;
    }

    char *pattern;
    char *filepath;
    split_args(argument, &pattern, &filepath);

    if (filepath == 0) {
        puts_user("grep: missing file operand\n", 0x0C);
        return;
    }

    // 1. Resolve File
    uint32_t parent_inode;
    char filename[32];
    memset(filename, 0, 32);

    int slash_idx = find_last_slash(filepath);
    char dir_path[256];

    if (slash_idx == -1) {
        parent_inode = current_inode;
        strncpy(filename, filepath, 31);
        dir_path[0] = '.'; dir_path[1] = '\0';
    } else {
        if (slash_idx == 0) {
            dir_path[0] = '/'; dir_path[1] = '\0';
        } else {
            strncpy(dir_path, filepath, slash_idx);
            dir_path[slash_idx] = '\0';
        }
        parent_inode = resolve_path(dir_path);
        strncpy(filename, filepath + slash_idx + 1, 31);
    }
    filename[31] = '\0';

    if (parent_inode == 0) {
        puts_user("grep: path not found\n", 0x0C);
        return;
    }

    // 2. Read File Content
    // Buffer agak besar untuk menampung teks file
    uint8_t buffer[4096]; 
    memset(buffer, 0, 4096);

    struct EXT2DriverRequest req = {
        .buf = buffer,
        .parent_inode = parent_inode,
        .name = filename,
        .name_len = strlen(filename),
        .buffer_size = 4096,
        .is_directory = 0
    };

    int ret;
    syscall(0, (uint32_t)&req, (uint32_t)&ret, 0); // Syscall Read

    if (ret != 0) {
        puts_user("grep: error reading file or file not found\n", 0x0C);
        return;
    }

    // 3. Process Line by Line
    char *content = (char*)buffer;
    char *line_start = content;
    bool found_any = false;

    // Pastikan konten null-terminated agar aman
    buffer[4095] = '\0'; 

    while (*line_start != '\0') {
        // Cari akhir baris (\n atau \0)
        char *line_end = line_start;
        while (*line_end != '\n' && *line_end != '\0') {
            line_end++;
        }

        // Simpan karakter asli di akhir baris untuk dipulihkan nanti (jika perlu)
        char original_char = *line_end;
        *line_end = '\0'; // Potong baris untuk pemrosesan string

        // --- MATCHING LOGIC ---
        // Pilih salah satu: regex_match (Bonus) atau strstr (Standard)
        
        // Versi Regex (Bonus):
        if (regex_match(pattern, line_start)) {
             puts_user(line_start, 0x0F); // Print baris
             puts_user("\n", 0x0F);
             found_any = true;
        }

        /* // Versi Standard (tanpa Regex, uncomment jika ingin yang simple):
        if (strstr(line_start, pattern) != 0) {
            puts_user(line_start, 0x0F);
            puts_user("\n", 0x0F);
            found_any = true;
        }
        */

        // Kembalikan karakter asli (meskipun kita akan pindah pointer, good practice)
        *line_end = original_char;

        // Pindah ke baris berikutnya
        if (original_char == '\0') break; // Akhir file
        line_start = line_end + 1;
    }

    if (!found_any) {
        // Silent (Standard UNIX behavior)
        // atau puts_user("grep: pattern not found\n", 0x07);
    }
}