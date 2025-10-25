#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/stdlib/string.h"
#include "header/filesystem/ext2.h"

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

/* regular functions */

char *get_entry_name(void *entry){
    return (uint8_t *)entry + sizeof(struct EXT2DirectoryEntry);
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


/* main functions */
/**
 * @brief get bgd index from inode, inode will starts at index 1
 * @param inode 1 to INODES_PER_GROUP * GROUP_COUNT
 * @return bgd index (0 to GROUP_COUNT - 1)
 */
uint32_t inode_to_bgd(uint32_t inode){
    return (inode-1)/INODES_PER_GROUP;
}

/**
 * @brief get inode local index in the corrresponding bgd
 * @param inode 1 to INODES_PER_GROUP * GROUP_COUNT
 * @return local index
 */
uint32_t inode_to_local(uint32_t inode){
    return (inode-1) % INODES_PER_GROUP;
}

/**
 * @brief create a new directory using given node
 * first item of directory table is its node location (name will be .)
 * second item of directory is its parent location (name will be ..)
 * @param node pointer of inode
 * @param inode inode that already allocated
 * @param parent_inode inode of parent directory (if root directory, the parent is itself)
 */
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
/**
 * @brief check whether filesystem signature is missing or not in boot sector
 *
 * @return true if memcmp(boot_sector, fs_signature) returning inequality
 */
bool is_empty_storage(void){
    uint8_t boot_sector[BLOCK_SIZE];
    read_blocks(boot_sector,0,1);
    if(memcmp(boot_sector,fs_signature,sizeof(fs_signature))!=0) return 1;
    else return 0;
}

/**
 * @brief create a new EXT2 filesystem. Will write fs_signature into boot sector,
 * initialize super block, bgd table, block and inode bitmap, and create root directory
 */
void create_ext2(void){
    write_blocks(fs_signature,0,1);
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
    write_blocks(&superblock,1,1);

    memset(&bgd_table,0,sizeof(bgd_table));
    bgd_table.table[0].bg_block_bitmap = 3;
    bgd_table.table[0].bg_inode_bitmap = 4;
    bgd_table.table[0].bg_inode_table = 5;
    bgd_table.table[0].bg_free_blocks_count = superblock.s_free_blocks_count;
    bgd_table.table[0].bg_free_inodes_count = superblock.s_free_inodes_count;
    bgd_table.table[0].bg_used_dirs_count = 1;
    write_blocks(&bgd_table,2,1);

    uint8_t block_bitmap[BLOCK_SIZE];
    memset(&block_bitmap,0,sizeof(block_bitmap));
    block_bitmap[0]=0xFF;
    block_bitmap[1]=0xFF;
    block_bitmap[2]=0x1F;
    block_bitmap[2]|=0x20;
    write_blocks(block_bitmap,3,1);

    uint8_t inode_bitmap[BLOCK_SIZE];
    memset(&inode_bitmap,0,sizeof(block_bitmap));
    block_bitmap[0]=0x03; // inode 1 utk reserve, inode 2 utk root
    write_blocks(inode_bitmap,4,1);

    struct EXT2InodeTable inode_table;
    read_blocks(&inode_table,5,INODES_TABLE_BLOCK_COUNT);
    struct EXT2Inode *root = &inode_table.table[1];
    memset(root,0,sizeof(struct EXT2Inode));
    root->i_mode = EXT2_S_IFDIR;
    root->i_blocks = 1*(BLOCK_SIZE/512);
    root->i_block[0]=superblock.s_first_data_block;
    
    init_directory_table(root,2,2);
    write_blocks(&inode_table,5,INODES_TABLE_BLOCK_COUNT);
}

/**
 * @brief Initialize file system driver state, if is_empty_storage() then create_ext2()
 * Else, read and cache super block (located at block 1) and bgd table (located at block 2) into state
 */
void initialize_filesystem_ext2(void){
    if(is_empty_storage()) create_ext2();
    read_blocks(&superblock,1,1);
    read_blocks(&bgd_table,2,1);
}

/**
 * @brief check whether a directory table has children or not
 * @param inode of a directory table
 * @return true if first_child_entry->inode = 0
 */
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

    memcpy(&directory, inode_table_block + offset, INODE_SIZE);
    uint8_t block_buffer[BLOCK_SIZE];
    
    // Read the first data block of the directory (i_block[0])
    read_blocks(block_buffer, directory.i_block[0], 1);

    // Find the offset of the first child entry (which should be immediately after "." and "..")
    uint32_t first_child_offset = get_dir_first_child_offset(block_buffer);
    struct EXT2DirectoryEntry *first_child = get_directory_entry(block_buffer, first_child_offset);

    // The directory is empty if the first entry after ".." has an inode number of 0 (unused).
    return first_child->inode == 0;
}