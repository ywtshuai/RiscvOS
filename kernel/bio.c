#include "fs.h"
#include "scheduler.h"
#include "printf.h"
#include "log.h"

// ==================== 底层“内存磁盘”实现 ====================
// 这一层相当于一个极简的块设备驱动，后续可以替换为真正的设备驱动。

static unsigned char disk_data[FS_NBLOCKS][FS_BLOCK_SIZE];

void disk_read(uint32_t dev, uint32_t blockno, void *dst) {
    (void)dev;
    if (blockno >= FS_NBLOCKS) {
        my_printf("[BIO] disk_read: invalid block %u\n", blockno);
        return;
    }
    unsigned char *p = disk_data[blockno];
    unsigned char *d = (unsigned char *)dst;
    for (uint32_t i = 0; i < FS_BLOCK_SIZE; i++) {
        d[i] = p[i];
    }
}

void disk_write(uint32_t dev, uint32_t blockno, const void *src) {
    (void)dev;
    if (blockno >= FS_NBLOCKS) {
        my_printf("[BIO] disk_write: invalid block %u\n", blockno);
        return;
    }
    const unsigned char *s = (const unsigned char *)src;
    unsigned char *p = disk_data[blockno];
    for (uint32_t i = 0; i < FS_BLOCK_SIZE; i++) {
        p[i] = s[i];
    }
}

// ==================== 块缓存（buffer cache） ====================
// 仿照 xv6 的 bio.c，使用简单的全局缓存 + LRU 链表。

#define NBUF 32

struct buf {
    uint32_t dev;
    uint32_t blockno;
    int valid;      // 数据是否有效
    int dirty;      // 是否被修改过（需要写回）
    int refcnt;     // 引用计数
    struct buf *prev;
    struct buf *next;
    unsigned char data[FS_BLOCK_SIZE];
};

static struct {
    struct spinlock lock;
    struct buf buf[NBUF];
    struct buf head; // 双向循环链表头（哨兵）
} bcache;

static void bcache_insert_head(struct buf *b) {
    // 插入到 head 之后（MRU）
    b->next = bcache.head.next;
    b->prev = &bcache.head;
    bcache.head.next->prev = b;
    bcache.head.next = b;
}

static void bcache_remove(struct buf *b) {
    b->prev->next = b->next;
    b->next->prev = b->prev;
}

void binit(void) {
    initlock(&bcache.lock, "bcache");

    // 初始化双向循环链表头
    bcache.head.prev = &bcache.head;
    bcache.head.next = &bcache.head;

    // 初始化每个 buf，并插入到链表中
    for (int i = 0; i < NBUF; i++) {
        struct buf *b = &bcache.buf[i];
        b->dev = 0;
        b->blockno = 0;
        b->valid = 0;
        b->dirty = 0;
        b->refcnt = 0;
        bcache_insert_head(b);
    }

    my_printf("[BIO] buffer cache initialized, NBUF=%d\n", NBUF);
}

// 在缓存中查找或分配一个 buf（不做磁盘 IO）
static struct buf *bget(uint32_t dev, uint32_t blockno) {
    acquire(&bcache.lock);

    // 1) 先在缓存里查找
    for (struct buf *b = bcache.head.next; b != &bcache.head; b = b->next) {
        if (b->dev == dev && b->blockno == blockno) {
            b->refcnt++;
            // 移动到链表头（MRU）
            bcache_remove(b);
            bcache_insert_head(b);
            release(&bcache.lock);
            return b;
        }
    }

    // 2) 没找到，选择一个 LRU、未被引用的 buf 进行替换
    for (struct buf *b = bcache.head.prev; b != &bcache.head; b = b->prev) {
        if (b->refcnt == 0) {
            // 如果是脏的，先写回磁盘
            if (b->dirty && b->valid) {
                disk_write(b->dev, b->blockno, b->data);
                b->dirty = 0;
            }
            b->dev = dev;
            b->blockno = blockno;
            b->valid = 0;
            b->dirty = 0;
            b->refcnt = 1;
            // 移动到头部
            bcache_remove(b);
            bcache_insert_head(b);
            release(&bcache.lock);
            return b;
        }
    }

    release(&bcache.lock);
    my_printf("[BIO] bget: no available buffer for dev=%u blk=%u\n", dev, blockno);
    return 0;
}

struct buf *get_block(uint32_t dev, uint32_t blockno) {
    struct buf *b = bget(dev, blockno);
    if (!b) return 0;
    if (!b->valid) {
        disk_read(dev, blockno, b->data);
        b->valid = 1;
    }
    return b;
}

void put_block(struct buf *b) {
    if (!b) return;
    acquire(&bcache.lock);
    if (b->refcnt <= 0) {
        my_printf("[BIO] put_block: refcnt already 0 for blk=%u\n", b->blockno);
        release(&bcache.lock);
        return;
    }
    b->refcnt--;
    // 当 refcnt 降为 0 时，它已经在 LRU 链表中，无需额外处理
    release(&bcache.lock);
}

void sync_block(struct buf *b) {
    if (!b) return;
    if (b->dirty && b->valid) {
        // 交给日志系统管理写入
        log_write(b);
    }
}

void flush_all_blocks(uint32_t dev) {
    acquire(&bcache.lock);
    for (struct buf *b = bcache.head.next; b != &bcache.head; b = b->next) {
        if (b->dev == dev && b->dirty && b->valid) {
            // 临时增加 refcnt，避免被回收
            b->refcnt++;
            release(&bcache.lock);

            disk_write(b->dev, b->blockno, b->data);

            acquire(&bcache.lock);
            b->dirty = 0;
            b->refcnt--;
        }
    }
    release(&bcache.lock);
}

// ==================== 简单自测：验证块缓存读写 ====================

void fs_test_buffer_cache(void) {
    my_printf("[FS] buffer cache basic test...\n");

    binit();

    uint32_t dev = 0;
    uint32_t blk = 10;

    const char msg[] = "Hello buffer cache";
    const int msg_len = (int)(sizeof(msg) - 1); // 不包括结尾 0

    // 1) 获取块，写入数据并同步
    struct buf *b = get_block(dev, blk);
    if (!b) {
        my_printf("[FS] buffer cache test: get_block failed\n");
        return;
    }
    for (int i = 0; i < FS_BLOCK_SIZE; i++) {
        b->data[i] = 0;
    }
    for (int i = 0; i < msg_len; i++) {
        b->data[i] = (unsigned char)msg[i];
    }
    b->dirty = 1;
    sync_block(b);
    put_block(b);

    // 2) 重新读取同一个块，检查内容是否一致
    struct buf *b2 = get_block(dev, blk);
    if (!b2) {
        my_printf("[FS] buffer cache test: get_block (2) failed\n");
        return;
    }

    int ok = 1;
    for (int i = 0; i < msg_len; i++) {
        if (b2->data[i] != (unsigned char)msg[i]) {
            ok = 0;
            break;
        }
    }

    if (ok) {
        my_printf("[FS] buffer cache test: PASSED\n");
    } else {
        my_printf("[FS] buffer cache test: FAILED\n");
    }

    put_block(b2);
}


