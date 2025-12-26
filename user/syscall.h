#ifndef USER_SYSCALL_H
#define USER_SYSCALL_H

#include <stddef.h>
#include "syscall_defs.h"

static inline long __syscall0(int num)
{
    register long a0 asm("a0");
    register long a7 asm("a7") = num;
    asm volatile("ecall"
                 : "=r"(a0)
                 : "r"(a7)
                 : "memory");
    return a0;
}

static inline long __syscall1(int num, long arg0)
{
    register long a0 asm("a0") = arg0;
    register long a7 asm("a7") = num;
    asm volatile("ecall"
                 : "+r"(a0)
                 : "r"(a7)
                 : "memory");
    return a0;
}

static inline long __syscall2(int num, long arg0, long arg1)
{
    register long a0 asm("a0") = arg0;
    register long a1 asm("a1") = arg1;
    register long a7 asm("a7") = num;
    asm volatile("ecall"
                 : "+r"(a0)
                 : "r"(a1), "r"(a7)
                 : "memory");
    return a0;
}

static inline long __syscall3(int num, long arg0, long arg1, long arg2)
{
    register long a0 asm("a0") = arg0;
    register long a1 asm("a1") = arg1;
    register long a2 asm("a2") = arg2;
    register long a7 asm("a7") = num;
    asm volatile("ecall"
                 : "+r"(a0)
                 : "r"(a1), "r"(a2), "r"(a7)
                 : "memory");
    return a0;
}

static inline int fork(void)
{
    return (int)__syscall0(SYS_fork);
}

static inline int getpid(void)
{
    return (int)__syscall0(SYS_getpid);
}

static inline void exit(int status) __attribute__((noreturn));
static inline void exit(int status)
{
    __syscall1(SYS_exit, status);
    while (1) { }
}

static inline int wait(int *status)
{
    return (int)__syscall1(SYS_wait, (long)status);
}

static inline int kill(int pid)
{
    return (int)__syscall1(SYS_kill, pid);
}

static inline void *sbrk(int increment)
{
    return (void *)__syscall1(SYS_sbrk, increment);
}

static inline int open(const char *path, int flags)
{
    return (int)__syscall2(SYS_open, (long)path, flags);
}

static inline int close(int fd)
{
    return (int)__syscall1(SYS_close, fd);
}

static inline int read(int fd, void *buf, size_t count)
{
    return (int)__syscall3(SYS_read, fd, (long)buf, count);
}

static inline int write(int fd, const void *buf, size_t count)
{
    return (int)__syscall3(SYS_write, fd, (long)buf, count);
}

#endif

