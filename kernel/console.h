#include <stddef.h>
void panic(const char *msg);
#ifndef CONSOLE_H
#define CONSOLE_H

void console_putchar(char c);
void console_puts(const char *s);
void console_clear(void);
void console_get_cursor(int *x, int *y);
void console_set_cursor(int x, int y);

#endif
