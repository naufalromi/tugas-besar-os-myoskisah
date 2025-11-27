#include "header/driver/keyboard.h"
#include "header/cpu/portio.h"
#include "header/stdlib/string.h"

const char keyboard_scancode_1_to_ascii_map[256] = {
      0, 0x1B, '1', '2', '3', '4', '5', '6',  '7', '8', '9',  '0',  '-', '=', '\b', '\t',
    'q',  'w', 'e', 'r', 't', 'y', 'u', 'i',  'o', 'p', '[',  ']', '\n',   0,  'a',  's',
    'd',  'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`',   0, '\\',  'z', 'x',  'c',  'v',
    'b',  'n', 'm', ',', '.', '/',   0, '*',    0, ' ',   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0, '-',    0,    0,   0,  '+',    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,

       0, 0x1B, '!', '@', '#', '$', '%', '^',  '&', '*', '(',  ')',  '_', '+', '\b', '\t',
    'Q',  'W', 'E', 'R', 'T', 'Y', 'U', 'I',  'O', 'P', '{',  '}', '\n',   0,  'A',  'S',
    'D',  'F', 'G', 'H', 'J', 'K', 'L', ':', '"', '~',   0, '|',  'Z', 'X',  'C',  'V',
    'B',  'N', 'M', '<', '>', '?',   0, '*',    0, ' ',   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0, '-',    0,    0,   0,  '+',    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
};

struct KeyboardDriverState keyboard_state;

void keyboard_isr(void){
  uint8_t scancode = in(KEYBOARD_DATA_PORT);
  char input;
  if (scancode == EXTENDED_SCANCODE_BYTE){
    keyboard_state.read_extended_mode = true;
  } 
  else if (keyboard_state.read_extended_mode){
    switch (scancode){
      case EXT_SCANCODE_UP: keyboard_state.keyboard_buffer = EXT_SCANCODE_UP; break;
      case EXT_SCANCODE_DOWN: keyboard_state.keyboard_buffer = EXT_SCANCODE_DOWN; break;
      case EXT_SCANCODE_LEFT: keyboard_state.keyboard_buffer = EXT_SCANCODE_LEFT; break;
      case EXT_SCANCODE_RIGHT: keyboard_state.keyboard_buffer = EXT_SCANCODE_RIGHT; break;
    }
    keyboard_state.read_extended_mode = false;
  }
  else if (scancode & 0x80) {
    uint8_t make = scancode & 0x7F;
    if (make == 0x2A || make == 0x36) keyboard_state.shift_pressed = false;
    }
  else if (scancode == 0x2A || scancode == 0x36){
    keyboard_state.shift_pressed = true;
  }
  else if (!(scancode & 0x80)){
    if (keyboard_state.keyboard_input_on){
      if (keyboard_state.shift_pressed){
        input = keyboard_scancode_1_to_ascii_map[scancode + 128];
      }
      else input = keyboard_scancode_1_to_ascii_map[scancode];
      keyboard_state.keyboard_buffer = input;
    }
  }
  pic_ack(IRQ_KEYBOARD);
  return;
}

// Activate keyboard ISR / start listen keyboard & save to buffer
void keyboard_state_activate(void){
  keyboard_state.keyboard_input_on = true;
}

// Deactivate keyboard ISR / stop listening keyboard interrupt
void keyboard_state_deactivate(void){
  keyboard_state.keyboard_input_on = false;
}

// Get keyboard buffer value and flush the buffer - @param buf Pointer to char buffer
void get_keyboard_buffer(char *buf){
  *buf = keyboard_state.keyboard_buffer;
  keyboard_state.keyboard_buffer=0;
}