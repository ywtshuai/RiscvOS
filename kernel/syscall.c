#include "syscall.h"
#include "scheduler.h"
#include "trap.h"
#include "printf.h"
#include "vm.h"

static uint64_t argraw(int n);

long sys_fork(void);
long sys_exit(void);
long sys_wait(void);
long sys_kill(void);
long sys_getpid(void);
long sys_sbrk(void);
long sys_open(void);
long sys_read(void);
long sys_write(void);
long sys_close(void);

int debug_syscalls = 0;

// 系统调用表：索引为系统调用号，包含处理函数与名称
const struct syscall_desc syscall_table[SYS_MAX] = {
    [SYS_fork]  = { sys_fork,   "fork",   0 },
    [SYS_exit]  = { sys_exit,   "exit",   1 },
    [SYS_wait]  = { sys_wait,   "wait",   1 },
    [SYS_kill]  = { sys_kill,   "kill",   1 },
    [SYS_getpid]= { sys_getpid, "getpid", 0 },
    [SYS_sbrk]  = { sys_sbrk,   "sbrk",   1 },
    [SYS_open]  = { sys_open,   "open",   2 },
    [SYS_read]  = { sys_read,   "read",   3 },
    [SYS_write] = { sys_write,  "write",  3 },
    [SYS_close] = { sys_close,  "close",  1 },
};

const int syscall_table_size = SYS_MAX;

const char *syscall_names[SYS_MAX] = {
    [SYS_fork]   = "fork",
    [SYS_exit]   = "exit",
    [SYS_wait]   = "wait",
    [SYS_kill]   = "kill",
    [SYS_getpid] = "getpid",
    [SYS_sbrk]   = "sbrk",
    [SYS_open]   = "open",
    [SYS_read]   = "read",
    [SYS_write]  = "write",
    [SYS_close]  = "close",
};

// 由陷入内核的trap处理流程调用，根据a7中的编号分发系统调用
void syscall_dispatch(void) {
    struct proc *p = myproc();
    if (p == 0 || p->trapframe == 0) {
        return;
    }
    
    int num = (int)p->trapframe->a7;
    long ret = -1;
    
    if (num > 0 && num < syscall_table_size) {
        const struct syscall_desc *desc = &syscall_table[num];
        if (desc->func) {
            if (debug_syscalls) {
                const char *name = desc->name ? desc->name : "unknown";
                my_printf("[SYSCALL] pid=%d num=%d (%s)\n", p->pid, num, name);
            }
            ret = desc->func();
        } else {
            my_printf("[SYSCALL] pid=%d unknown handler for num=%d\n", p->pid, num);
        }
    } else {
        my_printf("[SYSCALL] pid=%d invalid syscall %d\n", p->pid, num);
    }
    
    p->trapframe->a0 = ret;
}

// 从当前进程trapframe读取第n个原始参数
static uint64_t argraw(int n) {
    struct proc *p = myproc();
    if (p == 0 || p->trapframe == 0) {
        return 0;
    }
    switch (n) {
        case 0: return p->trapframe->a0;
        case 1: return p->trapframe->a1;
        case 2: return p->trapframe->a2;
        case 3: return p->trapframe->a3;
        case 4: return p->trapframe->a4;
        case 5: return p->trapframe->a5;
        default: return 0;
    }
}

// 通用参数获取，做边界与空指针检查
int get_syscall_arg(int n, uint64_t *arg) {
    if (n < 0 || n >= MAX_SYSCALL_ARGS || arg == 0) {
        return -1;
    }
    *arg = argraw(n);
    return 0;
}

// 取整型参数
int argint(int n, int *ip) {
    uint64_t x = 0;
    if (get_syscall_arg(n, &x) < 0) {
        return -1;
    }
    if (ip) {
        *ip = (int)x;
    }
    return 0;
}

// 取地址参数（无额外校验）
int argaddr(int n, uint64_t *ip) {
    return get_syscall_arg(n, ip);
}

// 将用户态字符串拷贝到内核缓冲区，长度不超过max
int argstr(int n, char *buf, int max) {
    uint64_t addr = 0;
    if (buf == 0 || max <= 0) {
        return -1;
    }
    if (get_syscall_arg(n, &addr) < 0) {
        return -1;
    }
    return get_user_string(addr, buf, max);
}

// 从用户空间安全拷贝字符串
int get_user_string(uint64_t uaddr, char *buf, int max) {
    struct proc *p = myproc();
    if (p == 0) {
        return -1;
    }
    return copyinstr(p->pagetable, buf, uaddr, (uint64_t)max);
}

// 从用户空间安全拷贝定长缓冲区
int get_user_buffer(uint64_t uaddr, void *buf, int size) {
    struct proc *p = myproc();
    if (p == 0) {
        return -1;
    }
    return copyin(p->pagetable, buf, uaddr, (uint64_t)size);
}

