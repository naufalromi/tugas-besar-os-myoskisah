#include "header/user/sys-wrapper.h"
#include "header/stdlib/string.h" 
#include <stdbool.h>

int main(){
    puts("HELLO WORLD", strlen("HELLO WORLD"), 0x0F, 10, 35);
    puts("Press any key to quit", strlen("Press any key to quit"), 0x0F, 12, 28);
    while (true) {
        char c = getc();
        if (c != 0) break;
    }
    return 0;
}