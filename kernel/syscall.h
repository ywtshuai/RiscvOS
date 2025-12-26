#ifndef SYSCALL_H
#define SYSCALL_H

#include <stdint.h>
#include "syscall_defs.h"

struct syscall_desc {
    long (*func)(void);
    const char *name;
    int arg_count;
};

extern const struct syscall_desc syscall_table[];
extern const int syscall_table_size;
extern const char *syscall_names[SYS_MAX];
extern int debug_syscalls;

void syscall_dispatch(void);
int get_syscall_arg(int n, uint64_t *arg);
int argint(int n, int *ip);
int argaddr(int n, uint64_t *ip);
int argstr(int n, char *buf, int max);
int get_user_string(uint64_t uaddr, char *buf, int max);
int get_user_buffer(uint64_t uaddr, void *buf, int size);



#endif

