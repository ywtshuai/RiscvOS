#include "file.h"
#include "scheduler.h"
#include "printf.h"

// ==================== 全局 file table ====================

static struct {
    struct spinlock lock;
    struct file file[NFILE];
    int inited;
} ftable;

void fileinit(void) {
    if (!ftable.inited) {
        initlock(&ftable.lock, "ftable");
        for (int i = 0; i < NFILE; i++) {
            ftable.file[i].type = FD_NONE;
            ftable.file[i].ref = 0;
            ftable.file[i].readable = 0;
            ftable.file[i].writable = 0;
            ftable.file[i].ip = 0;
            ftable.file[i].off = 0;
        }
        ftable.inited = 1;
        my_printf("[FILE] file table initialized, NFILE=%d\n", NFILE);
    }
}

struct file *filealloc(void) {
    fileinit();
    acquire(&ftable.lock);
    for (int i = 0; i < NFILE; i++) {
        if (ftable.file[i].ref == 0) {
            ftable.file[i].ref = 1;
            release(&ftable.lock);
            return &ftable.file[i];
        }
    }
    release(&ftable.lock);
    my_printf("[FILE] filealloc: no free file\n");
    return 0;
}

struct file *filedup(struct file *f) {
    if (!f) return 0;
    fileinit();
    acquire(&ftable.lock);
    if (f->ref < 1) {
        my_printf("[FILE] filedup: bad ref\n");
        release(&ftable.lock);
        return 0;
    }
    f->ref++;
    release(&ftable.lock);
    return f;
}

void fileclose(struct file *f) {
    if (!f) return;
    fileinit();
    acquire(&ftable.lock);
    if (f->ref < 1) {
        my_printf("[FILE] fileclose: bad ref\n");
        release(&ftable.lock);
        return;
    }
    f->ref--;
    if (f->ref > 0) {
        release(&ftable.lock);
        return;
    }

    // 最后一个引用释放：真正关闭
    int type = f->type;
    struct inode *ip = f->ip;

    f->type = FD_NONE;
    f->readable = 0;
    f->writable = 0;
    f->ip = 0;
    f->off = 0;

    release(&ftable.lock);

    if (type == FD_INODE && ip != 0) {
        iput(ip);
    }
}

int fileread(struct file *f, uint8_t *addr, int n) {
    if (!f || !addr || n < 0) {
        return -1;
    }
    if (!f->readable) {
        return -1;
    }
    if (f->type != FD_INODE || f->ip == 0) {
        return -1;
    }

    int r = readi(f->ip, addr, f->off, (uint32_t)n);
    if (r > 0) {
        f->off += (uint32_t)r;
    }
    return r;
}

int filewrite(struct file *f, const uint8_t *addr, int n) {
    if (!f || !addr || n < 0) {
        return -1;
    }
    if (!f->writable) {
        return -1;
    }
    if (f->type != FD_INODE || f->ip == 0) {
        return -1;
    }

    int r = writei(f->ip, addr, f->off, (uint32_t)n);
    if (r > 0) {
        f->off += (uint32_t)r;
    }
    return r;
}


