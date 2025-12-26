#include "fs.h"
#include "printf.h"

// ==================== 超级块全局实例 ====================

struct superblock sb;

// ==================== inode cache ====================

#define NINODE 50

static struct {
    struct spinlock lock;
    struct inode inode[NINODE];
    int inited;
} icache;

static void icache_init_once(void) {
    if (!icache.inited) {
        initlock(&icache.lock, "icache");
        for (int i = 0; i < NINODE; i++) {
            icache.inode[i].ref = 0;
            icache.inode[i].valid = 0;
            icache.inode[i].type = 0;
            icache.inode[i].size = 0;
        }
        icache.inited = 1;
    }
}

// ==================== 简单工具函数 ====================

static void mem_set(void *dst, unsigned char v, uint32_t n) {
    unsigned char *p = (unsigned char *)dst;
    for (uint32_t i = 0; i < n; i++) {
        p[i] = v;
    }
}

static void mem_copy(void *dst, const void *src, uint32_t n) {
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    for (uint32_t i = 0; i < n; i++) {
        d[i] = s[i];
    }
}

// ==================== 超级块初始化 ====================

void fs_init(void) {
    // 初始化 inode cache
    icache_init_once();

    // 简单的格式化：设置超级块、清零内存磁盘
    unsigned char zero[FS_BLOCK_SIZE];
    mem_set(zero, 0, FS_BLOCK_SIZE);
    for (uint32_t b = 0; b < FS_NBLOCKS; b++) {
        disk_write(0, b, zero);
    }

    sb.magic      = FS_MAGIC;
    sb.size       = FS_NBLOCKS;
    sb.ninodes    = FS_NINODE;
    // 简单划分：1 个 superblock，FS_NLOG 个日志块，若干 inode 块，1 个位图块，其余为数据块
    sb.nlog       = FS_NLOG;
    sb.logstart   = 2;
    sb.inodestart = sb.logstart + sb.nlog;
    uint32_t inode_blocks = (FS_NINODE * sizeof(struct dinode) + FS_BLOCK_SIZE - 1) / FS_BLOCK_SIZE;
    sb.bmapstart  = sb.inodestart + inode_blocks;
    uint32_t bmap_blocks = 1; // 先用 1 个块做位图
    uint32_t data_start  = sb.bmapstart + bmap_blocks;
    sb.nblocks    = FS_NBLOCKS - data_start;

    // 将超级块写入磁盘块 1
    unsigned char buf[FS_BLOCK_SIZE];
    mem_set(buf, 0, FS_BLOCK_SIZE);
    mem_copy(buf, &sb, sizeof(struct superblock));
    disk_write(0, 1, buf);

    // 创建根目录 inode（简化：如果 ROOTINO 为空则创建）
    struct inode *root = ialloc(0, T_DIR);
    if (!root || root->inum != ROOTINO) {
        my_printf("[FS] fs_init: warning - ROOTINO not at expected position (inum=%u)\n",
                  root ? root->inum : 0);
    } else {
        root->nlink = 1;
        iupdate(root);
        my_printf("[FS] fs_init: root directory created at inum=%u\n", root->inum);
    }
    if (root) {
        iput(root);
    }

    my_printf("[FS] fs_init: size=%u, nblocks=%u, ninodes=%u\n",
              sb.size, sb.nblocks, sb.ninodes);
    my_printf("[FS] layout: super=1, log=[%u..%u), inode_start=%u, bmap_start=%u, data_start=%u\n",
              sb.logstart,
              sb.logstart + sb.nlog,
              sb.inodestart,
              sb.bmapstart,
              data_start);
}

// 从“磁盘”重新读回超级块并打印（用于验证布局）
void fs_debug_superblock(void) {
    struct superblock on_disk;
    unsigned char buf[FS_BLOCK_SIZE];
    disk_read(0, 1, buf);

    mem_copy(&on_disk, buf, sizeof(struct superblock));

    if (on_disk.magic != FS_MAGIC) {
        my_printf("[FS] debug_superblock: bad magic=0x%x (expect 0x%x)\n",
                  on_disk.magic, FS_MAGIC);
        return;
    }

    my_printf("[FS] Superblock:\n");
    my_printf("  magic=0x%x\n", on_disk.magic);
    my_printf("  size=%u blocks\n", on_disk.size);
    my_printf("  nblocks=%u data blocks\n", on_disk.nblocks);
    my_printf("  ninodes=%u\n", on_disk.ninodes);
    my_printf("  nlog=%u, logstart=%u\n", on_disk.nlog, on_disk.logstart);
    my_printf("  inodestart=%u, bmapstart=%u\n", on_disk.inodestart, on_disk.bmapstart);
}

// ==================== inode 辅助：位图 & inode 块定位 ====================

// inode 所在的磁盘块号
static uint32_t inode_blockno(uint32_t inum) {
    return sb.inodestart + inum / (FS_BLOCK_SIZE / sizeof(struct dinode));
}

// inode 在一个块内的偏移 index
static uint32_t inode_index_in_block(uint32_t inum) {
    return inum % (FS_BLOCK_SIZE / sizeof(struct dinode));
}

// 磁盘数据块位图所在的块号
static uint32_t bmap_blockno(uint32_t b) {
    // 简化：位图只用 1 个块（fs_init 中设定），直接返回 bmapstart
    (void)b;
    return sb.bmapstart;
}

// 在位图中分配一个数据块，返回块号；失败返回 0
static uint32_t balloc(uint32_t dev) {
    (void)dev;
    struct buf *bp = get_block(0, bmap_blockno(0));
    if (!bp) {
        my_printf("[FS] balloc: cannot read bitmap block\n");
        return 0;
    }

    uint8_t *bits = bp->data;
    for (uint32_t b = 0; b < sb.nblocks; b++) {
        uint32_t byte = b / 8;
        uint32_t bit  = b % 8;
        if ((bits[byte] & (1 << bit)) == 0) {
            // 标记为占用
            bits[byte] |= (1 << bit);
            bp->dirty = 1;
            sync_block(bp);
            put_block(bp);
            // 实际数据块号需要加上数据区起始块
            return sb.bmapstart + 1 + b;
        }
    }

    put_block(bp);
    my_printf("[FS] balloc: no free blocks\n");
    return 0;
}

// 根据磁盘 inode 读入到内存 inode
static void ilock_load(struct inode *ip) {
    icache_init_once();
    if (ip->valid) {
        return;
    }
    uint32_t inum = ip->inum;
    uint32_t bno = inode_blockno(inum);
    struct buf *bp = get_block(ip->dev, bno);
    if (!bp) {
        my_printf("[FS] ilock_load: cannot read inode block\n");
        return;
    }
    struct dinode *dip = (struct dinode *)bp->data;
    dip += inode_index_in_block(inum);

    ip->type = dip->type;
    ip->major = dip->major;
    ip->minor = dip->minor;
    ip->nlink = dip->nlink;
    ip->size = dip->size;
    for (int i = 0; i < FS_NDIRECT + 1; i++) {
        ip->addrs[i] = dip->addrs[i];
    }
    ip->valid = 1;

    put_block(bp);
}

// 将内存 inode 写回磁盘
void iupdate(struct inode *ip) {
    uint32_t inum = ip->inum;
    uint32_t bno = inode_blockno(inum);
    struct buf *bp = get_block(ip->dev, bno);
    if (!bp) {
        my_printf("[FS] iupdate: cannot read inode block\n");
        return;
    }
    struct dinode *dip = (struct dinode *)bp->data;
    dip += inode_index_in_block(inum);

    dip->type = ip->type;
    dip->major = ip->major;
    dip->minor = ip->minor;
    dip->nlink = ip->nlink;
    dip->size = ip->size;
    for (int i = 0; i < FS_NDIRECT + 1; i++) {
        dip->addrs[i] = ip->addrs[i];
    }

    bp->dirty = 1;
    sync_block(bp);
    put_block(bp);
}

// 在 inode 区扫描空闲 dinode，分配一个新的 inode
struct inode *ialloc(uint32_t dev, uint16_t type) {
    for (uint32_t inum = 1; inum < sb.ninodes; inum++) {
        uint32_t bno = inode_blockno(inum);
        struct buf *bp = get_block(dev, bno);
        if (!bp) {
            my_printf("[FS] ialloc: cannot read inode block\n");
            return 0;
        }
        struct dinode *dip = (struct dinode *)bp->data;
        dip += inode_index_in_block(inum);
        if (dip->type == 0) {
            // 找到空闲 inode
            mem_set(dip, 0, sizeof(struct dinode));
            dip->type = type;
            bp->dirty = 1;
            sync_block(bp);
            put_block(bp);

            // 在缓存中返回对应的内存 inode
            struct inode *ip = iget(dev, inum);
            if (!ip) {
                my_printf("[FS] ialloc: iget failed\n");
                return 0;
            }
            return ip;
        }
        put_block(bp);
    }
    my_printf("[FS] ialloc: no free inodes\n");
    return 0;
}

// 从缓存中获取/创建一个内存 inode
struct inode *iget(uint32_t dev, uint32_t inum) {
    icache_init_once();
    acquire(&icache.lock);

    struct inode *empty = 0;

    // 1) 查找是否已在缓存中
    for (int i = 0; i < NINODE; i++) {
        struct inode *ip = &icache.inode[i];
        if (ip->ref > 0 && ip->dev == dev && ip->inum == inum) {
            ip->ref++;
            release(&icache.lock);
            return ip;
        }
        if (!empty && ip->ref == 0) {
            empty = ip;
        }
    }

    // 2) 未找到则使用一个空槽
    if (!empty) {
        release(&icache.lock);
        my_printf("[FS] iget: no free inode cache slot\n");
        return 0;
    }

    struct inode *ip = empty;
    ip->dev = dev;
    ip->inum = inum;
    ip->ref = 1;
    ip->valid = 0;
    ip->type = 0;
    ip->major = 0;
    ip->minor = 0;
    ip->nlink = 0;
    ip->size = 0;
    for (int i = 0; i < FS_NDIRECT + 1; i++) {
        ip->addrs[i] = 0;
    }

    release(&icache.lock);

    return ip;
}

void iput(struct inode *ip) {
    icache_init_once();
    acquire(&icache.lock);
    if (ip->ref <= 0) {
        my_printf("[FS] iput: ref already 0\n");
        release(&icache.lock);
        return;
    }
    ip->ref--;
    // 简化：ref==0 时如果 nlink==0，可在这里清理；当前阶段只减少引用计数
    release(&icache.lock);
}

// ==================== 数据块映射：bmap ====================

uint32_t bmap(struct inode *ip, uint32_t bn) {
    if (bn < FS_NDIRECT) {
        if (ip->addrs[bn] == 0) {
            uint32_t b = balloc(ip->dev);
            if (b == 0) return 0;
            ip->addrs[bn] = b;
        }
        return ip->addrs[bn];
    }

    bn -= FS_NDIRECT;
    if (bn >= FS_NINDIRECT) {
        return 0;
    }

    // 间接块
    uint32_t indirect_blk;
    if (ip->addrs[FS_NDIRECT] == 0) {
        indirect_blk = balloc(ip->dev);
        if (indirect_blk == 0) return 0;
        ip->addrs[FS_NDIRECT] = indirect_blk;

        struct buf *bp_init = get_block(ip->dev, indirect_blk);
        if (!bp_init) return 0;
        mem_set(bp_init->data, 0, FS_BLOCK_SIZE);
        bp_init->dirty = 1;
        sync_block(bp_init);
        put_block(bp_init);
    } else {
        indirect_blk = ip->addrs[FS_NDIRECT];
    }

    struct buf *bp = get_block(ip->dev, indirect_blk);
    if (!bp) return 0;
    uint32_t *a = (uint32_t *)bp->data;
    if (a[bn] == 0) {
        uint32_t b = balloc(ip->dev);
        if (b == 0) {
            put_block(bp);
            return 0;
        }
        a[bn] = b;
        bp->dirty = 1;
        sync_block(bp);
    }
    uint32_t res = a[bn];
    put_block(bp);
    return res;
}

// ==================== inode 数据读写：readi / writei ====================

int readi(struct inode *ip, uint8_t *dst, uint32_t off, uint32_t n) {
    if (off > ip->size) return 0;
    if (off + n > ip->size) {
        n = ip->size - off;
    }

    uint32_t tot = 0;
    while (tot < n) {
        uint32_t bn = (off + tot) / FS_BLOCK_SIZE;
        uint32_t boff = (off + tot) % FS_BLOCK_SIZE;
        uint32_t m = FS_BLOCK_SIZE - boff;
        if (m > n - tot) m = n - tot;

        uint32_t bno = bmap(ip, bn);
        if (bno == 0) break;
        struct buf *bp = get_block(ip->dev, bno);
        if (!bp) break;

        mem_copy(dst + tot, bp->data + boff, m);

        put_block(bp);
        tot += m;
    }
    return (int)tot;
}

int writei(struct inode *ip, const uint8_t *src, uint32_t off, uint32_t n) {
    if (off > ip->size) {
        // 允许从文件尾继续写，相当于扩展（中间不留洞）
        // 简化实现：如果 off > size，强制从 size 开始写
        off = ip->size;
    }
    if (off + n < off) {
        return -1;
    }

    uint32_t tot = 0;
    while (tot < n) {
        uint32_t bn = (off + tot) / FS_BLOCK_SIZE;
        uint32_t boff = (off + tot) % FS_BLOCK_SIZE;
        uint32_t m = FS_BLOCK_SIZE - boff;
        if (m > n - tot) m = n - tot;

        uint32_t bno = bmap(ip, bn);
        if (bno == 0) {
            my_printf("[FS] writei: bmap failed\n");
            break;
        }
        struct buf *bp = get_block(ip->dev, bno);
        if (!bp) break;

        mem_copy(bp->data + boff, src + tot, m);
        bp->dirty = 1;
        sync_block(bp);
        put_block(bp);
        tot += m;
    }

    if (off + tot > ip->size) {
        ip->size = off + tot;
        iupdate(ip);
    }

    return (int)tot;
}

// ==================== inode 基本自测 ====================

void fs_test_inode_basic(void) {
    my_printf("[FS] inode basic test...\n");

    icache_init_once();

    // 分配一个普通文件 inode（type=1 简单表示文件）
    struct inode *ip = ialloc(0, T_FILE);
    if (!ip) {
        my_printf("[FS] inode test: ialloc failed\n");
        return;
    }

    const char msg[] = "Hello inode I/O, spanning multiple blocks if needed...";
    const int len = (int)(sizeof(msg) - 1);

    int n = writei(ip, (const uint8_t *)msg, 0, len);
    my_printf("[FS] inode test: writei wrote %d bytes, size=%u\n", n, ip->size);

    uint8_t buf[128];
    mem_set(buf, 0, sizeof(buf));
    int m = readi(ip, buf, 0, sizeof(buf));
    my_printf("[FS] inode test: readi read %d bytes\n", m);

    int ok = 1;
    if (m < len) ok = 0;
    for (int i = 0; i < len && i < m; i++) {
        if (buf[i] != (uint8_t)msg[i]) {
            ok = 0;
            break;
        }
    }

    if (ok) {
        my_printf("[FS] inode test: PASSED\n");
    } else {
        my_printf("[FS] inode test: FAILED\n");
    }

    // 简单检查 icache 引用计数
    my_printf("[FS] inode test: ip->ref before iput=%d\n", ip->ref);
    iput(ip);
    my_printf("[FS] inode test: ip->ref after iput=%d\n", ip->ref);
}

// ==================== 目录与路径解析 ====================

static int namecmp(const char *s, const char *t) {
    for (int i = 0; i < DIRSIZ; i++) {
        char cs = s[i];
        char ct = t[i];
        if (cs != ct) {
            return (unsigned char)cs - (unsigned char)ct;
        }
        if (cs == 0) {
            return 0;
        }
    }
    return 0;
}

// 从路径中取出下一个元素，返回剩余路径起始指针
// 输入如 "/a/b/c" -> name="a"，返回指向 "/b/c" 的指针
static const char *skipelem(const char *path, char *name) {
    const char *s;
    int len;

    // 跳过前导 '/'
    while (*path == '/') {
        path++;
    }
    if (*path == 0) {
        return 0;
    }
    s = path;
    while (*path != '/' && *path != 0) {
        path++;
    }
    len = path - s;
    if (len >= DIRSIZ) {
        len = DIRSIZ - 1;
    }
    for (int i = 0; i < len; i++) {
        name[i] = s[i];
    }
    name[len] = 0;
    // 填充剩余为 0，以便和目录项比较
    for (int i = len + 1; i < DIRSIZ; i++) {
        name[i] = 0;
    }
    while (*path == '/') {
        path++;
    }
    return path;
}

// 在目录 dp 中查找 name，对应 inode 写入 *poff（如果非空），返回 inode*
struct inode *dirlookup(struct inode *dp, const char *name, uint32_t *poff) {
    if (dp->type != T_DIR) {
        return 0;
    }
    struct dirent de;
    uint32_t off = 0;
    while (off + sizeof(de) <= dp->size) {
        int n = readi(dp, (uint8_t *)&de, off, sizeof(de));
        if (n != sizeof(de)) {
            my_printf("[FS] dirlookup: readi short\n");
            break;
        }
        if (de.inum == 0) {
            off += sizeof(de);
            continue;
        }
        if (namecmp(name, de.name) == 0) {
            if (poff) {
                *poff = off;
            }
            return iget(dp->dev, de.inum);
        }
        off += sizeof(de);
    }
    return 0;
}

// 在目录 dp 中插入一条 name -> inum 的目录项
int dirlink(struct inode *dp, const char *name, uint32_t inum) {
    if (dp->type != T_DIR) {
        return -1;
    }

    // 不允许重复
    if (dirlookup(dp, name, 0) != 0) {
        return -1;
    }

    struct dirent de;
    uint32_t off = 0;

    // 查找空闲目录项
    while (off + sizeof(de) <= dp->size) {
        int n = readi(dp, (uint8_t *)&de, off, sizeof(de));
        if (n != sizeof(de)) {
            my_printf("[FS] dirlink: readi short\n");
            return -1;
        }
        if (de.inum == 0) {
            break;
        }
        off += sizeof(de);
    }

    // 填写新目录项
    de.inum = (uint16_t)inum;
    int i = 0;
    for (; i < DIRSIZ - 1 && name[i]; i++) {
        de.name[i] = name[i];
    }
    for (; i < DIRSIZ; i++) {
        de.name[i] = 0;
    }

    if (writei(dp, (const uint8_t *)&de, off, sizeof(de)) != sizeof(de)) {
        my_printf("[FS] dirlink: writei failed\n");
        return -1;
    }
    return 0;
}

// 通用路径解析：如果 nameiparent!=0，则返回父目录，并把最后一段名写入 name
static struct inode *namex(const char *path, int nameiparent, char *name) {
    struct inode *ip;

    if (!path || *path == 0) {
        return 0;
    }

    // 绝对路径从根目录开始
    if (*path == '/') {
        ip = iget(0, ROOTINO);
    } else {
        // 暂无当前工作目录概念，统一从根开始
        ip = iget(0, ROOTINO);
    }

    const char *p = path;
    const char *next;
    char elem[DIRSIZ];

    while ((next = skipelem(p, elem)) != 0) {
        p = next;
        struct inode *next_ip;

        // 如果只需要父目录且即将到达最后一段，则返回当前 ip
        if (nameiparent && *p == 0) {
            mem_copy(name, elem, DIRSIZ);
            return ip;
        }

        ilock_load(ip);
        if (ip->type != T_DIR) {
            iput(ip);
            return 0;
        }
        next_ip = dirlookup(ip, elem, 0);
        if (!next_ip) {
            iput(ip);
            return 0;
        }
        iput(ip);
        ip = next_ip;
    }

    if (nameiparent) {
        // 需要父目录，但路径已经走到底，返回 0
        iput(ip);
        return 0;
    }
    return ip;
}

struct inode *namei(const char *path) {
    char name[DIRSIZ];
    return namex(path, 0, name);
}

struct inode *nameiparent(const char *path, char *name) {
    return namex(path, 1, name);
}

// ==================== 创建文件（供系统调用层使用） ====================

struct inode *fs_create(const char *path, uint16_t type) {
    char name[DIRSIZ];
    struct inode *dp;
    struct inode *ip;

    dp = nameiparent(path, name);
    if (!dp) {
        return 0;
    }

    // 如果已经存在同名普通文件，直接返回它
    ip = dirlookup(dp, name, 0);
    if (ip) {
        iput(dp);
        if (type == T_FILE && ip->type == T_FILE) {
            return ip;
        }
        iput(ip);
        return 0;
    }

    // 分配新的 inode
    ip = ialloc(dp->dev, type);
    if (!ip) {
        iput(dp);
        return 0;
    }

    ip->major = 0;
    ip->minor = 0;
    ip->nlink = 1;
    ip->size = 0;
    for (int i = 0; i < FS_NDIRECT + 1; i++) {
        ip->addrs[i] = 0;
    }
    iupdate(ip);

    if (dirlink(dp, name, ip->inum) < 0) {
        my_printf("[FS] fs_create: dirlink failed\n");
        iput(ip);
        iput(dp);
        return 0;
    }

    iput(dp);
    return ip;
}

// ==================== 目录与路径解析自测 ====================

void fs_test_dir_basic(void) {
    my_printf("[FS] dir basic test...\n");

    icache_init_once();

    // 获取根目录 inode
    struct inode *root = iget(0, ROOTINO);
    if (!root) {
        my_printf("[FS] dir test: cannot get root inode\n");
        return;
    }

    // 在根目录下创建一个文件 inode
    struct inode *f = ialloc(0, T_FILE);
    if (!f) {
        my_printf("[FS] dir test: ialloc file failed\n");
        iput(root);
        return;
    }

    // 将它挂到根目录下，名为 "testfile"
    if (dirlink(root, "testfile", f->inum) < 0) {
        my_printf("[FS] dir test: dirlink failed\n");
        iput(f);
        iput(root);
        return;
    }

    // 测试 namei("/testfile")
    struct inode *ip = namei("/testfile");
    if (!ip) {
        my_printf("[FS] dir test: namei(/testfile) failed\n");
        iput(f);
        iput(root);
        return;
    }

    int ok = (ip->inum == f->inum && ip->type == T_FILE);
    if (ok) {
        my_printf("[FS] dir test: namei(/testfile) PASSED\n");
    } else {
        my_printf("[FS] dir test: namei(/testfile) FAILED (inum=%u type=%u)\n",
                  ip->inum, ip->type);
    }

    iput(ip);
    iput(f);
    iput(root);
}

// ==================== create + namei 基本自测 ====================

void fs_test_create_basic(void) {
    my_printf("[FS] create basic test...\n");

    // 确保文件尚不存在
    struct inode *exists = namei("/created");
    if (exists) {
        my_printf("[FS] create test: /created already exists, unexpected\n");
        iput(exists);
        return;
    }

    struct inode *ip = fs_create("/created", T_FILE);
    if (!ip) {
        my_printf("[FS] create test: fs_create failed\n");
        return;
    }

    // 检查 namei 能否找到
    struct inode *ip2 = namei("/created");
    if (!ip2) {
        my_printf("[FS] create test: namei(/created) failed\n");
        iput(ip);
        return;
    }

    int ok = (ip2->inum == ip->inum && ip2->type == T_FILE);
    if (ok) {
        my_printf("[FS] create test: PASSED (inum=%u)\n", ip->inum);
    } else {
        my_printf("[FS] create test: FAILED (created inum=%u, looked-up inum=%u, type=%u)\n",
                  ip->inum, ip2->inum, ip2->type);
    }

    iput(ip2);
    iput(ip);
}

