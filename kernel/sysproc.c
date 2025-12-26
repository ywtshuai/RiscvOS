#include "syscall.h"
#include "scheduler.h"
#include "vm.h"
#include "printf.h"

// 创建子进程
long sys_fork(void) {
    return fork();
}

// 退出当前进程，返回状态由用户传入
long sys_exit(void) {
    int status = 0;
    if (argint(0, &status) < 0) {
        status = -1;
    }
    exit(status);
    return 0;
}

// 等待子进程退出，可选写回状态到用户空间
long sys_wait(void) {
    uint64_t addr = 0;
    if (argaddr(0, &addr) < 0) {
        return -1;
    }
    int status = 0;
    int pid = wait(&status);
    if (pid < 0) {
        return -1;
    }
    if (addr != 0) {
        if (copyout(myproc()->pagetable, addr, &status, sizeof(status)) < 0) {
            return -1;
        }
    }
    return pid;
}

// 向指定pid发送终止信号
long sys_kill(void) {
    int pid = 0;
    if (argint(0, &pid) < 0) {
        return -1;
    }
    return kill(pid);
}

// 获取当前进程pid
long sys_getpid(void) {
    struct proc *p = myproc();
    return p ? p->pid : -1;
}

// 调整进程数据段大小，返回旧的brk地址
long sys_sbrk(void) {
    int n = 0;
    if (argint(0, &n) < 0) {
        return -1;
    }
    struct proc *p = myproc();
    if (p == 0) {
        return -1;
    }
    uint64_t addr = p->size;
    if (growproc(n) < 0) {
        return -1;
    }
    return addr;
}

