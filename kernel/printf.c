
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include "console.h"


static void print_number(long num, int base, int sign) {
    char buf[32];
    int i = 0;
    unsigned long n;
    if (sign && num < 0) {
        console_putchar('-');
        n = -num;
    } else {
        n = num;
    }
    do {
        buf[i++] = "0123456789abcdef"[n % base];
        n /= base;
    } while (n);
    while (i > 0) {
        console_putchar(buf[--i]);
    }
}

static void print_unsigned(unsigned long n, int base) {
    char buf[32];
    int i = 0;
    do {
        buf[i++] = "0123456789abcdef"[n % base];
        n /= base;
    } while (n);
    while (i > 0) {
        console_putchar(buf[--i]);
    }
}

int my_printf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int cnt = 0;
    for (; *fmt; fmt++) {
        if (*fmt != '%') {
            console_putchar(*fmt);
            cnt++;
            continue;
        }
        fmt++;
        switch (*fmt) {
        case 'd': {
            int d = va_arg(ap, int);
            print_number(d, 10, 1);
            break;
        }
        case 'x': {
            unsigned int x = va_arg(ap, unsigned int);
            print_unsigned(x, 16);
            break;
        }
        case 'u': {
            unsigned int u = va_arg(ap, unsigned int);
            print_unsigned(u, 10);
            break;
        }
        case 'l': { // length modifier for long: %ld, %lu, %lx
            fmt++;
            if (*fmt == 'd') {
                long ld = va_arg(ap, long);
                print_number(ld, 10, 1);
            } else if (*fmt == 'u') {
                unsigned long lu = va_arg(ap, unsigned long);
                print_unsigned(lu, 10);
            } else if (*fmt == 'x') {
                unsigned long lx = va_arg(ap, unsigned long);
                print_unsigned(lx, 16);
            } else {
                // unsupported pattern, print literally
                console_putchar('%');
                console_putchar('l');
                console_putchar(*fmt);
            }
            break;
        }
        case 's': {
            const char *s = va_arg(ap, const char *);
            if (!s) s = "(null)";
            while (*s) {
                console_putchar(*s++);
            }
            break;
        }
        case 'c': {
            char c = (char)va_arg(ap, int);
            console_putchar(c);
            break;
        }
        case 'p': { // pointer as hex (like %lx)
            unsigned long p = (unsigned long)va_arg(ap, void *);
            print_unsigned(p, 16);
            break;
        }
        case '%': {
            console_putchar('%');
            break;
        }
        default:
            console_putchar('%');
            console_putchar(*fmt);
            break;
        }
    }
    va_end(ap);
    return cnt;
}



void panic(const char *msg) {
    my_printf("[PANIC] %s\n", msg);
    while (1) {}
}

void *memset(void *dst, int c, size_t n) {
    unsigned char *p = dst;
    for (size_t i = 0; i < n; i++)
        p[i] = (unsigned char)c;
    return dst;
}
