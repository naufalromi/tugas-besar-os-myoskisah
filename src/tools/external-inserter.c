#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#include "header/filesystem/ext2.h"
#include "header/driver/disk.h"

// Global variable
uint8_t *image_storage;
uint8_t *file_buffer;

void read_blocks(void *ptr, uint32_t logical_block_address, uint8_t block_count) {
    for (int i = 0; i < block_count; i++) {
        memcpy(
            (uint8_t*) ptr + BLOCK_SIZE*i, 
            image_storage + BLOCK_SIZE*(logical_block_address+i), 
            BLOCK_SIZE
        );
    }
}

void write_blocks(const void *ptr, uint32_t logical_block_address, uint8_t block_count) {
    for (int i = 0; i < block_count; i++) {
        memcpy(
            image_storage + BLOCK_SIZE*(logical_block_address+i), 
            (uint8_t*) ptr + BLOCK_SIZE*i, 
            BLOCK_SIZE
        );
    }
}

int main(int argc, char *argv[]) {
    if (argc < 4) {
        fprintf(stderr, "inserter: ./inserter <file to insert> <parent cluster index> <storage>\n");
        exit(1);
    }

    bool is_replace = false;
    if (argc >= 5 && strcmp(argv[4], "--replace") == 0)
        is_replace = true;

    // Read storage into memory, requiring 64 MB memory
    image_storage = malloc(64*1024*1024);
    file_buffer   = malloc(64*1024*1024);
    FILE *fptr    = fopen(argv[3], "rb");  // Use "rb" for binary mode
    size_t read_count = fread(image_storage, 1, 64*1024*1024, fptr);
    printf("Storage file: read %zu bytes\n", read_count);
    fclose(fptr);

    // Read target file, assuming file is less than 64 MiB
    FILE *fptr_target = fopen(argv[1], "rb");  // Use "rb" for binary mode
    size_t filesize   = 0;
    if (fptr_target == NULL)
        filesize = 0;
    else {
        fseek(fptr_target, 0, SEEK_END);
        filesize = ftell(fptr_target);
        fseek(fptr_target, 0, SEEK_SET);
        size_t read_size = fread(file_buffer, 1, filesize, fptr_target);
        printf("Target file: read %zu bytes (expected %zu)\n", read_size, filesize);
        fclose(fptr_target);
    }

    printf("Filename : %s\n",  argv[1]);
    printf("Filesize : %ld bytes\n", filesize);

    // EXT2 operations
    initialize_filesystem_ext2();
    char *name = argv[1];
    struct EXT2DriverRequest request;
    struct EXT2DriverRequest reqread;
    printf("Filename       : %s\n", name);
    printf("Filename length: %ld\n", strlen(name));

    request.buf = file_buffer;
    request.buffer_size = filesize;
    request.name = name;
    request.name_len = strlen(name);
    request.is_directory = false;
    
    // Use temporary variable to avoid unaligned pointer warning
    uint32_t parent_inode_tmp;
    sscanf(argv[2], "%u", &parent_inode_tmp);
    request.parent_inode = parent_inode_tmp;
    
    sscanf(argv[1], "%s", request.name);

    reqread = request;
    reqread.buf = request.buf;
    int retcode = read(reqread);
    if (retcode == 0)
    {
        bool same = true;
        for (uint32_t i = 0; i < filesize; i++)
        {
            if (((uint8_t*)reqread.buf)[i] != file_buffer[i])
            {
                printf("not same\n");
                same = false;
                break;
            }
        }
        if (same)
        {
            printf("same\n");
        }
    }

    retcode = write(&request);
    if (retcode == 1 && is_replace)
    {
        retcode = delete (request);
        retcode = write(&request);
    }
    if (retcode == 0)
        puts("Write success");
    else if (retcode == 1)
        puts("Error: File/folder name already exist");
    else if (retcode == 2)
        puts("Error: Invalid parent node index");
    else
        puts("Error: Unknown error");

    fptr = fopen(argv[3], "w");
    fwrite(image_storage, 64 * 1024 * 1024, 1, fptr);
    fclose(fptr);

    return 0;
}