#include "header/driver/vga.h"
#include "header/stdlib/string.h"
#include "header/text/framebuffer.h"
#include "header/text/kprintf.h"
#include "header/cpu/portio.h"
#include "header/filesystem/ext2.h"
#include "header/driver/keyboard.h"
#include <stdint.h>

// External keyboard state to check for keypresses
extern struct KeyboardDriverState keyboard_state;

#define BA_FRAME_WIDTH 320
#define BA_FRAME_HEIGHT 240
#define BA_FRAME_SIZE (BA_FRAME_WIDTH * BA_FRAME_HEIGHT / 8)  // Planar mode: 8 pixels per byte
#define MAX_FRAMES 4862  // Maximum number of frames to display
#define BA_FILE_SIZE (32 * 1024 * 1024)  // 32 MB buffer for entire file
#define FPS 21  
#define FRAME_TIME_MS (1000 / FPS)

volatile uint32_t timer_ticks = 0;

static uint8_t *file_buffer = (uint8_t *)0x400000;

static uint32_t file_data_size = 0;
static uint32_t file_read_offset = 0;

// File handle structure
struct BadAppleFile {
    struct EXT2Inode inode;
    uint32_t file_size;
};

static struct BadAppleFile ba_file;

static int8_t load_file(void) {
    kprintf("Loading file: %d bytes...\n", ba_file.file_size);
    
    // Use the EXT2 read() function to read entire file at once
    struct EXT2DriverRequest request = {
        .buf = file_buffer,
        .name = "bad_apple.dat",
        .name_len = 13,
        .parent_inode = 2,
        .buffer_size = BA_FILE_SIZE,  // Use max buffer size
        .is_directory = false
    };
    
    int8_t result = read(request);
    
    if (file_buffer[0] != 0 || file_buffer[1] != 0) {
        file_data_size = ba_file.file_size;
        file_read_offset = 0;
    } else if (result != 0) {
        kprintf("ERROR: No data in buffer and read failed with code: %d\n", result);
        return -1;
    } else {
        file_data_size = ba_file.file_size;
        file_read_offset = 0;
    }
    
    return 0;
}

// Get next byte from file buffer
static int get_next_byte(void) {
    if (file_read_offset >= file_data_size) {
        return -1;  // EOF
    }
    
    return file_buffer[file_read_offset++];
}

// Draw one frame from streaming data - draw directly to VGA
static int8_t draw_frame_planar_fast(void) {
    volatile uint8_t *vga = (volatile uint8_t *)0xC00A0000;
    
    static uint32_t frame_count = 0;
    
    // Read frame length (4 bytes, little-endian) - includes length field itself
    int b0 = get_next_byte();
    int b1 = get_next_byte();
    int b2 = get_next_byte();
    int b3 = get_next_byte();
    
    // Cast to uint8_t first to ensure we only use the low 8 bits
    uint32_t frame_length = ((uint32_t)(uint8_t)b0) | 
                           (((uint32_t)(uint8_t)b1) << 8) | 
                           (((uint32_t)(uint8_t)b2) << 16) | 
                           (((uint32_t)(uint8_t)b3) << 24);
    
    // Sanity check
    if (frame_length < 4 || frame_length > 100000) {
        kprintf("Error: Invalid frame length %d at frame %d\n", frame_length, frame_count);
        return -1;
    }
    
    // Frame length includes the 4-byte length field, so RLE data is (frame_length - 4) bytes
    uint32_t rle_bytes = frame_length - 4;
    
    // Decode RLE: [length (1 byte)][bit value 0 or 1 (1 byte)]
    // In planar mode, 8 pixels per byte, each pixel is 1 bit
    // When Map Mask = 0x0F (all planes), writing 0xFF sets all 4 planes for that bit = color 0xF (white)
    // Writing 0x00 clears all 4 planes = color 0x0 (black)
    static uint8_t frame_buffer[BA_FRAME_SIZE];
    for (uint32_t i = 0; i < BA_FRAME_SIZE; i++) {
        frame_buffer[i] = 0;
    }
    
    uint32_t pixel_idx = 0;
    uint32_t bytes_read = 0;
    
    while (bytes_read < rle_bytes) {
        int run_length_int = get_next_byte();
        uint8_t run_length = (uint8_t)run_length_int;
        bytes_read++;
        
        int bit_value_int = get_next_byte();
        uint8_t bit_value = (uint8_t)bit_value_int;
        bytes_read++;
        
        // bit_value should be 0 or 1, but treat any non-zero as 1
        // Set run_length pixels with bit_value in frame buffer
        for (uint8_t i = 0; i < run_length; i++) {
            uint32_t byte_idx = pixel_idx / 8;
            uint32_t bit_pos = 7 - (pixel_idx % 8);  // MSB first
            
            if (byte_idx >= BA_FRAME_SIZE) break;
            
            if (bit_value != 0) {
                frame_buffer[byte_idx] |= (1 << bit_pos);
            }
            
            pixel_idx++;
        }
    }
    
    // Write complete frame to VGA with 2x scaling
    // In 640x480 mode, each scanline is 80 bytes (640 pixels / 8 bits per pixel)
    // Our frame is 320x240, scale it 2x to fill the 640x480 screen
    out(0x3C4, 0x02);
    out(0x3C5, 0x0F);
    
    const uint32_t VGA_WIDTH_BYTES = 80;  // 640 pixels / 8
    const uint32_t FRAME_WIDTH_BYTES = 40;  // 320 pixels / 8
    
    // Scale 2x: each source line is drawn twice, each byte is expanded to 2 bytes
    for (uint32_t y = 0; y < BA_FRAME_HEIGHT; y++) {
        uint32_t vga_offset = (y * 2) * VGA_WIDTH_BYTES;  // Write to 2 scanlines
        uint32_t frame_offset = y * FRAME_WIDTH_BYTES;
        
        for (uint32_t x = 0; x < FRAME_WIDTH_BYTES; x++) {
            uint8_t source_byte = frame_buffer[frame_offset + x];
            
            // Expand each bit to 2 bits (2x horizontal scaling)
            uint8_t expanded_low = 0;
            uint8_t expanded_high = 0;
            
            for (int bit = 0; bit < 4; bit++) {
                uint8_t bit_val = (source_byte >> (7 - bit)) & 1;
                expanded_high |= (bit_val << (7 - bit*2));
                expanded_high |= (bit_val << (6 - bit*2));
            }
            
            for (int bit = 0; bit < 4; bit++) {
                uint8_t bit_val = (source_byte >> (3 - bit)) & 1;
                expanded_low |= (bit_val << (7 - bit*2));
                expanded_low |= (bit_val << (6 - bit*2));
            }
            
            // Write to VGA: each source byte becomes 2 bytes, and appears on 2 scanlines (2x vertical)
            vga[vga_offset + x*2] = expanded_high;
            vga[vga_offset + x*2 + 1] = expanded_low;
            vga[vga_offset + VGA_WIDTH_BYTES + x*2] = expanded_high;  // Second scanline
            vga[vga_offset + VGA_WIDTH_BYTES + x*2 + 1] = expanded_low;
        }
    }
    
    // Restore Map Mask
    out(0x3C4, 0x02);
    out(0x3C5, 0x0F);
    
    frame_count++;
    return 0;
}

int8_t kernel_bad_apple(void) {
    // Find the badapple file
    struct EXT2Inode root = find_inode_directory(2);
    
    struct EXT2DriverRequest request = {
        .buf = NULL,
        .name = "bad_apple.dat",
        .name_len = 13,
        .parent_inode = 2,
        .buffer_size = 0,
        .is_directory = false
    };
    
    // Find inode number
    uint32_t target_inode_num = find_target_inode(root, &request);
    if (target_inode_num == 0) {
        puts("Error: bad_apple.dat not found in root directory\n", 50, 0x0C);
        puts("Please insert the file using the inserter tool.\n", 49, 0x0F);
        return -1;  // File not found
    }
    
    // Get file inode
    ba_file.inode = find_inode_directory(target_inode_num);
    ba_file.file_size = ba_file.inode.i_size;
    
    // Check file size
    if (ba_file.file_size == 0) {
        puts("Error: bad_apple.dat file is empty (size = 0)\n", 47, 0x0C);
        return -1;
    }
    
    // Load entire file into memory
    if (load_file() < 0) {
        puts("Error: Failed to load file into memory\n", 41, 0x0C);
        return -1;
    }
    
    keyboard_state_activate();
    
    // Activate timer interrupt for precise timing
    activate_timer_interrupt();
    timer_ticks = 0;  // Reset timer
    
    // Small delay to see messages
    uint32_t start_time = timer_ticks;
    while (timer_ticks < start_time + 2000);  // 2 second delay
    
    // Clear VGA screen before starting
    out(0x3C4, 0x02);  // Map Mask register
    out(0x3C5, 0x0F);  // All planes
    screen_clear(0x00);
    
    // Play frames
    uint32_t frame_count = 0;
    while (frame_count < MAX_FRAMES) {
        int8_t result = draw_frame_planar_fast();
        
        if (result < 0) {
            char err_msg[64];
            err_msg[0] = 'E'; err_msg[1] = 'O'; err_msg[2] = 'F'; err_msg[3] = ' ';
            err_msg[4] = 'a'; err_msg[5] = 't'; err_msg[6] = ' ';
            err_msg[7] = 'f'; err_msg[8] = 'r'; err_msg[9] = 'a'; err_msg[10] = 'm'; err_msg[11] = 'e';
            err_msg[12] = ' ';
            uint32_t fc = frame_count;
            for (int i = 0; i < 5; i++) {
                err_msg[17-i] = '0' + (fc % 10);
                fc /= 10;
            }
            err_msg[18] = '\n'; err_msg[19] = 0;
            puts(err_msg, 19, 0x0C);
            break;  // EOF or error
        }
        
        frame_count++;
        
        // Wait for next frame time using timer (15 FPS = ~67ms per frame)
        uint32_t target_time = timer_ticks + FRAME_TIME_MS;
        static uint8_t ctrl_pressed = 0;
        
        while (timer_ticks < target_time) {
            // Check keyboard during wait
            uint8_t status = in(0x64);
            if (status & 0x01) {
                uint8_t scancode = in(0x60);
                if (scancode == 0x1D) {
                    ctrl_pressed = 1;
                } else if (scancode == 0x9D) {
                    ctrl_pressed = 0;
                } else if (scancode == 0x2E && ctrl_pressed) {
                    puts("\nPlayback cancelled by user (Ctrl+C)\n", 40, 0x0E);
                    goto cleanup;
                }
            }
        }
    }
    
cleanup:

    // debug
    kprintf("%d frames.\n", frame_count);
    
    framebuffer_clear();
    
    return 0;
}