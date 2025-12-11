#include "../header/command/command.h"
#include "../header/stdlib/string.h"
#include "../header/driver/vga.h"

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
    
    // 1. Handle Empty -> Current Directory
    if (path == 0 || path[0] == '\0') return current_inode;

    // 2. Determine Start Inode
    if (path[0] == '/') {
        temp_inode = 2; // Root
    } else {
        temp_inode = current_inode;
    }

    char token[32];
    char *path_ptr = path;
    uint8_t buffer[2048]; // Temp buffer for traversal

    // 3. Walk the path
    while (get_next_token(&path_ptr, token)) {
        // Reuse the exact logic we built for CD
        struct EXT2DriverRequest req = {
            .buf = buffer,
            .parent_inode = temp_inode,
            .name = token,
            .name_len = strlen(token),
            .buffer_size = 2048
        };

        int ret;
        syscall(1, (uint32_t)&req, (uint32_t)&ret, 0);

        if (ret != 0) return 0; // Not found or Error

        // "Dot Trick" to get the new inode
        struct EXT2DirectoryEntry *entry = (struct EXT2DirectoryEntry *) buffer;
        if (entry->inode != 0) {
             temp_inode = entry->inode;
        } else {
             return 0;
        }
    }

    return temp_inode;
}

// Returns index of last slash, or -1 if none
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
    uint8_t buffer[2048]; 
    char *path = argument;

    while (get_next_token(&path, token)) {
        struct EXT2DriverRequest request = {
            .buf = buffer,
            .parent_inode = temp_inode,
            .name = token,
            .name_len = strlen(token),
            .buffer_size = 2048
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
    
    uint8_t buffer[2048];
    struct EXT2DriverRequest req = {
        .buf = buffer,
        .parent_inode = target_inode, 
        .name = ".", // Trick: Find "." inside target (which is target itself)
        .name_len = 1,
        .buffer_size = 2048
    };

    int ret;
    syscall(1, (uint32_t)&req, (uint32_t)&ret, 0);

    if (ret != 0) {
        puts_user("ls: Error reading directory\n", 0x0C);
        return;
    }

    // 3. Print Loop (Same as before)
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
        .buf = 0,                // No content buffer for directory
        .parent_inode = parent_inode,
        .name = new_name,
        .name_len = strlen(new_name),
        .buffer_size = 0,
        .is_directory = 1        // <--- CRITICAL: Triggers your Kernel logic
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
    uint8_t buffer[2048];
    memset(buffer, 0, 2048);

    struct EXT2DriverRequest req = {
        .buf = buffer,
        .parent_inode = parent_inode,
        .name = filename,
        .name_len = strlen(filename),
        .buffer_size = 2048, // Ukuran maksimal yang mau dibaca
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
    // Asumsi max file size 4096 bytes (1 cluster/block umum)
    // Jika file > 4096, kamu perlu loop alloc/read yang lebih kompleks
    uint8_t file_buffer[4096]; 
    memset(file_buffer, 0, 4096);

    struct EXT2DriverRequest read_req = {
        .buf = file_buffer,
        .parent_inode = src_parent_inode,
        .name = src_filename,
        .name_len = strlen(src_filename),
        .buffer_size = 4096,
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
        .buffer_size = 4096,         // Tulis semua isi buffer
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
    
    uint8_t buffer[2048];
    // Request untuk membaca isi folder PARENT
    struct EXT2DriverRequest search_req = {
        .buf = buffer,
        .parent_inode = parent_inode,
        .name = ".", // Trik untuk membaca isi parent itu sendiri
        .name_len = 1,
        .buffer_size = 2048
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

void mv(char *argument) {
    if (argument == 0 || argument[0] == '\0') {
        puts_user("mv: missing operand\n", 0x0C);
        return;
    }

    char *source_path;
    char *dest_path;
    split_args(argument, &source_path, &dest_path);

    if (dest_path == 0) {
        puts_user("mv: missing destination\n", 0x0C);
        return;
    }

    // ==========================================
    // STEP 1: READ SOURCE
    // ==========================================
    uint32_t src_parent_inode;
    char src_filename[32];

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
        puts_user("mv: source not found\n", 0x0C);
        return;
    }

    // Buffer for moving data
    uint8_t file_buffer[4096]; 
    memset(file_buffer, 0, 4096);

    struct EXT2DriverRequest read_req = {
        .buf = file_buffer,
        .parent_inode = src_parent_inode,
        .name = src_filename,
        .name_len = strlen(src_filename),
        .buffer_size = 4096,
        .is_directory = 0
    };

    int ret_read;
    syscall(0, (uint32_t)&read_req, (uint32_t)&ret_read, 0); // Syscall 0 = Read

    if (ret_read != 0) {
        puts_user("mv: cannot read source file\n", 0x0C);
        return;
    }

    // ==========================================
    // STEP 2: WRITE DESTINATION
    // ==========================================
    uint32_t dest_parent_inode;
    char dest_filename[32];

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
        puts_user("mv: destination directory not found\n", 0x0C);
        return;
    }

    struct EXT2DriverRequest write_req = {
        .buf = file_buffer,
        .parent_inode = dest_parent_inode,
        .name = dest_filename,
        .name_len = strlen(dest_filename),
        .buffer_size = 4096, 
        .is_directory = 0
    };

    int ret_write;
    syscall(2, (uint32_t)&write_req, (uint32_t)&ret_write, 0); // Syscall 2 = Write

    if (ret_write != 0) {
        puts_user("mv: write failed (target exists?)\n", 0x0C);
        return;
    }

    // ==========================================
    // STEP 3: DELETE SOURCE
    // ==========================================
    // Reuse source info from Step 1
    struct EXT2DriverRequest del_req = {
        .parent_inode = src_parent_inode,
        .name = src_filename,
        .name_len = strlen(src_filename),
        .is_directory = 0 // Assuming file as requested
    };

    int ret_del;
    syscall(3, (uint32_t)&del_req, (uint32_t)&ret_del, 0); // Syscall 3 = Delete

    if (ret_del != 0) {
        puts_user("mv: warning - copied but failed to remove source\n", 0x0E); // Yellow warning
    }
}

void find(char *argument) {
    if (argument == 0 || argument[0] == '\0') {
        puts_user("find: missing filename operand\n", 0x0C);
        return;
    }

    // Search in CURRENT directory only (simplification)
    uint8_t buffer[2048];
    struct EXT2DriverRequest req = {
        .buf = buffer,
        .parent_inode = current_inode,
        .name = ".", // Read current dir content
        .name_len = 1,
        .buffer_size = 2048
    };

    int ret;
    syscall(1, (uint32_t)&req, (uint32_t)&ret, 0);

    if (ret != 0) {
        puts_user("find: error reading directory\n", 0x0C);
        return;
    }

    struct EXT2DirectoryEntry *entry = (struct EXT2DirectoryEntry *) buffer;
    uint32_t offset = 0;
    bool found = false;

    while (offset < req.buffer_size && entry->inode != 0) {
        char file_name[256];
        memcpy(file_name, (char*)((uint8_t *)entry + sizeof(struct EXT2DirectoryEntry)), entry->name_len);
        file_name[entry->name_len] = '\0';

        // Check if argument matches filename
        if (strcmp(file_name, argument) == 0) {
            puts_user("Found: ./", 0x0F);
            puts_user(file_name, 0x0F);
            if (entry->file_type == 2) puts_user("/", 0x0F);
            puts_user("\n", 0x0F);
            found = true;
        }

        offset += entry->rec_len;
        entry = (struct EXT2DirectoryEntry *) ((uint32_t)buffer + offset);
    }

    if (!found) {
        puts_user("find: file not found in current directory\n", 0x0C);
    }
}

void grep(char *argument) {
    if (argument == 0 || argument[0] == '\0') {
        puts_user("grep: missing operand\n", 0x0C);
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
    int slash_idx = find_last_slash(filepath);

    if (slash_idx == -1) {
        parent_inode = current_inode;
        strncpy(filename, filepath, 31);
    } else if (slash_idx == 0) {
        parent_inode = 2;
        strncpy(filename, filepath + 1, 31);
    } else {
        char temp_path[256];
        strncpy(temp_path, filepath, slash_idx);
        parent_inode = resolve_path(temp_path);
        strncpy(filename, filepath + slash_idx + 1, 31);
    }

    if (parent_inode == 0) {
        puts_user("grep: path not found\n", 0x0C);
        return;
    }

    // 2. Read File Content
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
    syscall(0, (uint32_t)&req, (uint32_t)&ret, 0);

    if (ret != 0) {
        puts_user("grep: error reading file\n", 0x0C);
        return;
    }

    // 3. Search for pattern
    // Simple substring search implementation
    char *content = (char*)buffer;
    int content_len = strlen(content); // assumes text file
    int pattern_len = strlen(pattern);
    bool found_any = false;

    // Split content by lines (simple loop)
    char *line_start = content;
    for (int i = 0; i <= content_len; i++) {
        if (content[i] == '\n' || content[i] == '\0') {
            int line_len = &content[i] - line_start;
            
            // Check if pattern exists in this line
            bool match = false;
            for (int j = 0; j <= line_len - pattern_len; j++) {
                if (memcmp(line_start + j, pattern, pattern_len) == 0) {
                    match = true;
                    break;
                }
            }

            if (match) {
                // Print the matching line
                char line_buf[256];
                int print_len = (line_len < 255) ? line_len : 255;
                memcpy(line_buf, line_start, print_len);
                line_buf[print_len] = '\0';
                
                puts_user(line_buf, 0x0F);
                puts_user("\n", 0x0F);
                found_any = true;
            }

            line_start = &content[i+1];
        }
    }

    if (!found_any) {
        // Silent if not found, standard UNIX behavior
    }
}

// Simple busy-wait delay (approximate timing)
void delay_frame(uint32_t cycles) {
    volatile uint32_t count = cycles;
    while (count > 0) {
        count--;
    }
}

void bad_apple(char *argument) {
    (void)argument;
    
    // Just call the animation
    syscall(8, 0, 0, 0);
}