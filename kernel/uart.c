#include "uart.h"

#define UART_BASE 0x10000000
#define UART_THR  (UART_BASE + 0x00)
#define UART_LSR  (UART_BASE + 0x05)
#define UART_LSR_EMPTY_MASK 0x40

void uart_init(void) {
    // UART 初始化可以为空，或设置波特率等
}

void uart_putc(char c) {
    while ((*(volatile unsigned char *)UART_LSR & UART_LSR_EMPTY_MASK) == 0);
    *(volatile unsigned char *)UART_THR = c;
}

void uart_puts(const char *s) {
    while (*s) {
        uart_putc(*s++);
    }
}
