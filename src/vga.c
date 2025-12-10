#include "header/driver/vga.h"
#include "header/cpu/portio.h"
#include "header/stdlib/string.h"

// VGA framebuffer mapped to higher-half virtual address
#define VGA_FRAMEBUFFER ((uint8_t *) 0xC00A0000)

// Double buffering implementation
uint8_t _sbuffers[2][SCREEN_SIZE];
uint8_t _sback = 0;

static inline uint8_t* get_active_buffer() {
    return _sbuffers[_sback];
}

static inline void flip_buffer() {
    _sback = (_sback + 1) & 1;
}

// VGA control port addresses
#define VGA_PORT_MASK 0x3C6
#define VGA_PORT_READ 0x3C7
#define VGA_PORT_WRITE 0x3C8
#define VGA_PORT_DATA 0x3C9

void screen_swap() {
    uint8_t* buffer = get_active_buffer();
    memcpy(VGA_FRAMEBUFFER, buffer, SCREEN_SIZE);
    flip_buffer();
}

void screen_clear(uint8_t color) {
    uint8_t* buffer = get_active_buffer();
    memset(buffer, color, SCREEN_SIZE);
    memset(VGA_FRAMEBUFFER, color, SCREEN_SIZE);
}

static void vga_write_regs(uint16_t port, uint8_t index, uint8_t value) {
    out(port, index);
    out(port + 1, value);
}

static void setup_vga_mode13h() {
    // Miscellaneous output - configure for graphics mode
    out(0x3C2, 0x63);
    
    // Configure sequencer for linear 256-color mode
    vga_write_regs(0x3C4, 0x00, 0x03);
    vga_write_regs(0x3C4, 0x01, 0x01);
    vga_write_regs(0x3C4, 0x02, 0x0F);
    vga_write_regs(0x3C4, 0x03, 0x00);
    vga_write_regs(0x3C4, 0x04, 0x0E);
    
    // Unlock CRTC registers
    vga_write_regs(0x3D4, 0x11, 0x00);
    
    // Graphics controller for 256-color linear addressing
    vga_write_regs(0x3CE, 0x05, 0x40);
    vga_write_regs(0x3CE, 0x06, 0x05);
    
    // Attribute controller setup
    in(0x3DA);
    out(0x3C0, 0x10);
    out(0x3C0, 0x41);
    out(0x3C0, 0x20);
}

static void initialize_palette() {
    out(VGA_PORT_MASK, 0xFF);
    out(VGA_PORT_WRITE, 0);
    
    // Generate 256-color palette using RRRGGGBB format
    for (uint16_t idx = 0; idx < 255; idx++) {
        uint8_t red = (((idx >> 5) & 0x7) * 256 / 8) / 4;
        uint8_t green = (((idx >> 2) & 0x7) * 256 / 8) / 4;
        uint8_t blue = (((idx >> 0) & 0x3) * 256 / 4) / 4;
        
        out(VGA_PORT_DATA, red);
        out(VGA_PORT_DATA, green);
        out(VGA_PORT_DATA, blue);
    }

    // Color index 255 reserved for white
    out(VGA_PORT_DATA, 0x3F);
    out(VGA_PORT_DATA, 0x3F);
    out(VGA_PORT_DATA, 0x3F);
}

void screen_init() {
    setup_vga_mode13h();
    initialize_palette();
    
    screen_clear(0);
    screen_swap();
}