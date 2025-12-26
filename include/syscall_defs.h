#ifndef SYSCALL_DEFS_H
#define SYSCALL_DEFS_H

enum syscall_numbers {
    SYS_none = 0,
    SYS_fork = 1,
    SYS_exit,
    SYS_wait,
    SYS_kill,
    SYS_getpid,
    SYS_sbrk,
    SYS_open,
    SYS_read,
    SYS_write,
    SYS_close,
};

#define MAX_SYSCALL_ARGS 6
#define SYS_MAX 64

#endif

