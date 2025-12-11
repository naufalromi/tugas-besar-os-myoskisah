#include "header/user/sys-wrapper.h"
#include "header/stdlib/string.h" 
#include <stdbool.h>

// --- Configuration ---
#define COLS 80
#define ROWS 25
#define PADDLE_X 2      // Paddle is fixed at column 2
#define PADDLE_H 5      // Paddle height
#define DELAY_FACTOR 15000000 // Slightly faster than snake

// Colors
#define C_BALL   0x0E // Yellow
#define C_PADDLE 0x0B // Light Cyan
#define C_WALL   0x07 // Grey
#define C_TEXT   0x0F // White

// --- Structures ---
struct Time {
    uint32_t second;
    uint32_t minute;
    uint32_t hour;
    uint32_t day;
    uint32_t month;
    uint32_t year;
};

struct Object {
    int x;
    int y;
    int dx; // Velocity X
    int dy; // Velocity Y
};

struct Paddle {
    int y;  // Only needs Y because X is fixed
};

// --- Global State ---
struct Object ball;
struct Paddle paddle;
int score;
bool running;
bool game_active;

// --- Helpers (Reused) ---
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
    // Boundary check to prevent drawing outside screen
    if(x >= 0 && x < COLS && y >= 0 && y < ROWS)
        putc(c, color, y, x); 
}

// --- Drawing Functions ---

// Draw the static walls once
void draw_walls() {
    syscall(9, 0, 0, 0); // Clear Screen

    // Top and Bottom walls
    for (int i = 0; i < COLS; i++) {
        draw_pixel(i, 0, '#', C_WALL);
        draw_pixel(i, ROWS - 1, '#', C_WALL);
    }
    // Right wall only (Left is open for death)
    for (int i = 0; i < ROWS; i++) {
        draw_pixel(COLS - 1, i, '#', C_WALL);
    }
    
    puts("PONG - Wall Ball", 0, C_TEXT, 0, 32);
}

// Draw the current score
void draw_score() {
    char buf[16];
    int i = 0;
    int temp = score;
    
    if (temp == 0) buf[i++] = '0';
    else {
        while (temp > 0) {
            buf[i++] = (temp % 10) + '0'; 
            temp /= 10; 
        }
    }

    // Draw at top right
    int x = COLS - 10;
    puts("Score: ", 0, C_TEXT, 0, x - 7);
    
    for (int j = i - 1; j >= 0; j--) {
        draw_pixel(x++, 0, buf[j], C_TEXT);
    }
}

// Draw or Erase the paddle
void render_paddle(int y, char c, uint8_t color) {
    for (int i = 0; i < PADDLE_H; i++) {
        draw_pixel(PADDLE_X, y + i, c, color);
    }
}

// --- Game Logic ---

void init_game() {
    // Get random seed
    struct Time t;
    syscall(14, (uint32_t)&t, 0, 0); 
    srand(t.second * t.minute + t.hour + next); // Mix old seed to ensure randomness

    score = 0;
    running = true;

    // Reset Paddle
    paddle.y = (ROWS / 2) - (PADDLE_H / 2);

    // Reset Ball
    ball.x = COLS / 2;
    ball.y = ROWS / 2;
    
    // Randomize initial direction
    ball.dx = (rand() % 2 == 0) ? 1 : -1;
    ball.dy = (rand() % 2 == 0) ? 1 : -1;
    
    // Ensure ball moves towards right wall initially gives player time
    if (ball.dx < 0) ball.dx = 1; 

    draw_walls();
    draw_score();
    render_paddle(paddle.y, '|', C_PADDLE);
}

void handle_input() {
    char c = getc(); // Non-blocking read
    if (c == 0) return;

    // Erase old paddle position
    render_paddle(paddle.y, ' ', 0);

    if (c == 'w') {
        if (paddle.y > 1) paddle.y--;
    }
    if (c == 's') {
        if (paddle.y < ROWS - PADDLE_H - 1) paddle.y++;
    }
    if (c == 'q') {
        running = false;
        game_active = false;
    }

    // Draw new paddle position
    render_paddle(paddle.y, '|', C_PADDLE);
}

void update() {
    // 1. Erase old ball
    draw_pixel(ball.x, ball.y, ' ', 0);

    // 2. Calculate next position
    int next_x = ball.x + ball.dx;
    int next_y = ball.y + ball.dy;

    // 3. Collision: Top and Bottom Walls
    if (next_y <= 0 || next_y >= ROWS - 1) {
        ball.dy = -ball.dy; // Bounce vertically
        next_y = ball.y + ball.dy; // Recalculate
    }

    // 4. Collision: Right Wall
    if (next_x >= COLS - 1) {
        ball.dx = -ball.dx; // Bounce horizontally
        next_x = ball.x + ball.dx;
    }

    // 5. Collision: Paddle (The critical part)
    // Check if ball X is hitting the paddle X line
    if (next_x == PADDLE_X) {
        // Check if ball Y is within the paddle's vertical range
        if (next_y >= paddle.y && next_y < paddle.y + PADDLE_H) {
            ball.dx = -ball.dx; // Bounce!
            next_x = ball.x + ball.dx;
            
            // Increase score
            score++;
            draw_score();

            // Optional: Increase difficulty (speed) every 5 points?
            // Since we use a simple delay loop, we can't easily change speed dynamically
            // without changing the loop count. 
        }
    }

    // 6. Collision: Left Wall (Game Over)
    if (next_x < 0) {
        running = false;
        return;
    }

    // 7. Apply movement
    ball.x = next_x;
    ball.y = next_y;

    // 8. Draw new ball
    draw_pixel(ball.x, ball.y, 'O', C_BALL);

    // Hide cursor
    syscall(6, 0, 0, (26 << 8) | 0);
}

void show_game_over() {
    // Clear the center area for the message
    for(int y = 10; y < 16; y++) {
        for(int x = 30; x < 50; x++) {
            draw_pixel(x, y, ' ', 0);
        }
    }

    puts("GAME OVER", 11, 0x0C, 11, 35);
    puts("Score: ", 11, C_TEXT, 12, 35);
    
    // Draw score
    char buf[16];
    int temp = score;
    int idx = 0;
    if (temp == 0) buf[idx++] = '0';
    else while (temp > 0) { buf[idx++] = (temp % 10) + '0'; temp /= 10; }
    
    for(int j=idx-1; j>=0; j--) {
        putc(buf[j], C_TEXT, 12, 42 + (idx-1-j));
    }

    puts("R: Retry  Q: Quit", 13, C_TEXT, 14, 32);

    while (true) {
        char c = getc();
        if (c == 'r') {
            game_active = true;
            break;
        }
        if (c == 'q') {
            game_active = false;
            break;
        }
    }
}

int main(void) {
    game_active = true;

    while (game_active) {
        init_game();

        // Wait for start
        puts("Press W/S to Move", 0, C_TEXT, ROWS/2 + 5, 30);
        puts("Press any key...", 0, C_TEXT, ROWS/2 + 6, 32);
        while(getc() == 0); // Wait for key
        
        // Clear instructions
        for(int x=20; x<60; x++) {
            draw_pixel(x, ROWS/2 + 5, ' ', 0);
            draw_pixel(x, ROWS/2 + 6, ' ', 0);
        }

        while (running) {
            handle_input();
            update();
            delay(DELAY_FACTOR);
        }

        if (game_active) {
            show_game_over();
        }
    }

    syscall(9, 0, 0, 0);
    return 0;
}