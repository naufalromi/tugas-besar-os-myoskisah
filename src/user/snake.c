#include "header/user/sys-wrapper.h"
#include "header/stdlib/string.h" 
#include <stdbool.h>

// --- 1. Define Time Struct Locally ---
struct Time {
    uint32_t second;
    uint32_t minute;
    uint32_t hour;
    uint32_t day;
    uint32_t month;
    uint32_t year;
};

// Define Screen Bounds
#define COLS 80
#define ROWS 25

// Colors
#define C_SNAKE 0x0A // Light Green
#define C_FOOD  0x0C // Light Red
#define C_WALL  0x07 // Grey
#define C_TEXT  0x0F // White

struct Point {
    int x;
    int y;
};

// Global State
struct Point snake[100]; 
int snake_len;
struct Point food;
int dir_x; 
int dir_y;
int score;
bool running;
bool game_active; // Controls the main restart loop

// --- Helper Functions ---

unsigned long int next = 1;

int rand(void) {
    next = next * 1103515245 + 12345;
    return (unsigned int)(next / 65536) % 32768;
}

void srand(unsigned int seed) {
    next = seed;
}

void delay(int count) {
    for (volatile int i = 0; i < count; i++);
}

void draw_pixel(int x, int y, char c, uint8_t color) {
    putc(c, color, y, x); 
}

// --- NEW: Live Scoreboard Helper ---
void draw_score_live(int current_score) {
    char* label = "Score: ";
    int x = 2; 
    int y = 0; 
    
    // Draw "Score: " label
    for (int i = 0; label[i] != '\0'; i++) {
        draw_pixel(x + i, y, label[i], 0x0F); 
    }
    x += 7; 

    // Convert Integer to String
    char buf[16];
    int i = 0;
    
    if (current_score == 0) {
        buf[i++] = '0';
    } else {
        int temp = current_score;
        while (temp > 0) {
            buf[i++] = (temp % 10) + '0'; 
            temp /= 10; 
        }
    }

    // Draw Digits
    for (int j = i - 1; j >= 0; j--) {
        draw_pixel(x++, y, buf[j], 0x0F);
    }
    draw_pixel(x, y, ' ', 0x0F); // Clear trailing digit
}

void spawn_food() {
    food.x = (rand() % (COLS - 2)) + 1; 
    food.y = (rand() % (ROWS - 2)) + 1;
}

void draw_board() {
    syscall(9, 0, 0, 0); // Clear Screen

    // Draw Top and Bottom Borders
    for (int i = 0; i < COLS; i++) {
        draw_pixel(i, 0, '#', C_WALL);
        draw_pixel(i, ROWS - 1, '#', C_WALL);
    }
    // Draw Side Borders
    for (int i = 0; i < ROWS; i++) {
        draw_pixel(0, i, '#', C_WALL);
        draw_pixel(COLS - 1, i, '#', C_WALL);
    }
    
    // Draw Initial Score
    draw_score_live(score);
    
    // Draw Instructions (Bottom Right)
    puts("Q: Quit", 0, 0x07, 0, 70);
}

// --- Game Logic ---

void reset_game() {
    snake_len = 3;
    score = 0;
    dir_x = 1;
    dir_y = 0;
    running = true;

    snake[0].x = 40; snake[0].y = 12;
    snake[1].x = 39; snake[1].y = 12;
    snake[2].x = 38; snake[2].y = 12;
    
    struct Time t;
    syscall(14, (uint32_t)&t, 0, 0); 
    srand(t.second * t.minute + t.hour); 
    
    spawn_food();
}

void handle_input() {
    char c = getc(); 
    if (c == 0) return; 

    if (c == 'w' && dir_y == 0) { dir_x = 0; dir_y = -1; }
    if (c == 's' && dir_y == 0) { dir_x = 0; dir_y = 1; }
    if (c == 'a' && dir_x == 0) { dir_x = -1; dir_y = 0; }
    if (c == 'd' && dir_x == 0) { dir_x = 1; dir_y = 0; }
    if (c == 'q') {
        running = false; 
        game_active = false; // Exit completely
    }
}

void update() {
    struct Point new_head;
    new_head.x = snake[0].x + dir_x;
    new_head.y = snake[0].y + dir_y;

    // Wall Collision
    if (new_head.x <= 0 || new_head.x >= COLS - 1 || 
        new_head.y <= 0 || new_head.y >= ROWS - 1) {
        running = false;
        return;
    }

    // Self Collision
    for (int i = 0; i < snake_len; i++) {
        if (new_head.x == snake[i].x && new_head.y == snake[i].y) {
            running = false;
            return;
        }
    }

    struct Point tail = snake[snake_len - 1];

    for (int i = snake_len - 1; i > 0; i--) {
        snake[i] = snake[i - 1];
    }
    snake[0] = new_head;

    // Eat Food
    if (new_head.x == food.x && new_head.y == food.y) {
        score++;
        snake_len++;
        snake[snake_len - 1] = tail; 
        spawn_food();
        draw_pixel(food.x, food.y, '@', C_FOOD);
        draw_score_live(score); // Update Score
    } else {
        draw_pixel(tail.x, tail.y, ' ', 0);
    }

    draw_pixel(snake[0].x, snake[0].y, 'O', C_SNAKE);
    
    // Hide Cursor
    syscall(6, 0, 0, (26 << 8) | 0); 
}

void show_start_screen() {
    syscall(9, 0, 0, 0); // Clear
    puts("SNAKE GAME", 10, C_SNAKE, 10, 35);
    puts("Press any key to start...", 25, C_TEXT, 12, 28);
    
    while (true) {
        char c = getc();
        if (c != 0) break;
    }
}

void show_game_over() {
    syscall(9, 0, 0, 0); // Clear
    puts("GAME OVER", 9, 0x0C, 10, 35);
    
    // Show Final Score
    char score_msg[32] = "Final Score: ";
    puts(score_msg, 13, C_TEXT, 12, 33);
    
    // Draw score number manually since no printf
    char buf[16];
    int idx = 0;
    int temp = score;
    if (temp == 0) buf[idx++] = '0';
    else {
        while (temp > 0) {
            buf[idx++] = (temp % 10) + '0';
            temp /= 10;
        }
    }
    int col = 33 + 13;
    for (int j = idx - 1; j >= 0; j--) {
        draw_pixel(col++, 12, buf[j], C_TEXT);
    }

    puts("Press 'r' to restart or 'q' to quit", 35, C_TEXT, 15, 23);
    
    while (true) {
        char c = getc();
        if (c == 'r') {
            game_active = true; // Restart
            break;
        }
        if (c == 'q') {
            game_active = false; // Quit
            break;
        }
    }
}

int main(void) {
    show_start_screen();
    
    game_active = true;

    while (game_active) {
        reset_game();
        draw_board();
        draw_pixel(food.x, food.y, '@', C_FOOD);

        while (running) {
            handle_input();
            update();
            // SLOWER SPEED: Increased delay from 8M to 20M
            // delay(20000000); 
            delay(1000);
        }

        if (game_active) {
            show_game_over();
        }
    }

    syscall(9, 0, 0, 0); // Final Clear
    return 0;
}