#include "syscall.h"
#include "scheduler.h"
#include "fs.h"
#include "file.h"
#include "vm.h"
#include "console.h"
#include "syscall_kern_test.h"
#include "fcntl.h"

#define SYSCALL_IOBUF 128

static int strncmp_local(const char *a, const char *b, int n) {
    for (int i = 0; i < n; i++) {
        char ca = a[i];
        char cb = b[i];
        if (ca != cb) {
            return ca - cb;
        }
        if (ca == 0) {
            return 0;
        }
    }
    return 0;
}

static int is_console_path(const char *path) {
    return strncmp_local(path, "/dev/console", 13) == 0;
}

// ==================== 进程级文件描述符工具函数 ====================

// 从当前进程的 ofile[] 中分配一个 fd
static int fdalloc(struct file *f) {
    struct proc *p = myproc();
    if (!p || !f) return -1;
    for (int fd = 0; fd < 16; fd++) {
        if (p->ofile[fd] == 0) {
            p->ofile[fd] = f;
            return fd;
        }
    }
    return -1;
}

// 打开文件：支持普通文件（走 fs_create/namei + file/inode），保留 /dev/console 特例
long sys_open(void) {
    char path[128];
    int flags = 0;
    if (argstr(0, path, sizeof(path)) < 0 || argint(1, &flags) < 0) {
        return -1;
    }
    // 仍然保留 /dev/console 特例，简化实验兼容性
    if (is_console_path(path)) {
        return 1; // 使用标准输出描述符
    }

    struct inode *ip;
    if (flags & O_CREATE) {
        ip = fs_create(path, T_FILE);
    } else {
        ip = namei(path);
    }
    if (!ip) {
        return -1;
    }

    // 分配 file 结构
    struct file *f = filealloc();
    if (!f) {
        iput(ip);
        return -1;
    }

    f->type = FD_INODE;
    f->ref = 1;
    f->readable = 1;
    f->writable = 1;
    f->ip = ip;
    f->off = 0;

    int fd = fdalloc(f);
    if (fd < 0) {
        fileclose(f);
        return -1;
    }
    return fd;
}

// 关闭文件描述符
long sys_close(void) {
    int fd = 0;
    if (argint(0, &fd) < 0) {
        return -1;
    }
    if (fd < 0 || fd >= 16) {
        return -1;
    }

    struct proc *p = myproc();
    if (!p) return -1;

    struct file *f = p->ofile[fd];
    if (!f) {
        return -1;
    }
    p->ofile[fd] = 0;
    fileclose(f);
    return 0;
}

// 读：fd==0 仍然返回 EOF，其它 fd 走 file 层
long sys_read(void) {
    int fd = 0;
    uint64_t buf = 0;
    int count = 0;
    if (argint(0, &fd) < 0 || argaddr(1, &buf) < 0 || argint(2, &count) < 0) {
        return -1;
    }
    if (count < 0) {
        return -1;
    }
    if (fd == 0) {
        // 暂不支持实际输入，返回0表示EOF
        return 0;
    }

    struct proc *p = myproc();
    if (!p) return -1;
    if (fd < 0 || fd >= 16) return -1;

    struct file *f = p->ofile[fd];
    if (!f) return -1;

    char tmp[SYSCALL_IOBUF];
    int done = 0;

    while (done < count) {
        int chunk = count - done;
        if (chunk > SYSCALL_IOBUF) chunk = SYSCALL_IOBUF;

        int r = fileread(f, (uint8_t *)tmp, chunk);
        if (r < 0) return -1;
        if (r == 0) break; // EOF

        if (copyout(p->pagetable, buf + done, tmp, r) < 0) {
            return -1;
        }
        done += r;
        if (r < chunk) break; // 一次读满之前就 EOF 了
    }

    return done;
}

// 写：fd==1/2 仍然直接写控制台，其它 fd 走 file 层
long sys_write(void) {
    int fd = 0;
    uint64_t buf = 0;
    int count = 0;
    if (argint(0, &fd) < 0 || argaddr(1, &buf) < 0 || argint(2, &count) < 0) {
        return -1;
    }
    if (count < 0) {
        return -1;
    }
    // 标准输出/错误：沿用原有行为
    if (fd == 1 || fd == 2) {
        struct proc *p = myproc();
        if (p == 0) {
            return -1;
        }
        
        char tmp[SYSCALL_IOBUF];
        int written = 0;
        while (written < count) {
            int chunk = count - written;
            if (chunk > SYSCALL_IOBUF) {
                chunk = SYSCALL_IOBUF;
            }
            if (copyin(p->pagetable, tmp, buf + written, chunk) < 0) {
                return -1;
            }
            for (int i = 0; i < chunk; i++) {
                console_putchar(tmp[i]);
            }
            written += chunk;
        }
        return written;
    }

    // 普通文件写：通过 file 层
    struct proc *p = myproc();
    if (!p) return -1;
    if (fd < 0 || fd >= 16) return -1;

    struct file *f = p->ofile[fd];
    if (!f) return -1;

    char tmp[SYSCALL_IOBUF];
    int written = 0;

    struct proc *p = myproc();
    while (written < count) {
        int chunk = count - written;
        if (chunk > SYSCALL_IOBUF) {
            chunk = SYSCALL_IOBUF;
        }
        if (copyin(p->pagetable, tmp, buf + written, chunk) < 0) {
            return -1;
        }
        int r = filewrite(f, (const uint8_t *)tmp, chunk);
        if (r < 0) return -1;
        written += r;
        if (r < chunk) break;
    }
    return written;
}

// ==================== 内核态测试专用接口 ====================
// 这些接口直接使用内核指针，不做用户页表检查

// 内核态测试使用的简单strcmp
static int k_strcmp(const char *a, const char *b) {
    while (*a && *b && *a == *b) {
        a++;
        b++;
    }
    return (unsigned char)*a - (unsigned char)*b;
}

int k_open(const char *path, int flags) {
    (void)flags;
    if (!path) return -1;
    if (k_strcmp(path, "/dev/console") == 0) {
        return 1; // 用1作为控制台fd
    }
    return -1;
}

int k_close(int fd) {
    (void)fd;
    return 0;
}

int k_read(int fd, char *buf, int count) {
    (void)fd;
    (void)buf;
    if (count < 0) return -1;
    // 暂不支持输入，返回0表示EOF
    return 0;
}

int k_write(int fd, const char *buf, int count) {
    if (count < 0) return -1;
    if (fd != 1 && fd != 2) return -1;
    if (!buf) return -1;
    for (int i = 0; i < count; i++) {
        console_putchar(buf[i]);
    }
    return count;
}

