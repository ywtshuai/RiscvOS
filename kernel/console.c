#include "uart.h"
#include <stddef.h>
#include <stdint.h>

#define CONSOLE_WIDTH 80
#define CONSOLE_HEIGHT 25

static int cursor_x = 0;
static int cursor_y = 0;

void console_putchar(char c) {
    if (c == '\\n') {
        uart_putc('\\r'); // 先回车
        uart_putc('\\n'); // 再换行
        cursor_x = 0;
        cursor_y++;
    } else if (c == '\\r') {
        uart_putc('\\r');
        cursor_x = 0;
    } else {
        uart_putc(c);
        cursor_x++;
        if (cursor_x >= CONSOLE_WIDTH) {
            cursor_x = 0;
            cursor_y++;
        }
    }
    if (cursor_y >= CONSOLE_HEIGHT) {
        cursor_y = 0; // 简单处理，实际可滚屏
    }
}

void console_puts(const char *s) {
    while (*s) {
        console_putchar(*s++);
    }
}

void console_clear(void) {
    // 清屏只输出换行，实际可实现更复杂
    for (int i = 0; i < CONSOLE_HEIGHT; i++) {
        uart_putc('\n');
    }
    cursor_x = 0;
    cursor_y = 0;
}

void console_get_cursor(int *x, int *y) {
    if (x) *x = cursor_x;
    if (y) *y = cursor_y;
}

void console_set_cursor(int x, int y) {
    cursor_x = x;
    cursor_y = y;
}
