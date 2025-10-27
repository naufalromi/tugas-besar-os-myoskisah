#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/stdlib/string.h"
#include "header/filesystem/ext2.h"
#include "header/driver/disk.h"

static struct EXT2Superblock superblock;
static struct EXT2BlockGroupDescriptorTable bgd_table;

const uint8_t fs_signature[BLOCK_SIZE] = {
    'C', 'o', 'u', 'r', 's', 'e', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ',  ' ',
    'D', 'e', 's', 'i', 'g', 'n', 'e', 'd', ' ', 'b', 'y', ' ', ' ', ' ', ' ',  ' ',
    'L', 'a', 'b', ' ', 'S', 'i', 's', 't', 'e', 'r', ' ', 'I', 'T', 'B', ' ',  ' ',
    'M', 'a', 'd', 'e', ' ', 'w', 'i', 't', 'h', ' ', '<', '3', ' ', ' ', ' ',  ' ',
    '-', '-', '-', '-', '-', '-', '-', '-', '-', '-', '-', '2', '0', '2', '5', '\n',
    [BLOCK_SIZE-2] = 'O',
    [BLOCK_SIZE-1] = 'k',
};

bool write_to_disk(const void *src, uint32_t lba, size_t size) {
    if (size == 0) return false;

    const uint8_t *ptr = src;
    struct BlockBuffer buf;
    uint32_t remaining = size;
    uint32_t current_lba = lba;

    while (remaining > 0) {
        memset(&buf, 0, BLOCK_SIZE);
        size_t chunk = remaining > BLOCK_SIZE ? BLOCK_SIZE : remaining;
        memcpy(buf.buf, ptr, chunk);
        write_blocks(&buf, current_lba, 1);

        ptr += chunk;
        remaining -= chunk;
        current_lba++;
    }

    return true;
}

bool read_from_disk(void *dest,  uint32_t logical_block_address, size_t size) {
    if (size == 0) return false;

    uint8_t *ptr = (uint8_t *)dest;
    struct BlockBuffer buf;
    uint32_t remaining = size;
    uint32_t current_lba = logical_block_address;

    while (remaining > 0) {
        read_blocks(&buf, current_lba, 1);
        size_t chunk = (remaining > BLOCK_SIZE) ? BLOCK_SIZE : remaining;
        memcpy(ptr, buf.buf, chunk);

        ptr += chunk;
        remaining -= chunk;
        current_lba++;
    }

    return true;
}

/* regular functions */

char *get_entry_name(void *entry){
    return (char*)((uint8_t *)entry + sizeof(struct EXT2DirectoryEntry));
}

struct EXT2DirectoryEntry *get_directory_entry(void *ptr, uint32_t offset){
    return (struct EXT2DirectoryEntry *)((uint8_t *)ptr + offset);
}

struct EXT2DirectoryEntry *get_next_directory_entry(struct EXT2DirectoryEntry *entry){
    return (struct EXT2DirectoryEntry *)((uint8_t *)entry+entry->rec_len);
}

uint16_t get_entry_record_len(uint8_t name_len){
    return (uint16_t) (((uint8_t)8+name_len)+3) & ~3;
}

uint32_t get_dir_first_child_offset(void *ptr){
    struct EXT2DirectoryEntry *node = get_directory_entry(ptr,0);
    node=get_next_directory_entry(node); 
    return (uint32_t)(((uint8_t *)node+node->rec_len)-(uint8_t *)ptr);
}

uint32_t inode_to_bgd(uint32_t inode){
    return (inode-1)/INODES_PER_GROUP;
}

uint32_t inode_to_local(uint32_t inode){
    return (inode-1) % INODES_PER_GROUP;
}

void init_directory_table(struct EXT2Inode *node, uint32_t inode, uint32_t parent_inode){
    uint8_t buffer[BLOCK_SIZE];
    memset(buffer,0,sizeof(buffer));

    struct EXT2DirectoryEntry *self=(struct EXT2DirectoryEntry *)buffer;
    self->inode=inode;
    self->file_type=EXT2_FT_DIR;
    self->name_len=1;
    self->rec_len=get_entry_record_len(self->name_len);
    memcpy(get_entry_name(self),".",self->name_len);

    struct EXT2DirectoryEntry *parent=get_next_directory_entry(self);
    parent->inode=parent_inode;
    parent->file_type=EXT2_FT_DIR;
    parent->name_len=2;
    parent->rec_len=get_entry_record_len(parent->name_len);
    memcpy(get_entry_name(parent),"..",parent->name_len);

    write_blocks(buffer, node->i_block[0],1);
    node->i_size=BLOCK_SIZE;
    node->i_blocks=1;
}

bool is_empty_storage(void){
    uint8_t boot_sector[BLOCK_SIZE];
    read_blocks(boot_sector,0,1);
    if(memcmp(boot_sector,fs_signature,sizeof(fs_signature))!=0) return 1;
    else return 0;
}

void create_ext2(void){
    if(!write_to_disk(fs_signature, 0, sizeof(fs_signature))) return;

    memset(&superblock,0,sizeof(superblock));

    superblock.s_inodes_count = INODES_PER_GROUP * GROUPS_COUNT;
    superblock.s_blocks_count = BLOCKS_PER_GROUP * GROUPS_COUNT;
    superblock.s_r_blocks_count = 0;
    superblock.s_free_blocks_count = superblock.s_blocks_count-(4+INODES_TABLE_BLOCK_COUNT+1);
    superblock.s_free_inodes_count = superblock.s_inodes_count-1;
    superblock.s_first_data_block = 1;
    superblock.s_first_ino = 1;
    superblock.s_blocks_per_group = BLOCKS_PER_GROUP;
    superblock.s_frags_per_group = BLOCKS_PER_GROUP;
    superblock.s_inodes_per_group = INODES_PER_GROUP;
    superblock.s_magic = EXT2_SUPER_MAGIC;
    superblock.s_prealloc_blocks = 0;
    superblock.s_prealloc_dir_blocks = 0;
    if(!write_to_disk(&superblock, 1, sizeof(superblock))) return;

    memset(&bgd_table,0,sizeof(bgd_table));
    bgd_table.table[0].bg_block_bitmap = 3;
    bgd_table.table[0].bg_inode_bitmap = 4;
    bgd_table.table[0].bg_inode_table = 5;
    bgd_table.table[0].bg_free_blocks_count = superblock.s_free_blocks_count;
    bgd_table.table[0].bg_free_inodes_count = superblock.s_free_inodes_count;
    bgd_table.table[0].bg_used_dirs_count = 1;
    if(!write_to_disk(&bgd_table, 2, sizeof(bgd_table))) return;

    uint8_t block_bitmap[BLOCK_SIZE];
    memset(&block_bitmap,0,sizeof(block_bitmap));
    block_bitmap[0]=0xFF;
    block_bitmap[1]=0xFF;
    block_bitmap[2]=0x1F;
    block_bitmap[2]|=0x20;

    if(!write_to_disk(&block_bitmap, 3, sizeof(block_bitmap))) return;

    uint8_t inode_bitmap[BLOCK_SIZE];
    memset(&inode_bitmap,0,sizeof(block_bitmap));
    block_bitmap[0]=0x03; // inode 1 utk reserve, inode 2 utk root
    if(!write_to_disk(inode_bitmap, 4, sizeof(inode_bitmap))) return;

    struct EXT2InodeTable inode_table;
    struct BlockBuffer buffer;

    memset(&buffer, 0, BLOCK_SIZE);
    read_blocks(&buffer, 5, INODES_TABLE_BLOCK_COUNT);
    memcpy(&inode_table, &buffer, sizeof(inode_table));
    struct EXT2Inode *root = &inode_table.table[1];
    memset(root,0,sizeof(struct EXT2Inode));
    root->i_mode = EXT2_S_IFDIR;
    root->i_blocks = 1*(BLOCK_SIZE/512);
    root->i_block[0]=superblock.s_first_data_block;
    
    init_directory_table(root,2,2);
    if(!write_to_disk(&inode_table, 5, INODES_TABLE_BLOCK_COUNT)) return;
}

void initialize_filesystem_ext2(void){
    if(is_empty_storage()) create_ext2();
    read_blocks(&superblock,1,1);
    read_blocks(&bgd_table,2,1);
}

bool is_directory_empty(uint32_t inode){
    struct EXT2Inode directory;
    struct BlockBuffer buffer;

    uint32_t bgd_index = inode_to_bgd(inode);
    uint32_t local_index = inode_to_local(inode);

    uint32_t inode_table_start_block = bgd_table.table[bgd_index].bg_inode_table;
    uint32_t inode_block_offset = local_index / INODES_PER_TABLE;
    uint32_t inode_block = inode_table_start_block + inode_block_offset;
    uint32_t offset = (local_index % INODES_PER_TABLE) * INODE_SIZE;
    uint8_t inode_table_block[BLOCK_SIZE];
    read_blocks(inode_table_block,inode_block,1);
    if(!read_from_disk(inode_table_block, inode_block, sizeof(inode_table_block))) return false;

    memcpy(&directory, inode_table_block + offset, INODE_SIZE);
    
    // Read the first data block of the directory (i_block[0])
    read_blocks(&buffer, directory.i_block[0], 1);

    // Find the offset of the first child entry (which should be immediately after "." and "..")
    uint32_t first_child_offset = get_dir_first_child_offset(&buffer);
    struct EXT2DirectoryEntry *first_child = get_directory_entry(&buffer, first_child_offset);

    // The directory is empty if the first entry after ".." has an inode number of 0 (unused).
    return first_child->inode == 0;
}

int8_t read_directory(struct EXT2DriverRequest *prequest){
    struct EXT2Inode directory;
    uint8_t *output_ptr = (uint8_t *)prequest->buf;
    const uint32_t max_output_size = prequest->buffer_size;
    uint32_t bytes_written = 0;
    struct BlockBuffer buffer;
    bool buffer_full = false;

    if (prequest->parent_inode == 0) return 3;
    uint32_t bgd_index = inode_to_bgd(prequest->parent_inode);
    uint32_t local_index = inode_to_local(prequest->parent_inode);
    uint32_t inode_table_start_block = bgd_table.table[bgd_index].bg_inode_table;
    uint32_t inode_block_offset = local_index / INODES_PER_TABLE;
    uint32_t inode_block = inode_table_start_block + inode_block_offset;
    uint32_t offset = (local_index % INODES_PER_TABLE) * INODE_SIZE;
    uint8_t inode_table_block[BLOCK_SIZE];
    read_blocks(inode_table_block,inode_block,1);
    if(!read_from_disk(inode_table_block, inode_block, sizeof(inode_table_block))) return -1;
    memcpy(&directory, inode_table_block + offset, INODE_SIZE);
    if (directory.i_mode == 0) return 3;

    if (!(directory.i_mode & EXT2_S_IFDIR)) return 1;

    for(int i = 0; i < 12 && directory.i_block[i] != 0 && !buffer_full; i++){
        uint32_t block_address = directory.i_block[i];
        read_blocks(&buffer, block_address, 1);

        uint32_t offset = 0;
        struct EXT2DirectoryEntry *entry = get_directory_entry(&buffer, offset);
        while (offset < BLOCK_SIZE && entry->rec_len != 0){
            uint32_t entry_total_size = sizeof(struct EXT2DirectoryEntry) + entry->name_len;
            if (bytes_written + entry_total_size > max_output_size){
                buffer_full = true;
                break;
            }

            if (entry->inode != 0){
                char *entry_name_source = (char *)entry + sizeof(struct EXT2DirectoryEntry);
                bool is_system_entry = 
                    (entry->name_len == 1 && entry_name_source[0] == '.') || 
                    (entry->name_len == 2 && entry_name_source[0] == '.' && entry_name_source[1] == '.');
                if (!is_system_entry) {
                    memcpy(output_ptr, entry, sizeof(struct EXT2DirectoryEntry));
                    output_ptr += sizeof(struct EXT2DirectoryEntry);
                    bytes_written += sizeof(struct EXT2DirectoryEntry);
                    memcpy(output_ptr, entry_name_source, entry->name_len);
                    output_ptr += entry->name_len;
                    bytes_written += entry->name_len;
                }
            }

            if (offset + entry->rec_len > BLOCK_SIZE) return 2;
            offset += entry->rec_len;
            entry = (struct EXT2DirectoryEntry *)((uint8_t *)entry + entry->rec_len);
        }
        if (buffer_full) break;
    }
    return 0;
}

int8_t read(struct EXT2DriverRequest request){
    struct EXT2Inode directory;
    struct EXT2Inode file;
    uint32_t target_inode_num = 0;
    struct BlockBuffer buffer;
    struct EXT2DirectoryEntry *entry;
    bool found_target_flag = false;

    if (request.parent_inode == 0) return 3;
    uint32_t bgd_index = inode_to_bgd(request.parent_inode);
    uint32_t local_index = inode_to_local(request.parent_inode);
    uint32_t inode_table_start_block = bgd_table.table[bgd_index].bg_inode_table;
    uint32_t inode_block_offset = local_index / INODES_PER_TABLE;
    uint32_t inode_block = inode_table_start_block + inode_block_offset;
    uint32_t offset = (local_index % INODES_PER_TABLE) * INODE_SIZE;
    uint8_t inode_table_block[BLOCK_SIZE];
    read_blocks(inode_table_block,inode_block,1);
    memcpy(&directory, inode_table_block + offset, INODE_SIZE);
    if ((directory.i_mode == 0) || !(directory.i_mode & EXT2_S_IFDIR)) return 4;

    for (int i = 0; i < 12 && directory.i_block[i] != 0 && !found_target_flag; i++) {
        uint32_t block_addr = directory.i_block[i];
        uint8_t buffer[BLOCK_SIZE];
        read_blocks(buffer, block_addr, 1);

        uint32_t offset = 0;
        entry = (struct EXT2DirectoryEntry *)buffer;

        while (offset < BLOCK_SIZE && entry->rec_len != 0) {
            if (entry->rec_len < sizeof(struct EXT2DirectoryEntry) ||
                offset + entry->rec_len > BLOCK_SIZE) {
                break; 
            }

            if (entry->inode != 0 && entry->name_len == request.name_len) {
                char *entry_name = (char *)entry + sizeof(struct EXT2DirectoryEntry);

                bool names_match = true;
                for (uint8_t j = 0; j < entry->name_len; j++) {
                    if (entry_name[j] != request.name[j]) {
                        names_match = false;
                        break;
                    }
                }

                if (names_match) {
                    target_inode_num = entry->inode;
                    found_target_flag = true;
                    break;
                }
            }

            offset += entry->rec_len;
            entry = (struct EXT2DirectoryEntry *)((uint8_t *)entry + entry->rec_len);
        }

        if (found_target_flag) break;
    }

    if (target_inode_num == 0) return 3;

    bgd_index = inode_to_bgd(target_inode_num);
    local_index = inode_to_local(target_inode_num);
    inode_table_start_block = bgd_table.table[bgd_index].bg_inode_table;
    inode_block_offset = local_index / INODES_PER_TABLE;
    inode_block = inode_table_start_block + inode_block_offset;
    offset = (local_index % INODES_PER_TABLE) * INODE_SIZE;
    read_blocks(inode_table_block,inode_block,1);
    memcpy(&file, inode_table_block + offset, INODE_SIZE);
    
    if (file.i_mode == 0) return -1;

    if (file.i_mode & EXT2_FT_DIR) return 1;

    if (file.i_size > request.buffer_size) return 2;

    uint32_t total_read = 0;
    uint32_t bytes_remaining = file.i_size;
    uint32_t level_1_addrs[BLOCK_SIZE / sizeof(uint32_t)];
    uint32_t level_2_addrs[BLOCK_SIZE / sizeof(uint32_t)];
    uint32_t level_3_addrs[BLOCK_SIZE / sizeof(uint32_t)];
    uint32_t block_address;

    //direct block
    for(int i = 0; i < 12; i++){
        block_address = file.i_block[i];
        if (block_address == 0 || bytes_remaining == 0) break;
        uint32_t bytes_to_copy = (bytes_remaining > BLOCK_SIZE) ? BLOCK_SIZE : bytes_remaining;
        read_blocks(&buffer, block_address, 1);
        memcpy((uint8_t*)request.buf+total_read, &buffer, bytes_to_copy);
        total_read += bytes_to_copy;
        bytes_remaining -= bytes_to_copy;
    }

    //single-indirect block
    block_address = file.i_block[12];
    read_blocks(level_1_addrs, block_address, 1);
    for(uint32_t i = 0; i < (BLOCK_SIZE/sizeof(uint32_t)); i++){
        block_address = level_1_addrs[i];
        if (block_address == 0 || bytes_remaining == 0) break;
        uint32_t bytes_to_copy = (bytes_remaining > BLOCK_SIZE) ? BLOCK_SIZE : bytes_remaining;
        read_blocks(&buffer, block_address, 1);
        memcpy((uint8_t*)request.buf+total_read, &buffer, bytes_to_copy);
        total_read += bytes_to_copy;
        bytes_remaining -= bytes_to_copy;
    }

    //double-indirect block
    block_address = file.i_block[13];
    read_blocks(level_2_addrs, block_address, 1);
    for(uint32_t i = 0; i < (BLOCK_SIZE/sizeof(uint32_t)); i++){
        block_address = level_2_addrs[i];
        if (block_address == 0 || bytes_remaining == 0) break;
        read_blocks(level_1_addrs, block_address, 1);
        for(uint32_t j = 0; j < (BLOCK_SIZE/sizeof(uint32_t)); j++){
            block_address = level_1_addrs[j];
            if (block_address == 0 || bytes_remaining == 0) break;
            uint32_t bytes_to_copy = (bytes_remaining > BLOCK_SIZE) ? BLOCK_SIZE : bytes_remaining;
            read_blocks(&buffer, block_address, 1);
            memcpy((uint8_t*)request.buf+total_read, &buffer, bytes_to_copy);
            total_read += bytes_to_copy;
            bytes_remaining -= bytes_to_copy;
        }
    }

    //triple-indirect block
    block_address = file.i_block[14];
    read_blocks(level_3_addrs, block_address, 1);
    for(uint32_t i = 0; i < (BLOCK_SIZE/sizeof(uint32_t)); i++){
        block_address = level_3_addrs[i];
        if (block_address == 0 || bytes_remaining == 0) break;
        read_blocks(level_2_addrs, block_address, 1);
        for(uint32_t j = 0; j < (BLOCK_SIZE/sizeof(uint32_t)); j++){
            block_address = level_2_addrs[j];
            if (block_address == 0 || bytes_remaining == 0) break;
            read_blocks(level_1_addrs, block_address, 1);
            for(uint32_t k = 0; k < (BLOCK_SIZE/sizeof(uint32_t)); k++){
                block_address = level_1_addrs[k];
                if (block_address == 0 || bytes_remaining == 0) break;
                uint32_t bytes_to_copy = (bytes_remaining > BLOCK_SIZE) ? BLOCK_SIZE : bytes_remaining;
                read_blocks(&buffer, block_address, 1);
                memcpy((uint8_t*)request.buf+total_read, &buffer, bytes_to_copy);
                total_read += bytes_to_copy;
                bytes_remaining -= bytes_to_copy;
            }
        }
    }

    if (total_read != file.i_size) return -1;
    return 0;
}

int8_t write(struct EXT2DriverRequest *request){
    struct EXT2Inode directory;
    struct EXT2Inode new_inode;
    struct BlockBuffer buffer;
    bool found_target_flag = false;

    if (request->parent_inode == 0) return 2;
    uint32_t bgd_index = inode_to_bgd(request->parent_inode);
    uint32_t local_index = inode_to_local(request->parent_inode);
    uint32_t inode_table_start_block = bgd_table.table[bgd_index].bg_inode_table;
    uint32_t inode_block_offset = local_index / INODES_PER_TABLE;
    uint32_t inode_block = inode_table_start_block + inode_block_offset;
    uint32_t offset = (local_index % INODES_PER_TABLE) * INODE_SIZE;
    uint8_t inode_table_block[BLOCK_SIZE];
    read_blocks(inode_table_block,inode_block,1);
    memcpy(&directory, inode_table_block + offset, INODE_SIZE);
    if ((directory.i_mode == 0) || !(directory.i_mode & EXT2_S_IFDIR)) return 2;
    
        for (int i = 0; i < 12 && directory.i_block[i] != 0 && !found_target_flag; i++) {
        uint32_t block_addr = directory.i_block[i];
        uint8_t buffer[BLOCK_SIZE];
        read_blocks(buffer, block_addr, 1);

        uint32_t offset = 0;
        struct EXT2DirectoryEntry *entry = (struct EXT2DirectoryEntry *)buffer;

        while (offset < BLOCK_SIZE && entry->rec_len != 0) {
            if (entry->rec_len < sizeof(struct EXT2DirectoryEntry) ||
                offset + entry->rec_len > BLOCK_SIZE) {
                break; 
            }
            if (entry->inode != 0 && entry->name_len == request->name_len) {
                char *entry_name = (char *)entry + sizeof(struct EXT2DirectoryEntry);

                bool names_match = true;
                for (uint8_t j = 0; j < entry->name_len; j++) {
                    if (entry_name[j] != request->name[j]) {
                        names_match = false;
                        break;
                    }
                }

                if (names_match) {
                    found_target_flag = true;
                    break;
                }
            }

            offset += entry->rec_len;
            entry = (struct EXT2DirectoryEntry *)((uint8_t *)entry + entry->rec_len);
        }

        if (found_target_flag) break;
    }

    if (found_target_flag) return 1;

    uint32_t new_inode_address = allocate_node();
    if (new_inode_address == 0) return -1;

    uint32_t new_bgd_index = inode_to_bgd(new_inode_address);

    memset(&new_inode, 0, sizeof(new_inode));
    
    if (!request->is_directory){
        new_inode.i_mode = EXT2_S_IFREG;
        new_inode.i_size = request->buffer_size;
        new_inode.i_blocks = (request->buffer_size + BLOCK_SIZE - 1) / BLOCK_SIZE;
        allocate_node_blocks(request->buf, &new_inode, new_bgd_index);
        read_blocks(&buffer, directory.i_block[0], 1);
        uint32_t file_offset = get_dir_first_child_offset(&buffer);
        struct EXT2DirectoryEntry *file_entry = get_directory_entry(&buffer, file_offset);
        
        if(file_entry->inode == 0){
            file_entry->inode = new_inode_address;
            file_entry->file_type = EXT2_FT_REG_FILE;
            file_entry->name_len = request->name_len;
            file_entry->rec_len = get_entry_record_len(request->name_len);
            memcpy(get_entry_name(file_entry), request->name, file_entry->name_len);
        } else {
            while(file_entry->inode != 0){
                file_entry = get_next_directory_entry(file_entry);
            }
            file_entry->inode = new_inode_address;
            file_entry->file_type = EXT2_FT_REG_FILE;
            file_entry->name_len = request->name_len;
            file_entry->rec_len = get_entry_record_len(request->name_len);
            memcpy(get_entry_name(file_entry), request->name, file_entry->name_len);
        }
        write_blocks(&buffer, directory.i_block[0], 1);

    } else {
        new_inode.i_mode = EXT2_S_IFDIR;
        new_inode.i_size = BLOCK_SIZE;
        uint32_t dir_data_block = allocate_block(new_bgd_index);
        new_inode.i_block[0] = dir_data_block;
        init_directory_table(&new_inode, new_inode_address, request->parent_inode);
    }

    write_blocks(&new_inode, new_inode_address, 1);
    return 0;
}

int8_t delete(struct EXT2DriverRequest request){
    struct EXT2Inode directory;
    struct EXT2Inode file;
    struct EXT2DirectoryEntry *entry;
    uint32_t target_inode_num = 0;
    bool found_target_flag = false;

    if (request.parent_inode == 0) return 3;
    uint32_t bgd_index = inode_to_bgd(request.parent_inode);
    uint32_t local_index = inode_to_local(request.parent_inode);
    uint32_t inode_table_start_block = bgd_table.table[bgd_index].bg_inode_table;
    uint32_t inode_block_offset = local_index / INODES_PER_TABLE;
    uint32_t inode_block = inode_table_start_block + inode_block_offset;
    uint32_t offset = (local_index % INODES_PER_TABLE) * INODE_SIZE;
    uint8_t inode_table_block[BLOCK_SIZE];
    read_blocks(inode_table_block,inode_block,1);
    memcpy(&directory, inode_table_block + offset, INODE_SIZE);
    if ((directory.i_mode == 0) || !(directory.i_mode & EXT2_S_IFDIR)) return 3;

        for (int i = 0; i < 12 && directory.i_block[i] != 0 && !found_target_flag; i++) {
        uint32_t block_addr = directory.i_block[i];
        uint8_t buffer[BLOCK_SIZE];
        read_blocks(buffer, block_addr, 1);

        uint32_t offset = 0;
        entry = (struct EXT2DirectoryEntry *)buffer;

        while (offset < BLOCK_SIZE && entry->rec_len != 0) {
            if (entry->rec_len < sizeof(struct EXT2DirectoryEntry) ||
                offset + entry->rec_len > BLOCK_SIZE) {
                break; 
            }

            if (entry->inode != 0 && entry->name_len == request.name_len) {
                char *entry_name = (char *)entry + sizeof(struct EXT2DirectoryEntry);

                bool names_match = true;
                for (uint8_t j = 0; j < entry->name_len; j++) {
                    if (entry_name[j] != request.name[j]) {
                        names_match = false;
                        break;
                    }
                }

                if (names_match) {
                    target_inode_num = entry->inode;
                    found_target_flag = true;
                    break;
                }
            }

            offset += entry->rec_len;
            entry = (struct EXT2DirectoryEntry *)((uint8_t *)entry + entry->rec_len);
        }

        if (found_target_flag) break;
    }
    
    if (!found_target_flag) return 1;

    bgd_index = inode_to_bgd(target_inode_num);
    local_index = inode_to_local(target_inode_num);
    inode_table_start_block = bgd_table.table[bgd_index].bg_inode_table;
    inode_block_offset = local_index / INODES_PER_TABLE;
    inode_block = inode_table_start_block + inode_block_offset;
    offset = (local_index % INODES_PER_TABLE) * INODE_SIZE;
    read_blocks(inode_table_block,inode_block,1);
    memcpy(&file, inode_table_block + offset, INODE_SIZE);

    deallocate_blocks(&file, file.i_blocks);
    deallocate_node(target_inode_num);
    entry->inode = 0;
    return 0;
}

uint32_t allocate_block(uint32_t preferred_bgd) {
    uint32_t bgd_index = preferred_bgd;
    uint8_t block_bitmap[BLOCK_SIZE];
    int local_block_index = -1;
    bool block_found = false;
    
    for (uint32_t i = 0; i < GROUPS_COUNT; i++) {
        bgd_index = (preferred_bgd + i) % GROUPS_COUNT;

        if (bgd_table.table[bgd_index].bg_free_blocks_count == 0) {
            continue;
        }

        uint32_t bitmap_addr = bgd_table.table[bgd_index].bg_block_bitmap;
        read_blocks(block_bitmap, bitmap_addr, 1);
        
        for (uint32_t byte_offset = 0; byte_offset < BLOCK_SIZE; byte_offset++) { 
            if (block_bitmap[byte_offset] == 0xFF) {
                continue;
            }
            
            for (int bit_offset = 0; bit_offset < 8; bit_offset++) {
                if (!((block_bitmap[byte_offset] >> bit_offset) & 0x01)) {
                    local_block_index = (byte_offset * 8) + bit_offset;
                    block_found = true; 
                }
                if (block_found) break;
            }
            if (block_found) break;
        }
        if (block_found) break;
    }

    if (local_block_index == -1) {
        return 0; 
    }
    
    uint32_t byte_offset = local_block_index / 8;
    uint32_t bit_offset = local_block_index % 8;
    block_bitmap[byte_offset] |= (1 << bit_offset); 
    
    uint32_t final_bitmap_addr = bgd_table.table[bgd_index].bg_block_bitmap;
    write_blocks(block_bitmap, final_bitmap_addr, 1);
    
    bgd_table.table[bgd_index].bg_free_blocks_count--;
    superblock.s_free_blocks_count--;
    
    uint32_t global_block_addr = (bgd_index * BLOCKS_PER_GROUP) + local_block_index;

    bgd_table.table[bgd_index].bg_free_blocks_count--;
    superblock.s_free_blocks_count--;
    
    return global_block_addr;
}

uint32_t allocate_node(void){
    uint8_t inode_bitmap_buffer[BLOCK_SIZE];
    uint32_t new_inode_num = 0;
    uint32_t target_bgd_index = 0;
    bool inode_found = false;

    if (superblock.s_free_inodes_count == 0) return 0;
    for (uint32_t bgd_index = 0; bgd_index < GROUPS_COUNT; bgd_index++){
        struct EXT2BlockGroupDescriptor *bgd = &bgd_table.table[bgd_index];
        if (bgd->bg_free_inodes_count == 0) continue;
        uint32_t bitmap_block_address = bgd->bg_inode_bitmap;
        read_blocks(inode_bitmap_buffer, bitmap_block_address, 1);
        
        uint32_t bitmap_size_bytes = INODES_PER_GROUP/8;
        if (bitmap_size_bytes > BLOCK_SIZE) bitmap_size_bytes = BLOCK_SIZE;

        for(uint32_t byte_index = 0; byte_index < bitmap_size_bytes; byte_index++){
            uint32_t current_byte = inode_bitmap_buffer[byte_index];
            if (current_byte != 0xFF){
                for(uint32_t bit_index = 0; bit_index < 8; bit_index++){
                    if(!(current_byte & (1 << bit_index))){
                        uint32_t local_index = (byte_index*8) + bit_index;
                        new_inode_num = (bgd_index * INODES_PER_GROUP) + local_index + 1;
                        inode_bitmap_buffer[byte_index] |= (1 << bit_index);
                        target_bgd_index = bgd_index;
                        inode_found = true;
                        break;
                    }
                    if (inode_found) break;
                }
            }
            if (inode_found) break;
        }
        if (inode_found) break;
    }

    if (new_inode_num == 0) return 0;

    write_blocks(inode_bitmap_buffer, bgd_table.table[target_bgd_index].bg_inode_bitmap, 1);

    superblock.s_free_inodes_count--;
    bgd_table.table[target_bgd_index].bg_free_inodes_count--;
    size_t table_size = sizeof(struct EXT2BlockGroupDescriptor)*GROUPS_COUNT;
    uint8_t blocks_needed = (table_size+BLOCK_SIZE-1) / BLOCK_SIZE;
    
    write_blocks(&superblock, 1, 1);
    write_blocks(&bgd_table, 2, blocks_needed);

    return new_inode_num;
}

void deallocate_node(uint32_t inode){
    uint32_t bgd_index = inode_to_bgd(inode);
    uint32_t local_index = inode_to_local(inode);

    uint32_t inode_table_start_block = bgd_table.table[bgd_index].bg_inode_table;
    uint32_t block_offset = local_index / (BLOCK_SIZE / INODE_SIZE);
    uint32_t inode_disk_address = inode_table_start_block + block_offset;
    
    struct EXT2Inode current_inode;

    read_blocks(&current_inode, inode_disk_address, 1);

    memset(current_inode.i_block, 0, sizeof(current_inode.i_block));

    write_blocks(&current_inode, inode_disk_address, 1);

    uint32_t bitmap_addr = bgd_table.table[bgd_index].bg_inode_bitmap;
    uint8_t inode_bitmap[BLOCK_SIZE];

    uint32_t byte_offset = local_index / 8;
    uint32_t bit_offset = local_index % 8;

    inode_bitmap[byte_offset] |= (1 << bit_offset);
    bgd_table.table[bgd_index].bg_free_inodes_count++;
    superblock.s_free_inodes_count++;

    write_blocks(inode_bitmap, bitmap_addr, 1);
}

void deallocate_blocks(void *loc, uint32_t blocks){
    uint32_t *inode_pointers = (uint32_t*)loc;
    struct BlockBuffer current_bitmap;
    uint32_t last_bgd_index = 0;
    bool bgd_loaded = false;
    
    for(int i = 0; i < 12 && blocks > 0; i++){
        if(inode_pointers[i] == 0) continue;
        deallocate_block(&inode_pointers[i], 1, &current_bitmap, 1, &last_bgd_index, bgd_loaded);
        blocks--;
        inode_pointers[i] = 0;
        bgd_loaded = true;
    }

    for(int i = 12; i < 15; i++){
        if(inode_pointers[i] == 0) continue;
        uint32_t depth = i-10;
        deallocate_block(&inode_pointers[i], blocks, &current_bitmap, depth, &last_bgd_index, bgd_loaded);
        bgd_loaded = true;
    }

    if (bgd_loaded) {
        uint32_t last_bitmap_addr = bgd_table.table[last_bgd_index].bg_block_bitmap;
        write_blocks(&current_bitmap, last_bitmap_addr, 1);
    }

    size_t table_size = sizeof(struct EXT2BlockGroupDescriptor)*GROUPS_COUNT;
    uint8_t blocks_needed = (table_size+BLOCK_SIZE-1) / BLOCK_SIZE;
    write_blocks(&superblock, 1, 1);
    write_blocks(&bgd_table, 2, blocks_needed);
}

uint32_t deallocate_block(
    uint32_t *locations, 
    uint32_t blocks, 
    struct BlockBuffer *bitmap, 
    uint32_t depth, 
    uint32_t *last_bgd, 
    bool bgd_loaded)
{
    uint32_t next_level_addresses[BLOCK_SIZE/sizeof(uint32_t)];

    for (uint32_t i = 0; i < (BLOCK_SIZE/sizeof(uint32_t)) && blocks > 0; i++) {
        uint32_t block_addr = locations[i];
        if (block_addr == 0) continue;

        uint32_t current_bgd_index = block_addr/BLOCKS_PER_GROUP;

        if (bgd_loaded && current_bgd_index != *last_bgd) {
            uint32_t old_bitmap_addr = bgd_table.table[*last_bgd].bg_block_bitmap;
            write_blocks(bitmap, old_bitmap_addr, 1);

            uint32_t new_bitmap_addr = bgd_table.table[current_bgd_index].bg_block_bitmap;
            read_blocks(bitmap, new_bitmap_addr, 1);

            *last_bgd = current_bgd_index;
        } else if (!bgd_loaded) {
            uint32_t bitmap_addr = bgd_table.table[current_bgd_index].bg_block_bitmap;
            read_blocks(bitmap, bitmap_addr, 1);
            *last_bgd = current_bgd_index;
            bgd_loaded = true;
        }
        
        if (depth > 1) {
            read_blocks(next_level_addresses, block_addr, 1);

            *last_bgd = deallocate_block(next_level_addresses, blocks, bitmap, depth - 1, last_bgd, bgd_loaded);
        } 
        
        uint32_t local_block_index = block_addr % BLOCKS_PER_GROUP;
        uint32_t byte_offset = local_block_index / 8;
        uint32_t bit_offset = local_block_index % 8;
        uint8_t mask = ~(1 << bit_offset);
        bitmap->buf[byte_offset] &= mask;
        
        locations[i] = 0; 
        blocks--;
        
        superblock.s_free_blocks_count++;
        bgd_table.table[*last_bgd].bg_free_blocks_count++;
    }
    return *last_bgd;
}

void allocate_node_blocks(void *ptr, struct EXT2Inode *node, uint32_t prefered_bgd){
    uint32_t blocks_to_allocate = node->i_blocks;
    uint32_t blocks_allocated = 0;
    uint32_t *data = (uint32_t *)ptr;
    uint32_t block_address;

    for(int i = 0; i < 12 && blocks_allocated < blocks_to_allocate; i++){
        block_address = allocate_block(prefered_bgd);
        node->i_block[i] = block_address;
        write_blocks(data, block_address, 1);
        data += BLOCK_SIZE/sizeof(uint32_t);
        blocks_allocated++;
    }

    if (blocks_allocated == blocks_to_allocate) {
        size_t table_size = sizeof(struct EXT2BlockGroupDescriptor)*GROUPS_COUNT;
        uint32_t blocks_needed = (table_size + BLOCK_SIZE - 1) / BLOCK_SIZE;
        write_blocks(&superblock, 1, 1);
        write_blocks(&bgd_table, 2, blocks_needed);
        return;
    }

    if (node->i_block[12] == 0) node->i_block[12] = allocate_block(prefered_bgd);
    uint32_t single_indirect_block[BLOCK_SIZE/sizeof(uint32_t)];
    read_blocks(single_indirect_block, node->i_block[12], 1);

    for(uint32_t i = 0; i < (BLOCK_SIZE/sizeof(uint32_t)) && blocks_allocated < blocks_to_allocate; i++){
        block_address = allocate_block(prefered_bgd);
        single_indirect_block[i] = block_address;
        write_blocks(data, block_address, 1);   
        data += BLOCK_SIZE/sizeof(uint32_t);
        blocks_allocated++;
    }

    write_blocks(single_indirect_block, node->i_block[12], 1);

    if (blocks_allocated == blocks_to_allocate) {
        size_t table_size = sizeof(struct EXT2BlockGroupDescriptor)*GROUPS_COUNT;
        uint32_t blocks_needed = (table_size + BLOCK_SIZE - 1) / BLOCK_SIZE;
        write_blocks(&superblock, 1, 1);
        write_blocks(&bgd_table, 2, blocks_needed);
        return;
    }

    if (node->i_block[13] == 0) node->i_block[13] = allocate_block(prefered_bgd);
    uint32_t double_indirect_block[BLOCK_SIZE/sizeof(uint32_t)];
    read_blocks(double_indirect_block, node->i_block[13], 1);

    for(uint32_t i = 0; i < (BLOCK_SIZE/sizeof(uint32_t)) && blocks_allocated < blocks_to_allocate; i++){
        block_address = allocate_block(prefered_bgd);
        if (double_indirect_block[i] == 0) {
            double_indirect_block[i] = allocate_block(prefered_bgd);
        }
        uint32_t current_single_indirect[BLOCK_SIZE/sizeof(uint32_t)];
        read_blocks(current_single_indirect, double_indirect_block[i], 1);

        for(uint32_t j = 0; j < (BLOCK_SIZE/sizeof(uint32_t)) && blocks_allocated < blocks_to_allocate; j++){
            if (current_single_indirect[j] != 0) continue; 
            uint32_t new_block_addr = allocate_block(prefered_bgd);
            current_single_indirect[j] = new_block_addr;
            write_blocks(data, new_block_addr, 1);
            data += BLOCK_SIZE / sizeof(uint32_t);
            blocks_allocated++;
        }

        write_blocks(current_single_indirect, double_indirect_block[i], 1);
    }
    write_blocks(double_indirect_block, node->i_block[13], 1);

    size_t table_size = sizeof(struct EXT2BlockGroupDescriptor)*GROUPS_COUNT;
    uint32_t blocks_needed = (table_size + BLOCK_SIZE - 1) / BLOCK_SIZE;
    write_blocks(&superblock, 1, 1);
    write_blocks(&bgd_table, 2, blocks_needed);
}

void sync_node(struct EXT2Inode *node, uint32_t inode){
    uint32_t bgd_index = inode_to_bgd(inode);
    uint32_t local_index = inode_to_local(inode);
    uint32_t inode_table_start_block = bgd_table.table[bgd_index].bg_inode_table;
    uint32_t inode_block_offset = local_index / INODES_PER_TABLE;
    uint32_t inode_block = inode_table_start_block + inode_block_offset;
    uint32_t offset = (local_index % INODES_PER_TABLE) * INODE_SIZE;
    uint8_t inode_table_block[BLOCK_SIZE];
    read_blocks(inode_table_block, inode_block, 1);
    memcpy(inode_table_block + offset, node, INODE_SIZE);
    write_blocks(inode_table_block, inode_block, 1);
}