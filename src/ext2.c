#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/stdlib/string.h"
#include "header/filesystem/ext2.h"
#include "header/driver/disk.h"
#include "header/text/kprintf.h"

static struct EXT2Superblock superblock;
static struct EXT2BlockGroupDescriptorTable bgd_table;
static struct BlockBuffer navigation_buf;

const uint8_t fs_signature[BLOCK_SIZE] = {
    'C', 'o', 'u', 'r', 's', 'e', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ',  ' ',
    'D', 'e', 's', 'i', 'g', 'n', 'e', 'd', ' ', 'b', 'y', ' ', ' ', ' ', ' ',  ' ',
    'L', 'a', 'b', ' ', 'S', 'i', 's', 't', 'e', 'r', ' ', 'I', 'T', 'B', ' ',  ' ',
    'M', 'a', 'd', 'e', ' ', 'w', 'i', 't', 'h', ' ', '<', '3', ' ', ' ', ' ',  ' ',
    '-', '-', '-', '-', '-', '-', '-', '-', '-', '-', '-', '2', '0', '2', '5', '\n',
    [BLOCK_SIZE-2] = 'O',
    [BLOCK_SIZE-1] = 'k',
};

// Buffers for FS Table Operations (Indirect blocks)
static uint32_t fs_table_buf_1[BLOCK_ADDRESS_PER_BLOCK];
static uint32_t fs_table_buf_2[BLOCK_ADDRESS_PER_BLOCK];

bool write_to_disk(const void *src, uint32_t lba, size_t size) {
    if (size == 0) return false;

    const uint8_t *ptr = src;
    struct BlockBuffer buf;
    size_t remaining = size;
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
    size_t remaining = size;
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
    uint16_t len = sizeof(struct EXT2DirectoryEntry) + name_len;
    return (len + 3) & ~3;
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
    struct BlockBuffer buffer;
    memset(&buffer, 0, sizeof(buffer));

    struct EXT2DirectoryEntry *self=get_directory_entry(&buffer, 0);
    self->inode = inode;
    self->file_type=EXT2_FT_DIR;
    self->name_len=1;
    self->rec_len=get_entry_record_len(self->name_len);
    memcpy(get_entry_name(self),".",self->name_len);

    struct EXT2DirectoryEntry *parent=get_next_directory_entry(self);
    parent->inode = parent_inode;   
    parent->file_type=EXT2_FT_DIR;
    parent->name_len=2;
    parent->rec_len=BLOCK_SIZE-self->rec_len;
    memcpy(get_entry_name(parent),"..",parent->name_len);

    write_blocks(&buffer, node->i_block[0], 1);
}

bool is_empty_storage(void){
    uint8_t boot_sector[BLOCK_SIZE];
    read_blocks(boot_sector,0,1);
    if(memcmp(boot_sector,fs_signature,sizeof(fs_signature)) == 0) {
        return false;
    } else {
        return true;
    }
}

void create_ext2(void){
    if(!write_to_disk(fs_signature, 0, sizeof(fs_signature))) return;

    memset(&superblock,0,sizeof(superblock));

    superblock.s_inodes_count = INODES_PER_GROUP * GROUPS_COUNT;
    superblock.s_blocks_count = BLOCKS_PER_GROUP * GROUPS_COUNT;
    superblock.s_r_blocks_count = 0;
    superblock.s_free_blocks_count = superblock.s_blocks_count-(5+INODES_TABLE_BLOCK_COUNT);
    superblock.s_free_inodes_count = superblock.s_inodes_count-2;
    superblock.s_first_data_block = 21;
    superblock.s_first_ino = 1;
    superblock.s_blocks_per_group = BLOCKS_PER_GROUP;
    superblock.s_frags_per_group = BLOCKS_PER_GROUP;
    superblock.s_inodes_per_group = INODES_PER_GROUP;
    superblock.s_magic = EXT2_SUPER_MAGIC;
    superblock.s_prealloc_blocks = 0;
    superblock.s_prealloc_dir_blocks = 0;
    if(!write_to_disk(&superblock, 1, sizeof(superblock))) return;

    struct BlockBuffer block_bitmap;
    struct BlockBuffer inode_bitmap;
    struct EXT2InodeTable inode_table;

    for(uint32_t i = 0; i < GROUPS_COUNT; i++){
        if (i == 0) {
            memset(&bgd_table,0,sizeof(bgd_table));
            bgd_table.table[i].bg_block_bitmap = 3;
            bgd_table.table[i].bg_inode_bitmap = 4;
            bgd_table.table[i].bg_inode_table = 5;
            bgd_table.table[i].bg_free_blocks_count = BLOCKS_PER_GROUP-(5+INODES_TABLE_BLOCK_COUNT);
            bgd_table.table[i].bg_free_inodes_count = INODES_PER_GROUP-2;
            bgd_table.table[i].bg_used_dirs_count = 1;

            memset(&block_bitmap,0,sizeof(block_bitmap));
            block_bitmap.buf[0] = 0xFF;
            block_bitmap.buf[1] = 0xFF;
            block_bitmap.buf[2] = 0x1F;
            block_bitmap.buf[2] |= 0x20;

            memset(&inode_bitmap,0,sizeof(inode_bitmap));
            inode_bitmap.buf[0] = 0x3; 

            if(!write_to_disk(&block_bitmap, 3, sizeof(block_bitmap))) return;
            if(!write_to_disk(&inode_bitmap, 4, sizeof(inode_bitmap))) return;

            memset(&block_bitmap, 0, sizeof(block_bitmap));
            memset(&inode_bitmap, 0, sizeof(inode_bitmap));
            memset(&inode_table, 0, sizeof(inode_table));
        } else {
            uint32_t first_block_per_group = i*BLOCKS_PER_GROUP;
            bgd_table.table[i].bg_block_bitmap = first_block_per_group;
            bgd_table.table[i].bg_inode_bitmap = first_block_per_group + 1;
            bgd_table.table[i].bg_inode_table  = first_block_per_group + 2;
            bgd_table.table[i].bg_free_blocks_count = BLOCKS_PER_GROUP - (2 + INODES_TABLE_BLOCK_COUNT);
            bgd_table.table[i].bg_free_inodes_count = INODES_PER_GROUP;
            bgd_table.table[i].bg_used_dirs_count = 0;

            // Mark metadata blocks as used in bitmap for groups 1-15
            memset(&block_bitmap, 0, sizeof(block_bitmap));
            uint32_t metadata_blocks = 2 + INODES_TABLE_BLOCK_COUNT;
            for (uint32_t b = 0; b < metadata_blocks; b++) {
                block_bitmap.buf[b / 8] |= (1 << (b % 8));
            }

            if (!write_to_disk(&block_bitmap, bgd_table.table[i].bg_block_bitmap, sizeof(block_bitmap))) return;
            if (!write_to_disk(&inode_bitmap, bgd_table.table[i].bg_inode_bitmap, sizeof(inode_bitmap))) return;
            if (!write_to_disk(&inode_table, bgd_table.table[i].bg_inode_table, sizeof(inode_table))) return;
        }
    }
    if(!write_to_disk(&bgd_table, 2, sizeof(bgd_table))) return;

    struct EXT2Inode *root;
    memset(&inode_table, 0, sizeof(inode_table));
    if(!read_from_disk(&inode_table, 5, sizeof(inode_table))) return;
    root = &inode_table.table[1];
    memset(root, 0, sizeof(struct EXT2Inode));
    root->i_mode = EXT2_S_IFDIR;
    root->i_size = BLOCK_SIZE;
    root->i_blocks = 1;
    root->i_block[0] = superblock.s_first_data_block;
    init_directory_table(root, 2, 2);
    sync_node(root, 2);
}

void initialize_filesystem_ext2(void){
    if(is_empty_storage()) {
        create_ext2();
    } else {
        if(!read_from_disk(&superblock, 1, sizeof(superblock))) return;
        if(!read_from_disk(&bgd_table, 2, sizeof(bgd_table))) return;
    }
}

bool is_directory_empty(uint32_t inode) {
    struct EXT2Inode directory;
    struct BlockBuffer buffer;

    uint32_t bgd_index = inode_to_bgd(inode);
    uint32_t local_index = inode_to_local(inode);
    uint32_t inode_table_lba = bgd_table.table[bgd_index].bg_inode_table;

    struct EXT2InodeTable inode_table;
    memset(&inode_table, 0, sizeof(inode_table));
    if (!read_from_disk(&inode_table, inode_table_lba, sizeof(inode_table))) return false;

    memcpy(&directory, &inode_table.table[local_index], sizeof(directory));

    if (directory.i_blocks > 1) return false;

    read_blocks(&buffer, directory.i_block[0], 1);

    uint32_t offset = 0;
    uint32_t entry_count = 0;

    while (offset < BLOCK_SIZE) {
        struct EXT2DirectoryEntry *entry = (struct EXT2DirectoryEntry *) (buffer.buf + offset);

        if (entry->inode != 0)
            entry_count++;

        offset += entry->rec_len;
        if (entry->rec_len == 0) break; 
    }

    return (entry_count == 2);
}

uint32_t find_target_inode(struct EXT2Inode directory, struct EXT2DriverRequest *request){
    struct EXT2DirectoryEntry *entry;
    bool found_target = false;
    uint32_t target_inode = 0;

    for (int i = 0; i < 12 && !found_target; i++) {
        uint32_t block_address = directory.i_block[i];
        if (block_address == 0) continue;
        uint8_t buffer[BLOCK_SIZE];
        read_blocks(buffer, block_address, 1);
        uint32_t offset = 0;
        entry = (struct EXT2DirectoryEntry *)buffer;

        while (offset < BLOCK_SIZE && entry->rec_len != 0) {
            if (entry->rec_len < sizeof(struct EXT2DirectoryEntry) || offset + entry->rec_len > BLOCK_SIZE) break; 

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
                    target_inode = entry->inode;
                    found_target = true;
                    break;
                }
            }
            offset += entry->rec_len;
            entry = (struct EXT2DirectoryEntry *)((uint8_t *)entry + entry->rec_len);
        }
    }

    // single indirect
    if ((!found_target) && (directory.i_block[12] != 0)) {
        uint32_t direct_address[BLOCK_ADDRESS_PER_BLOCK];
        memset(direct_address, 0, sizeof(direct_address));
        if(!read_from_disk(&direct_address, directory.i_block[12], sizeof(direct_address))) return -1;

        for(uint32_t i = 0; i < BLOCK_ADDRESS_PER_BLOCK && !found_target; i++){
            uint32_t block_address = direct_address[i];
            if (block_address == 0) continue;
            uint8_t buffer[BLOCK_SIZE];
            read_blocks(buffer, block_address, 1);

            uint32_t offset = 0;
            entry = (struct EXT2DirectoryEntry *)buffer;

            while (offset < BLOCK_SIZE && entry->rec_len != 0) {
                if (entry->rec_len < sizeof(struct EXT2DirectoryEntry) || offset + entry->rec_len > BLOCK_SIZE) break; 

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
                        target_inode = entry->inode;
                        found_target = true;
                        break;
                    }
                }

                offset += entry->rec_len;
                entry = (struct EXT2DirectoryEntry *)((uint8_t *)entry + entry->rec_len);
            }
        }
    }

    // double-indirect
    if ((!found_target) && (directory.i_block[13] != 0)) {
        uint32_t indirect[BLOCK_SIZE];
        memset(&indirect, 0, BLOCK_SIZE);
        read_blocks(&indirect, directory.i_block[13], 1);
        for(uint32_t i = 0; i < BLOCK_ADDRESS_PER_BLOCK && indirect[i] != 0 && !found_target; i++){
            uint32_t direct[BLOCK_SIZE];
            memset(&direct, 0, BLOCK_SIZE);
            read_blocks(&direct, indirect[i], 1);
            for(uint32_t j = 0; j < BLOCK_ADDRESS_PER_BLOCK && direct[j] != 0 && !found_target; j++){
                uint32_t block_address = direct[j];
                uint8_t buffer[BLOCK_SIZE];
                read_blocks(buffer, block_address, 1);

                uint32_t offset = 0;
                entry = (struct EXT2DirectoryEntry *)buffer;

                while (offset < BLOCK_SIZE && entry->rec_len != 0) {
                    if (entry->rec_len < sizeof(struct EXT2DirectoryEntry) || offset + entry->rec_len > BLOCK_SIZE) break; 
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
                            target_inode = entry->inode;
                            found_target = true;
                            break;
                        }
                    }

                    offset += entry->rec_len;
                    entry = (struct EXT2DirectoryEntry *)((uint8_t *)entry + entry->rec_len);
                }
            }
        }
    }

    if (found_target) {
        return target_inode;
    } else {
        return 0;
    }
}

struct EXT2Inode find_inode_directory(uint32_t parent_inode){
    struct EXT2InodeTable inode_table;
    struct EXT2Inode parent;

    memset(&inode_table, 0, sizeof(inode_table));
    memset(&parent, 0, sizeof(parent));

    uint32_t bgd_index = inode_to_bgd(parent_inode);
    uint32_t local_index = inode_to_local(parent_inode);
    uint32_t inode_table_lba = bgd_table.table[bgd_index].bg_inode_table;
    if(!read_from_disk(&inode_table, inode_table_lba, sizeof(inode_table))) return parent;
    memcpy(&parent, &inode_table.table[local_index], INODE_SIZE);

    return parent;
}

uint32_t read_dir_to_buffer(uint32_t block_address, struct EXT2DriverRequest *request){
    struct BlockBuffer buffer;
    struct EXT2DirectoryEntry *entry;
    uint8_t *buf_ptr = request->buf;  
    uint32_t offset = 0;
    uint32_t total_bytes = 0;

    memset(&buffer, 0, BLOCK_SIZE);
    read_blocks(&buffer, block_address, 1);
    entry = get_directory_entry(&buffer, offset);

    while (offset < BLOCK_SIZE){
        if (entry->inode != 0) {
            if (total_bytes + entry->rec_len > request->buffer_size) break;
            memcpy(buf_ptr, entry, entry->rec_len);
            buf_ptr += entry->rec_len;
            total_bytes += entry->rec_len;
        }
        offset += entry->rec_len;
        entry = get_next_directory_entry(entry);
    }

    return total_bytes;
}

int8_t read_directory(struct EXT2DriverRequest *prequest){
    struct EXT2Inode parent;
    struct EXT2Inode directory;

    if (prequest->parent_inode == 0) 
        return 3;

    parent = find_inode_directory(prequest->parent_inode);

    if (parent.i_mode == 0) 
        return 3;

    if (parent.i_mode != EXT2_S_IFDIR) return 1;

    uint32_t target_inode_num = find_target_inode(parent, prequest);

    if (target_inode_num == 0) return 2;

    directory = find_inode_directory(target_inode_num);
    
    if (directory.i_mode == 0) return -1;

    if (directory.i_mode != EXT2_S_IFDIR) return 1;

    uint32_t read_bytes;
    uint32_t block_address;
    uint32_t bytes_remaining = directory.i_size;

    // direct
    for (uint32_t i = 0; i < 12  && directory.i_block[i] != 0 && bytes_remaining > 0; i++){
        block_address = directory.i_block[i];
        read_bytes = read_dir_to_buffer(block_address, prequest);
        prequest->buf += read_bytes;
        bytes_remaining -= read_bytes;
    }

    // single indirect
    if (bytes_remaining > 0 && directory.i_block[12] != 0) {
        uint32_t direct[BLOCK_ADDRESS_PER_BLOCK];
        memset(&direct, 0, BLOCK_SIZE);
        read_blocks(&direct, directory.i_block[12], 1);
        for(uint32_t i = 0; i < BLOCK_ADDRESS_PER_BLOCK && direct[i] != 0 && bytes_remaining > 0; i++){
            block_address = direct[i];
            read_bytes = read_dir_to_buffer(block_address, prequest);
            prequest->buf += read_bytes;
            bytes_remaining -= read_bytes;           
        }
    }

    // double indirect
    if (bytes_remaining > 0 && directory.i_block[13] != 0) {
        uint32_t indirect[BLOCK_ADDRESS_PER_BLOCK];
        memset(&indirect, 0, BLOCK_SIZE);
        read_blocks(&indirect, directory.i_block[13], 1);
        for(uint32_t i = 0; i < BLOCK_ADDRESS_PER_BLOCK && indirect[i] != 0 && bytes_remaining > 0; i++){
            uint32_t direct[BLOCK_ADDRESS_PER_BLOCK];
            memset(&direct, 0, BLOCK_SIZE);
            read_blocks(&direct, indirect[i], 1);
            for(uint32_t j = 0; j < BLOCK_ADDRESS_PER_BLOCK; j++){
                block_address = direct[j];
                read_bytes = read_dir_to_buffer(block_address, prequest);
                prequest->buf += read_bytes;
                bytes_remaining -= read_bytes;
            }
        }
    }

    if (bytes_remaining > 0) {
        return -1;
    } else {
        return 0;
    }
}

int8_t read(struct EXT2DriverRequest request){
    struct EXT2Inode parent;
    struct EXT2Inode file;
    struct BlockBuffer buffer;


    if (request.parent_inode == 0) return 3;

    parent = find_inode_directory(request.parent_inode);

    if ((parent.i_mode == 0) || !(parent.i_mode & EXT2_S_IFDIR)) return 4;

    uint32_t target_inode_num = find_target_inode(parent, &request);

    if (target_inode_num == 0) return 3;

    file = find_inode_directory(target_inode_num);
    
    if (file.i_mode == 0) return -1;

    if (file.i_mode == EXT2_FT_DIR) return 1;

    if (file.i_size > request.buffer_size) return 2;

    uint32_t total_read = 0;
    uint32_t bytes_remaining = file.i_size;
    
    static uint32_t level_1_addrs[BLOCK_ADDRESS_PER_BLOCK];
    static uint32_t level_2_addrs[BLOCK_ADDRESS_PER_BLOCK];
    static uint32_t level_3_addrs[BLOCK_ADDRESS_PER_BLOCK];
    uint32_t block_address;

    //direct
    for(int i = 0; i < 12; i++){
        block_address = file.i_block[i];
        if (block_address == 0 || bytes_remaining == 0) break;
        uint32_t bytes_to_copy = (bytes_remaining > BLOCK_SIZE) ? BLOCK_SIZE : bytes_remaining;
        memset(&buffer, 0, BLOCK_SIZE);
        read_blocks(&buffer, block_address, 1);
        memcpy((uint8_t*)request.buf+total_read, &buffer, bytes_to_copy);
        total_read += bytes_to_copy;
        bytes_remaining -= bytes_to_copy;
    }

    //single indirect
    if(bytes_remaining && file.i_block[12] != 0){
        block_address = file.i_block[12];
        memset(&level_1_addrs, 0, sizeof(level_1_addrs));
        read_blocks(level_1_addrs, block_address, 1);
        for(uint32_t i = 0; i < (BLOCK_SIZE/sizeof(uint32_t)); i++){
            block_address = level_1_addrs[i];
            if (block_address == 0 || bytes_remaining == 0) break;
            uint32_t bytes_to_copy = (bytes_remaining > BLOCK_SIZE) ? BLOCK_SIZE : bytes_remaining;
            memset(&buffer, 0, BLOCK_SIZE);
            read_blocks(&buffer, block_address, 1);
            memcpy((uint8_t*)request.buf+total_read, &buffer, bytes_to_copy);
            total_read += bytes_to_copy;
            bytes_remaining -= bytes_to_copy;
        }
    }

    //double indirect
    if(bytes_remaining && file.i_block[13] != 0){
        block_address = file.i_block[13];
        memset(&level_2_addrs, 0, sizeof(level_2_addrs));
        read_blocks(level_2_addrs, block_address, 1);
        for(uint32_t i = 0; i < (BLOCK_SIZE/sizeof(uint32_t)); i++){
            block_address = level_2_addrs[i];
            if (block_address == 0 || bytes_remaining == 0) break;
            memset(&level_1_addrs, 0, sizeof(level_1_addrs));
            read_blocks(level_1_addrs, block_address, 1);
            for(uint32_t j = 0; j < (BLOCK_SIZE/sizeof(uint32_t)); j++){
                block_address = level_1_addrs[j];
                if (block_address == 0 || bytes_remaining == 0) break;
                uint32_t bytes_to_copy = (bytes_remaining > BLOCK_SIZE) ? BLOCK_SIZE : bytes_remaining;
                memset(&buffer, 0, BLOCK_SIZE);
                read_blocks(&buffer, block_address, 1);
                memcpy((uint8_t*)request.buf+total_read, &buffer, bytes_to_copy);
                total_read += bytes_to_copy;
                bytes_remaining -= bytes_to_copy;
            }
        }
    }

    //triple indirect
    if(bytes_remaining && file.i_block[14] != 0){
        block_address = file.i_block[14];
        memset(level_3_addrs, 0, BLOCK_ADDRESS_PER_BLOCK * sizeof(uint32_t));
        read_blocks(level_3_addrs, block_address, 1);
        for(uint32_t i = 0; i < (BLOCK_SIZE/sizeof(uint32_t)); i++){
            block_address = level_3_addrs[i];
            if (block_address == 0 || bytes_remaining == 0) break;
            memset(&level_2_addrs, 0, sizeof(level_2_addrs));
            read_blocks(level_2_addrs, block_address, 1);
            for(uint32_t j = 0; j < (BLOCK_SIZE/sizeof(uint32_t)); j++){
                block_address = level_2_addrs[j];
                if (block_address == 0 || bytes_remaining == 0) break;
                memset(&level_1_addrs, 0, sizeof(level_1_addrs));
                read_blocks(level_1_addrs, block_address, 1);
                for(uint32_t k = 0; k < (BLOCK_SIZE/sizeof(uint32_t)); k++){
                    block_address = level_1_addrs[k];
                    if (block_address == 0 || bytes_remaining == 0) break;
                    uint32_t bytes_to_copy = (bytes_remaining > BLOCK_SIZE) ? BLOCK_SIZE : bytes_remaining;
                    memset(&buffer, 0, BLOCK_SIZE);
                    read_blocks(&buffer, block_address, 1);
                    memcpy((uint8_t*)request.buf+total_read, &buffer, bytes_to_copy);
                    total_read += bytes_to_copy;
                    bytes_remaining -= bytes_to_copy;
                }
            }
        }
    }

    kprintf("[READ] Finished. Total read: %d, Expected: %d\n", total_read, file.i_size);
    if (total_read != file.i_size) return -1;
    return 0;
}

int8_t add_directory_entry(uint32_t block_number, struct EXT2DriverRequest *request, uint32_t new_inode_number){
    struct BlockBuffer buffer;
    uint32_t needed = get_entry_record_len(request->name_len);

    if (block_number == 0) return -1;

    read_blocks(&buffer, block_number, 1);
    uint32_t offset = 0;

    while (offset < BLOCK_SIZE) {
        struct EXT2DirectoryEntry *entry = get_directory_entry(&buffer, offset);
        uint32_t entry_rec = entry->rec_len;
        if (entry_rec == 0) return -1;

        uint32_t free_space;
        uint32_t ideal = 0;

        if (entry->inode == 0) {
            free_space = entry_rec;
        } else {
            ideal = get_entry_record_len(entry->name_len);
            free_space = entry_rec - ideal;
        }

        if (free_space >= needed) {
            struct EXT2DirectoryEntry *new_entry;

            if (entry->inode == 0) {
                if (entry_rec > needed) {
                    new_entry = entry;
                    uint32_t leftover = entry_rec - needed;
                    new_entry->rec_len = needed;
                    struct EXT2DirectoryEntry *after = get_directory_entry(new_entry, needed);
                    after->inode = 0;
                    after->rec_len = leftover;
                    after->name_len = 0;
                    after->file_type = 0;
                } else new_entry = entry;
            } else {
                entry->rec_len = ideal;
                new_entry = get_directory_entry(entry, ideal);
                new_entry->rec_len = entry_rec - ideal;
            }
            new_entry->inode = new_inode_number;
            new_entry->name_len = request->name_len;
            new_entry->file_type = request->is_directory ? EXT2_FT_DIR : EXT2_FT_REG_FILE;
            memcpy(get_entry_name(new_entry), request->name, new_entry->name_len);
            write_blocks(&buffer, block_number, 1);
            return 0;
        }
        offset += entry_rec;
    }
    return -1;
}

int8_t write(struct EXT2DriverRequest *request){
    struct EXT2Inode parent;
    struct EXT2Inode new_inode;

    if (request->parent_inode == 0) return 2;

    parent = find_inode_directory(request->parent_inode);

    if ((parent.i_mode == 0) || !(parent.i_mode & EXT2_S_IFDIR)) return 2;
    
    uint32_t target_inode_num = find_target_inode(parent, request);

    if (target_inode_num != 0) return 1;

    uint32_t new_inode_number = allocate_node();

    if (new_inode_number == 0) return -1;

    uint32_t new_bgd_index = inode_to_bgd(new_inode_number);

    bool directory_finished = false;

    // direct
    for (uint32_t i = 0; i < 12 && !directory_finished; i++) {
        if (parent.i_block[i] == 0)
            parent.i_block[i] = allocate_block(new_bgd_index);

        if (add_directory_entry(parent.i_block[i], request, new_inode_number) == 0)
            directory_finished = true;
    }

    // single indirect
    if (!directory_finished) {
        if (parent.i_block[12] == 0)
            parent.i_block[12] = allocate_block(new_bgd_index);
        uint32_t single_indirect[BLOCK_ADDRESS_PER_BLOCK];
        read_blocks(single_indirect, parent.i_block[12], 1);

        for (uint32_t i = 0; i < BLOCK_ADDRESS_PER_BLOCK && !directory_finished; i++) {
            if (single_indirect[i] == 0)
                single_indirect[i] = allocate_block(new_bgd_index);

            if (add_directory_entry(single_indirect[i], request, new_inode_number) == 0) {
                directory_finished = true;
                write_blocks(single_indirect, parent.i_block[12], 1);
            }
        }
    }

    // double indirect
    if (!directory_finished) {
        if (parent.i_block[13] == 0)
            parent.i_block[13] = allocate_block(new_bgd_index);
        uint32_t double_indirect[BLOCK_ADDRESS_PER_BLOCK];
        read_blocks(double_indirect, parent.i_block[13], 1);

        for (uint32_t i = 0; i < BLOCK_ADDRESS_PER_BLOCK && !directory_finished; i++) {
            if (double_indirect[i] == 0) continue;

            uint32_t single_indirect[BLOCK_ADDRESS_PER_BLOCK];
            read_blocks(single_indirect, double_indirect[i], 1);

            for (uint32_t j = 0; j < BLOCK_ADDRESS_PER_BLOCK && !directory_finished; j++) {
                if (single_indirect[j] == 0)
                    single_indirect[j] = allocate_block(new_bgd_index);

                if (add_directory_entry(single_indirect[j], request, new_inode_number) == 0) {
                    directory_finished = true;
                    write_blocks(single_indirect, double_indirect[i], 1);
                    write_blocks(double_indirect, parent.i_block[13], 1);
                }
            }
        }
    }

    memset(&new_inode, 0, sizeof(new_inode));

    if (!directory_finished) return -1;

    if (request->is_directory) {
        new_inode.i_mode = EXT2_S_IFDIR;
        new_inode.i_size = BLOCK_SIZE;
        new_inode.i_blocks = 1;
        uint32_t new_directory = allocate_block(new_bgd_index);
        new_inode.i_block[0] = new_directory;
        init_directory_table(&new_inode, new_inode_number, request->parent_inode);
    } else {
        new_inode.i_mode = EXT2_S_IFREG;
        new_inode.i_size = request->buffer_size;
        new_inode.i_blocks = (request->buffer_size + BLOCK_SIZE - 1) / BLOCK_SIZE;
        allocate_node_blocks(request->buf, &new_inode, new_bgd_index);
    }

    if(!write_to_disk(&superblock, 1, sizeof(superblock))) return -1;
    if(!write_to_disk(&bgd_table, 2, sizeof(bgd_table))) return -1;
    sync_node(&new_inode, new_inode_number);

    return 0;
}

int8_t remove_directory_entry(uint32_t block_address, struct EXT2DriverRequest *request){
    struct EXT2DirectoryEntry *entry, *prev = NULL;
    struct BlockBuffer buffer;
    uint32_t offset = 0;
    read_blocks(&buffer, block_address, 1);

    while (offset < BLOCK_SIZE){
        entry = get_directory_entry(&buffer, offset);
        if (entry->inode == 0 || entry->rec_len == 0) break;

        if ((entry->name_len == request->name_len) && (!memcmp(get_entry_name(entry), request->name, entry->name_len))){
            if (offset == 0 && entry->rec_len == BLOCK_SIZE){
                memset(&buffer, 0, BLOCK_SIZE);
                write_blocks(&buffer, block_address, 1);
                deallocate_block(&block_address, 1, 0, 1, 0, false);
                return 0;
            } else if (offset == 0 && entry->rec_len < BLOCK_SIZE){
                entry->inode = 0;
                entry->name_len = 0;
                entry->file_type = EXT2_FT_UNKNOWN;
                write_blocks(&buffer, block_address, 1);
                return 0;
            } else if (prev != NULL){
                prev->rec_len += entry->rec_len;
                write_blocks(&buffer, block_address, 1);
                return 0;
            }
            return -1;
        }
        prev = entry;
        offset += entry->rec_len;
    }

    return -1;
}

int8_t delete(struct EXT2DriverRequest request){
    struct EXT2Inode parent;
    struct EXT2Inode target;
    struct BlockBuffer buffer;
    uint32_t block_address;

    if (request.parent_inode == 0) return 3;

    parent = find_inode_directory(request.parent_inode);

    if ((parent.i_mode == 0) || !(parent.i_mode & EXT2_S_IFDIR)) return 3;

    uint32_t target_inode_num = find_target_inode(parent, &request);
    
    if (target_inode_num == 0) return 1;

    target = find_inode_directory(target_inode_num);

    if (request.is_directory) {
        if(!is_directory_empty(target_inode_num)) return 2;
        struct BlockBuffer bitmap;
        memset(&bitmap, 0, sizeof(bitmap));
        
        block_address = target.i_block[0];
        uint32_t bgd_index = block_address / BLOCKS_PER_GROUP;
        read_blocks(&bitmap, bgd_table.table[bgd_index].bg_block_bitmap, 1);

        uint32_t local_index = block_address % BLOCKS_PER_GROUP;
        uint32_t byte_offset = local_index / 8;
        uint32_t bit_offset = local_index % 8;
        bitmap.buf[byte_offset] &= ~(1 << bit_offset);

        bgd_table.table[bgd_index].bg_free_blocks_count++;
        superblock.s_free_blocks_count++;

        write_blocks(&bitmap, bgd_table.table[bgd_index].bg_block_bitmap, 1);
    } else {
        deallocate_blocks(&target.i_block, target.i_blocks);
    }
    deallocate_node(target_inode_num);
    sync_node(&target, target_inode_num);

    memset(&buffer, 0, BLOCK_SIZE);
    bool delete_completed = false;

    // direct
    for (uint32_t i = 0; i < 12 && !delete_completed; i++){
        if (parent.i_block[i] == 0) continue;

        if (!remove_directory_entry(parent.i_block[i], &request)) delete_completed = true;
    }

    // single indirect
    if (!delete_completed && (parent.i_block[12] != 0)){
        bool all_empty;
        uint32_t direct[BLOCK_ADDRESS_PER_BLOCK];
        memset(&direct, 0, sizeof(direct));
        read_blocks(direct, parent.i_block[12], 1);

        for(uint32_t i = 0; i < BLOCK_ADDRESS_PER_BLOCK && !delete_completed; i++){
            if(direct[i] == 0) continue;

            if (!remove_directory_entry(direct[i], &request)) delete_completed = true;

            if (direct[i] == 0){
                all_empty = true;
                for(uint32_t j = 0; j < BLOCK_ADDRESS_PER_BLOCK; j++){
                    if (direct[j] == 0){
                        all_empty = false;
                        break;
                    }
                }

                if (all_empty){
                    block_address = parent.i_block[12];
                    deallocate_block(&block_address, 1, 0, 1, 0, false);
                    parent.i_block[12] = 0;
                }
            }
        }
    }

    // double indirect
    if (!delete_completed && (parent.i_block[13] != 0)){
        bool all_empty;
        uint32_t indirect[BLOCK_ADDRESS_PER_BLOCK];
        memset(&indirect, 0, sizeof(indirect));
        read_blocks(indirect, parent.i_block[13], 1);

        for(uint32_t i = 0; i < BLOCK_ADDRESS_PER_BLOCK && !delete_completed; i++){
            uint32_t direct[BLOCK_ADDRESS_PER_BLOCK];
            memset(&direct, 0, sizeof(direct));
            read_blocks(&direct, indirect[i], 1);

            for(uint32_t j = 0; j < BLOCK_ADDRESS_PER_BLOCK && !delete_completed; j++){
                if (direct[j] == 0) continue;

                if (!remove_directory_entry(direct[i], &request)) delete_completed = true;

                if (direct[j] == 0){
                    all_empty = true;
                    for(uint32_t k = 0; k < BLOCK_ADDRESS_PER_BLOCK; k++){
                        if (direct[k] == 0){
                            all_empty = false;
                            break;
                        }
                    }

                    if (all_empty){
                        deallocate_block(&indirect[i], 1, 0, 1, 0, false);
                        indirect[i] = 0;
                    }
                }
            }

            if (indirect[i] == 0){
                all_empty = true;
                for(uint32_t l = 0; l < BLOCK_ADDRESS_PER_BLOCK; l++){
                    if (indirect[l] == 0){
                        all_empty = false;
                        break;
                    }
                }

                if (all_empty){
                    block_address = parent.i_block[13];
                    deallocate_block(&block_address, 1, 0, 1, 0, false);
                    parent.i_block[13] = 0;
                }
            }
        }
    }

    if(!write_to_disk(&superblock, 1, sizeof(superblock))) return -1;
    if(!write_to_disk(&bgd_table, 2, sizeof(bgd_table))) return -1;

    return 0;
}

uint32_t allocate_block(uint32_t preferred_bgd) {
    uint32_t bgd_index = preferred_bgd;
    struct BlockBuffer block_bitmap;
    int local_block_index = -1;
    bool block_found = false;
    
    for (uint32_t i = 0; i < GROUPS_COUNT; i++) {
        bgd_index = (preferred_bgd + i) % GROUPS_COUNT;

        if (bgd_table.table[bgd_index].bg_free_blocks_count == 0) {
            continue;
        }

        uint32_t bitmap_addr = bgd_table.table[bgd_index].bg_block_bitmap;
        read_blocks(&block_bitmap, bitmap_addr, 1);
        
        for (uint32_t byte_offset = 0; byte_offset < BLOCK_SIZE; byte_offset++) { 
            if (block_bitmap.buf[byte_offset] == 0xFF) {
                continue;
            }
            
            for (int bit_offset = 0; bit_offset < 8; bit_offset++) {
                if (((block_bitmap.buf[byte_offset] >> bit_offset) & 1) == 0) {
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
    block_bitmap.buf[byte_offset] |= (1 << bit_offset); 
    
    uint32_t final_bitmap_addr = bgd_table.table[bgd_index].bg_block_bitmap;
    write_blocks(&block_bitmap, final_bitmap_addr, 1);
    
    uint32_t global_block_addr = (bgd_index * BLOCKS_PER_GROUP) + local_block_index;

    bgd_table.table[bgd_index].bg_free_blocks_count--;
    superblock.s_free_blocks_count--;
    
    return global_block_addr;
}

uint32_t allocate_node(void){
    struct BlockBuffer inode_bitmap;
    uint32_t new_inode_num = 0;
    uint32_t target_bgd_index = 0;
    bool inode_found = false;

    if (superblock.s_free_inodes_count == 0) return 0;
    for (uint32_t bgd_index = 0; bgd_index < GROUPS_COUNT; bgd_index++){
        struct EXT2BlockGroupDescriptor *bgd = &bgd_table.table[bgd_index];
        if (bgd->bg_free_inodes_count == 0) continue;
        uint32_t bitmap_block_address = bgd->bg_inode_bitmap;
        memset(&inode_bitmap, 0, BLOCK_SIZE);
        read_blocks(&inode_bitmap, bitmap_block_address, 1);
        
        uint32_t bitmap_size_bytes = INODES_PER_GROUP/8;
        if (bitmap_size_bytes > BLOCK_SIZE) bitmap_size_bytes = BLOCK_SIZE;

        for(uint32_t byte_index = 0; byte_index < bitmap_size_bytes; byte_index++){
            uint32_t current_byte = inode_bitmap.buf[byte_index];
            if (current_byte != 0xFF){
                for(uint32_t bit_index = 0; bit_index < 8; bit_index++){
                    if (((inode_bitmap.buf[byte_index] >> bit_index) & 1) == 0) {
                        uint32_t local_index = (byte_index*8) + bit_index;
                        new_inode_num = (bgd_index * INODES_PER_GROUP) + local_index + 1;
                        inode_bitmap.buf[byte_index] |= (1 << bit_index);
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

    write_blocks(&inode_bitmap, bgd_table.table[target_bgd_index].bg_inode_bitmap, 1);

    superblock.s_free_inodes_count--;
    bgd_table.table[target_bgd_index].bg_free_inodes_count--;
    return new_inode_num;
}

void deallocate_node(uint32_t inode) {
    struct BlockBuffer buffer;
    struct BlockBuffer inode_bitmap;

    uint32_t bgd_index = inode_to_bgd(inode);
    uint32_t local_index = inode_to_local(inode);
    uint32_t inode_table_lba = bgd_table.table[bgd_index].bg_inode_table;
    uint32_t inode_offset = local_index * INODE_SIZE;
    uint32_t block_offset = inode_offset / BLOCK_SIZE;
    uint32_t offset_in_block = inode_offset % BLOCK_SIZE;

    memset(&buffer, 0, sizeof(buffer));
    if (!read_from_disk(&buffer, inode_table_lba + block_offset, BLOCK_SIZE)) return;

    memset(buffer.buf + offset_in_block, 0, INODE_SIZE);

    if (!write_to_disk(&buffer, inode_table_lba + block_offset, BLOCK_SIZE)) return;

    uint32_t bitmap_addr = bgd_table.table[bgd_index].bg_inode_bitmap;
    read_blocks(&inode_bitmap, bitmap_addr, 1);

    uint32_t byte_offset = local_index / 8;
    uint32_t bit_offset = local_index % 8;
    inode_bitmap.buf[byte_offset] &= ~(1 << bit_offset);

    bgd_table.table[bgd_index].bg_free_inodes_count++;
    superblock.s_free_inodes_count++;

    write_blocks(&inode_bitmap, bitmap_addr, 1);
}

void deallocate_blocks(void *loc, uint32_t blocks){
    uint32_t *original_pointers = (uint32_t*)loc;
    uint32_t block_pointers[15];
    memcpy(block_pointers, original_pointers, 15 * sizeof(uint32_t));
    struct BlockBuffer bitmap;
    uint32_t last_bgd_index = 0;
    bool bgd_loaded = false;
    uint32_t remaining_blocks = blocks;

    memset(&bitmap, 0, sizeof(bitmap));
    
    // direct
    for(int i = 0; i < 12 && remaining_blocks > 0; i++){
        if(block_pointers[i] == 0) continue;
        if (deallocate_block(&block_pointers[i], 1, &bitmap, 1, &last_bgd_index, bgd_loaded) == (uint32_t)-1) return;
        remaining_blocks--;
        bgd_loaded = true;
    }

    // single indirect
    if (remaining_blocks > 0 && block_pointers[12] != 0) {
        if (deallocate_block(&block_pointers[12], 1, &bitmap, 2, &last_bgd_index, bgd_loaded) == (uint32_t)-1) return;
    }

    // double indirect
    if (remaining_blocks > 0 && block_pointers[13] != 0) {
        if (deallocate_block(&block_pointers[13], 1, &bitmap, 3, &last_bgd_index, bgd_loaded) == (uint32_t)-1) return;
    }

    memcpy(original_pointers, block_pointers, 15 * sizeof(uint32_t));
}

uint32_t deallocate_block(uint32_t *locations, uint32_t blocks, struct BlockBuffer *bitmap, uint32_t depth, uint32_t *last_bgd, bool bgd_loaded){
    struct BlockBuffer block_buffer;
    struct BlockBuffer local_bitmap;
    if(!bitmap) bitmap = &local_bitmap;
    
    for(uint32_t i = 0; i < blocks; i++) {
        if (locations[i] == 0) continue;
        
        if (depth > 1) {
            memset(&block_buffer, 0, sizeof(block_buffer)); // Clear buffer first
            
            if(!read_from_disk(&block_buffer, locations[i], sizeof(block_buffer))) return -1;
            
            *last_bgd = deallocate_block(
                (uint32_t*)&block_buffer.buf,
                BLOCK_ADDRESS_PER_BLOCK,
                bitmap,
                depth-1, 
                last_bgd,
                bgd_loaded
            );
            
            if (*last_bgd == (uint32_t)-1) return -1;
        }
        
        uint32_t bgd_index = locations[i] / BLOCKS_PER_GROUP;
        uint32_t local_index = locations[i] % BLOCKS_PER_GROUP;
        
        if (!bgd_loaded || (bgd_index != *last_bgd)) {
            memset(bitmap, 0, sizeof(struct BlockBuffer)); 
            read_blocks(bitmap, bgd_table.table[bgd_index].bg_block_bitmap, 1);
            bgd_loaded = true;
            *last_bgd = bgd_index;
        }
        
        uint32_t byte_offset = local_index / 8;
        
        uint32_t bit_offset = local_index % 8;
        bitmap->buf[byte_offset] &= ~(1 << bit_offset);
        
        bgd_table.table[bgd_index].bg_free_blocks_count++;
        superblock.s_free_blocks_count++;
        
        write_blocks(bitmap, bgd_table.table[bgd_index].bg_block_bitmap, 1);
    }
    
    return *last_bgd;
}

void allocate_node_blocks(void *ptr, struct EXT2Inode *node, uint32_t prefered_bgd){
    uint32_t blocks_to_allocate = node->i_blocks;
    uint32_t blocks_allocated = 0;
    uint32_t *data = (uint32_t *)ptr;
    uint32_t block_address;

    // direct
    for(int i = 0; i < 12 && blocks_allocated < blocks_to_allocate; i++){
        block_address = allocate_block(prefered_bgd);
        node->i_block[i] = block_address;
        if(!write_to_disk(data, block_address, BLOCK_SIZE)) return;
        data += BLOCK_SIZE/sizeof(uint32_t);
        blocks_allocated++;
    }

    if (blocks_allocated == blocks_to_allocate) return;

    // single-indirect
    if (node->i_block[12] == 0) node->i_block[12] = allocate_block(prefered_bgd);
    uint32_t single_indirect_block[BLOCK_ADDRESS_PER_BLOCK];
    memset(&single_indirect_block, 0, sizeof(single_indirect_block));

    for(uint32_t i = 0; i < BLOCK_ADDRESS_PER_BLOCK && blocks_allocated < blocks_to_allocate; i++){
        block_address = allocate_block(prefered_bgd);
        single_indirect_block[i] = block_address;
        if(!write_to_disk(data, block_address, BLOCK_SIZE)) return;  
        data += BLOCK_SIZE/sizeof(uint32_t);
        blocks_allocated++;
    }

    if(!write_to_disk(&single_indirect_block, node->i_block[12], sizeof(single_indirect_block))) return;

    if (blocks_allocated == blocks_to_allocate) return;

    // double-indirect
    if (node->i_block[13] == 0) node->i_block[13] = allocate_block(prefered_bgd);
    uint32_t double_indirect_block[BLOCK_ADDRESS_PER_BLOCK];
    memset(&double_indirect_block, 0, sizeof(double_indirect_block));

    for(uint32_t i = 0; i < BLOCK_ADDRESS_PER_BLOCK && blocks_allocated < blocks_to_allocate; i++){
        if (double_indirect_block[i] == 0) double_indirect_block[i] = allocate_block(prefered_bgd);
        uint32_t current_single_indirect[BLOCK_ADDRESS_PER_BLOCK];
        memset(&current_single_indirect, 0, sizeof(current_single_indirect));

        for(uint32_t j = 0; j < BLOCK_ADDRESS_PER_BLOCK && blocks_allocated < blocks_to_allocate; j++){
            if (current_single_indirect[j] != 0) continue; 
            uint32_t new_block_addr = allocate_block(prefered_bgd);
            current_single_indirect[j] = new_block_addr;
            if(!write_to_disk(data, new_block_addr, BLOCK_SIZE)) return;
            data += BLOCK_SIZE/sizeof(uint32_t);
            blocks_allocated++;
        }

        if(!write_to_disk(&current_single_indirect, double_indirect_block[i], sizeof(current_single_indirect))) return;
    }

    if(!write_to_disk(&double_indirect_block, node->i_block[13], sizeof(double_indirect_block))) return;

    if (blocks_allocated == blocks_to_allocate) return;

    // triple-indirect
    if (node->i_block[14] == 0) node->i_block[14] = allocate_block(prefered_bgd);
    uint32_t triple_indirect_block[BLOCK_ADDRESS_PER_BLOCK];
    memset(&triple_indirect_block, 0, sizeof(triple_indirect_block));

    for(uint32_t i = 0; i < BLOCK_ADDRESS_PER_BLOCK && blocks_allocated < blocks_to_allocate; i++){
        if (triple_indirect_block[i] == 0) triple_indirect_block[i] = allocate_block(prefered_bgd);
        uint32_t current_double_indirect[BLOCK_ADDRESS_PER_BLOCK];
        memset(&current_double_indirect, 0, sizeof(current_double_indirect));

        for(uint32_t j = 0; j < BLOCK_ADDRESS_PER_BLOCK && blocks_allocated < blocks_to_allocate; j++){
            if (current_double_indirect[j] == 0) current_double_indirect[j] = allocate_block(prefered_bgd);
            uint32_t current_single_indirect[BLOCK_ADDRESS_PER_BLOCK];
            memset(&current_single_indirect, 0, sizeof(current_single_indirect));

            for(uint32_t k = 0; k < BLOCK_ADDRESS_PER_BLOCK && blocks_allocated < blocks_to_allocate; k++){
                uint32_t new_block_addr = allocate_block(prefered_bgd);
                current_single_indirect[k] = new_block_addr;
                if(!write_to_disk(data, new_block_addr, BLOCK_SIZE)) return;
                data += BLOCK_SIZE/sizeof(uint32_t);
                blocks_allocated++;
            }

            if(!write_to_disk(&current_single_indirect, current_double_indirect[j], sizeof(current_single_indirect))) return;
        }

        if(!write_to_disk(&current_double_indirect, triple_indirect_block[i], sizeof(current_double_indirect))) return;
    }

    if(!write_to_disk(&triple_indirect_block, node->i_block[14], sizeof(triple_indirect_block))) return;
}

void sync_node(struct EXT2Inode *node, uint32_t inode) {
    struct BlockBuffer buffer;

    uint32_t bgd_index = inode_to_bgd(inode);
    uint32_t local_index = inode_to_local(inode);
    uint32_t inode_table_lba = bgd_table.table[bgd_index].bg_inode_table;
    uint32_t inode_offset = local_index * INODE_SIZE;
    uint32_t block_offset = inode_offset / BLOCK_SIZE;
    uint32_t offset_in_block = inode_offset % BLOCK_SIZE;

    memset(&buffer, 0, BLOCK_SIZE);
    if (!read_from_disk(&buffer, inode_table_lba + block_offset, BLOCK_SIZE)) return;
    memcpy(buffer.buf + offset_in_block, node, INODE_SIZE);
    if (!write_to_disk(&buffer, inode_table_lba + block_offset, BLOCK_SIZE)) return;
}

int8_t mv_kernel(struct EXT2DriverRequest *source_req, struct EXT2DriverRequest *dest_req) {
    // 1. Get Source Info
    struct EXT2Inode source_parent = find_inode_directory(source_req->parent_inode);
    if ((source_parent.i_mode == 0) || !(source_parent.i_mode & EXT2_S_IFDIR)) return 2; 

    uint32_t target_inode_num = find_target_inode(source_parent, source_req);
    if (target_inode_num == 0) return 3; 

    // 2. Get Destination Parent (to find the destination folder's inode)
    struct EXT2Inode dest_parent = find_inode_directory(dest_req->parent_inode);
    if ((dest_parent.i_mode == 0) || !(dest_parent.i_mode & EXT2_S_IFDIR)) return 2;
    
    uint32_t dest_inode_num = find_target_inode(dest_parent, dest_req);
    if (dest_inode_num == 0) return 3; 

    // 3. Get the Destination Directory Itself
    struct EXT2Inode dest_dir = find_inode_directory(dest_inode_num);
    if ((dest_dir.i_mode == 0) || !(dest_dir.i_mode & EXT2_S_IFDIR)) return 2;

    // Check if file already exists in destination (e.g. don't overwrite)
    if (find_target_inode(dest_dir, source_req) != 0) return 1; 

    // --- STEP 4: ADD ENTRY (CRITICAL FIX) ---
    bool directory_finished = false;
    uint32_t dest_bgd_index = inode_to_bgd(dest_req->parent_inode); 
    
    // Direct blocks
    for (uint32_t i = 0; i < 12 && !directory_finished; i++) {
        if (dest_dir.i_block[i] == 0)
            dest_dir.i_block[i] = allocate_block(dest_bgd_index);
        
        // FIX: Use source_req here! We want to add "clock", not "bin"
        if (add_directory_entry(dest_dir.i_block[i], source_req, target_inode_num) == 0)
            directory_finished = true;
    }

    // Single indirect 
    if (!directory_finished) {
        if (dest_dir.i_block[12] == 0)
            dest_dir.i_block[12] = allocate_block(dest_bgd_index);
        
        memset(fs_table_buf_1, 0, sizeof(fs_table_buf_1));
        read_blocks(fs_table_buf_1, dest_dir.i_block[12], 1);

        for (uint32_t i = 0; i < BLOCK_ADDRESS_PER_BLOCK && !directory_finished; i++) {
            if (fs_table_buf_1[i] == 0)
                fs_table_buf_1[i] = allocate_block(dest_bgd_index);
            
            // FIX: Use source_req
            if (add_directory_entry(fs_table_buf_1[i], source_req, target_inode_num) == 0) {
                directory_finished = true;
                write_blocks(fs_table_buf_1, dest_dir.i_block[12], 1);
            }
        }
    }

    // Double indirect
    if (!directory_finished) {
        if (dest_dir.i_block[13] == 0)
            dest_dir.i_block[13] = allocate_block(dest_bgd_index);
        
        memset(fs_table_buf_1, 0, sizeof(fs_table_buf_1));
        read_blocks(fs_table_buf_1, dest_dir.i_block[13], 1);

        for (uint32_t i = 0; i < BLOCK_ADDRESS_PER_BLOCK && !directory_finished; i++) {
            if (fs_table_buf_1[i] == 0) continue;

            memset(fs_table_buf_2, 0, sizeof(fs_table_buf_2));
            read_blocks(fs_table_buf_2, fs_table_buf_1[i], 1);

            for (uint32_t j = 0; j < BLOCK_ADDRESS_PER_BLOCK && !directory_finished; j++) {
                if (fs_table_buf_2[j] == 0)
                    fs_table_buf_2[j] = allocate_block(dest_bgd_index);
                
                // FIX: Use source_req
                if (add_directory_entry(fs_table_buf_2[j], source_req, target_inode_num) == 0) {
                    directory_finished = true;
                    write_blocks(fs_table_buf_2, fs_table_buf_1[i], 1);
                    write_blocks(fs_table_buf_1, dest_dir.i_block[13], 1);
                }
            }
        }
    }
    
    if (!directory_finished) return -1;

    // This check should now pass
    if (find_target_inode(dest_dir, source_req) == 0) return -1; 
    
    // --- STEP 5: UPDATE PARENT LINK (If moving a directory) ---
    if (source_req->is_directory) {
        // We only update '..' if we are moving to a different parent
        if (source_req->parent_inode != dest_inode_num) {
            struct EXT2Inode dir_node = find_inode_directory(target_inode_num);
            uint32_t block_address = dir_node.i_block[0];
            
            if (block_address != 0) {
                read_blocks(&navigation_buf, block_address, 1);
                struct EXT2DirectoryEntry *self = get_directory_entry(&navigation_buf, 0);
                struct EXT2DirectoryEntry *parent = get_next_directory_entry(self);
    
                if (parent->name_len == 2) { 
                    parent->inode = dest_inode_num; 
                    write_blocks(&navigation_buf, block_address, 1);
                }
            }
        }
    }
    bool delete_completed = false;
    
    // Direct blocks
    for (uint32_t i = 0; i < 12 && !delete_completed; i++){
        if (source_parent.i_block[i] == 0) continue;
        if (remove_directory_entry(source_parent.i_block[i], source_req) == 0) delete_completed = true;
    }
    
    // Single indirect
    if (!delete_completed && (source_parent.i_block[12] != 0)){
        memset(fs_table_buf_1, 0, sizeof(fs_table_buf_1));
        read_blocks(fs_table_buf_1, source_parent.i_block[12], 1);

        for(uint32_t i = 0; i < BLOCK_ADDRESS_PER_BLOCK && !delete_completed; i++){
            if(fs_table_buf_1[i] == 0) continue;
            if (remove_directory_entry(fs_table_buf_1[i], source_req) == 0) delete_completed = true;
        }
        write_blocks(fs_table_buf_1, source_parent.i_block[12], 1);
    }

    // Double indirect 
    if (!delete_completed && (source_parent.i_block[13] != 0)){
        memset(fs_table_buf_1, 0, sizeof(fs_table_buf_1));
        read_blocks(fs_table_buf_1, source_parent.i_block[13], 1);

        for(uint32_t i = 0; i < BLOCK_ADDRESS_PER_BLOCK && !delete_completed; i++){
            if (fs_table_buf_1[i] == 0) continue;
            memset(fs_table_buf_2, 0, sizeof(fs_table_buf_2));
            read_blocks(fs_table_buf_2, fs_table_buf_1[i], 1);

            for(uint32_t j = 0; j < BLOCK_ADDRESS_PER_BLOCK && !delete_completed; j++){
                if (fs_table_buf_2[j] == 0) continue;
                if (remove_directory_entry(fs_table_buf_2[j], source_req) == 0) delete_completed = true; 
            }
            write_blocks(fs_table_buf_2, fs_table_buf_1[i], 1);
        }
        write_blocks(fs_table_buf_1, source_parent.i_block[13], 1);
    }
    if (!delete_completed) return 3;
    
    sync_node(&source_parent, source_req->parent_inode);
    
    sync_node(&dest_dir, dest_inode_num);

    if(!write_to_disk(&superblock, 1, sizeof(superblock))) return -1;
    if(!write_to_disk(&bgd_table, 2, sizeof(bgd_table))) return -1;
    
    return 0;
}