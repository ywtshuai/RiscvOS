#include "log.h"
#include "printf.h"

// ==================== 简单内存工具 ====================

static void mem_set_local(void *dst, unsigned char v, uint32_t n) {
    unsigned char *p = (unsigned char *)dst;
    for (uint32_t i = 0; i < n; i++) {
        p[i] = v;
    }
}

static void mem_copy_local(void *dst, const void *src, uint32_t n) {
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    for (uint32_t i = 0; i < n; i++) {
        d[i] = s[i];
    }
}

// ==================== 日志头与日志状态 ====================

struct logheader {
    int n;                         // 当前事务涉及的块数
    uint32_t block[FS_NLOG];       // 被修改的实际块号
};

static struct {
    struct spinlock lock;
    int start;          // 日志区起始块号（superblock 中的 logstart）
    int size;           // 日志块数量（superblock 中的 nlog）
    int dev;            // 设备号
    int outstanding;    // 正在进行的事务中的操作数
    int committing;     // 是否正在提交
    struct logheader lh;
} log;

// 从磁盘读取日志头
static void read_head(void) {
    struct buf *bp = get_block(log.dev, (uint32_t)log.start);
    if (!bp) return;
    mem_copy_local(&log.lh, bp->data, sizeof(struct logheader));
    put_block(bp);
}

// 将当前日志头写回磁盘
static void write_head(void) {
    struct buf *bp = get_block(log.dev, (uint32_t)log.start);
    if (!bp) return;
    mem_set_local(bp->data, 0, FS_BLOCK_SIZE);
    mem_copy_local(bp->data, &log.lh, sizeof(struct logheader));
    bp->dirty = 1;
    // 头块直接写回磁盘即可
    disk_write(log.dev, (uint32_t)log.start, bp->data);
    put_block(bp);
}

// 将日志区中的块回放到其真实位置
static void install_trans(void) {
    for (int i = 0; i < log.lh.n; i++) {
        uint32_t logbn = (uint32_t)(log.start + 1 + i);
        uint32_t dstbn = log.lh.block[i];
        struct buf *bp = get_block(log.dev, logbn);
        if (!bp) continue;
        // 将日志块内容写回真实数据块位置
        disk_write(log.dev, dstbn, bp->data);
        put_block(bp);
    }
}

// 从日志中恢复（系统启动时调用）
void recover_from_log(void) {
    read_head();
    if (log.lh.n > 0) {
        my_printf("[LOG] recover: installing %d blocks\n", log.lh.n);
        install_trans();
        // 清空日志头
        log.lh.n = 0;
        write_head();
    }
}

// 初始化日志系统（在 superblock 初始化之后调用）
void initlog(int dev) {
    initlock(&log.lock, "log");
    log.dev = dev;
    log.start = (int)sb.logstart;
    log.size = (int)sb.nlog;
    log.outstanding = 0;
    log.committing = 0;
    log.lh.n = 0;

    my_printf("[LOG] init: start=%d size=%d\n", log.start, log.size);
    recover_from_log();
}

// ==================== 事务管理接口 ====================

void begin_op(void) {
    acquire(&log.lock);
    for (;;) {
        if (log.committing) {
            // 正在提交，简单自旋等待
            release(&log.lock);
            // busy-wait 简化实现
            acquire(&log.lock);
        } else {
            // 保守估计：每个操作最多写 FS_NDIRECT 块，避免日志溢出
            if (log.lh.n + (log.outstanding + 1) * FS_NDIRECT > log.size - 1) {
                // 日志空间不足，等待已有事务提交
                release(&log.lock);
                acquire(&log.lock);
            } else {
                log.outstanding++;
                release(&log.lock);
                break;
            }
        }
    }
}

static void commit(void) {
    if (log.lh.n > 0) {
        // 1) 将缓存中的被修改块写入日志区
        for (int i = 0; i < log.lh.n; i++) {
            uint32_t to = (uint32_t)(log.start + 1 + i);
            uint32_t from = log.lh.block[i];
            struct buf *bp = get_block(log.dev, from);
            if (!bp) continue;
            disk_write(log.dev, to, bp->data);
            put_block(bp);
        }

        // 2) 写入日志头，标记日志有效
        write_head();

        // 3) 将日志内容安装到真是数据块位置
        install_trans();

        // 4) 清空日志头并写回
        log.lh.n = 0;
        write_head();
    }
}

void end_op(void) {
    acquire(&log.lock);
    log.outstanding--;
    if (log.outstanding < 0) {
        my_printf("[LOG] end_op: negative outstanding\n");
        log.outstanding = 0;
    }
    if (log.outstanding == 0) {
        // 开始提交
        log.committing = 1;
        commit();
        log.committing = 0;
    }
    release(&log.lock);
}

// ==================== 日志写接口 ====================

// 将缓冲区标记为参与当前事务：只记录块号，不立即写盘
void log_write(struct buf *b) {
    acquire(&log.lock);

    // 如果该块已经在日志中，则不重复记录
    for (int i = 0; i < log.lh.n; i++) {
        if (log.lh.block[i] == b->blockno) {
            release(&log.lock);
            return;
        }
    }

    if (log.lh.n >= FS_NLOG) {
        my_printf("[LOG] log_write: log is full\n");
        release(&log.lock);
        return;
    }

    log.lh.block[log.lh.n] = b->blockno;
    log.lh.n++;

    // 由日志系统接管写回，避免直接写盘
    b->dirty = 0;

    release(&log.lock);
}


