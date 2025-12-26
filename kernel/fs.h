#ifndef FS_H
#define FS_H

#include <stdint.h>

// 需要 spinlock 定义（来自 scheduler.h）
#include "scheduler.h"

// ==================== 基本常量与布局 ====================
// 尽量保持与作业要求中的命名一致，方便后续对照 xv6 及文档

// 块大小：与分页大小保持一致，便于管理
#define FS_BLOCK_SIZE   4096
#define BLOCK_SIZE      FS_BLOCK_SIZE   // 兼容作业描述中的命名

// 简单的“内存磁盘”配置（后续可替换为真实块设备）
#define FS_NBLOCKS      4096    // 文件系统总块数（16MB 虚拟磁盘）
#define FS_NBLOCK       FS_NBLOCKS

// 魔数，用于校验超级块
#define FS_MAGIC        0x20251206

// inode / 日志 / 位图等数量的初始配置
#define FS_NINODE       128     // inode 数量
#define FS_NLOG         32      // 日志块数量

// 直接块和间接块设置（类似 xv6）
#define FS_NDIRECT      12
#define FS_NINDIRECT    (FS_BLOCK_SIZE / sizeof(uint32_t))
#define FS_MAXFILE      (FS_NDIRECT + FS_NINDIRECT)

// 兼容作业描述中的简短命名
#define NDIRECT         FS_NDIRECT
#define NINDIRECT       FS_NINDIRECT
#define MAXFILE         FS_MAXFILE

// ========== 磁盘布局 ==========
// [0]      未用或 bootloader
// [1]      superblock
// [2..]    log 区
// [...]    inode 区
// [...]    位图区
// [...]    数据块区

struct superblock {
    uint32_t magic;       // 魔数
    uint32_t size;        // 文件系统总块数
    uint32_t nblocks;     // 数据块数
    uint32_t ninodes;     // inode 数量
    uint32_t nlog;        // 日志块数量
    uint32_t logstart;    // 日志区起始块号
    uint32_t inodestart;  // inode 区起始块号
    uint32_t bmapstart;   // 位图区起始块号
};

// ========== inode & 目录相关 ==========

// 文件类型约定：与作业描述兼容
// 0 = 空, 1 = 普通文件, 2 = 目录, 3 = 设备文件(可选)
#define T_NONE  0
#define T_FILE  1
#define T_DIR   2
#define T_DEV   3

// 根目录 inode 号
#define ROOTINO 1

// 目录项名最大长度（不含 '\0'，与 xv6 一致）
#define DIRSIZ 14

// 磁盘上的 inode 结构（dinode）
struct dinode {
    uint16_t type;                  // 文件类型
    uint16_t major;                 // 设备主号
    uint16_t minor;                 // 设备次号
    uint16_t nlink;                 // 硬链接计数
    uint32_t size;                  // 文件大小（字节）
    uint32_t addrs[FS_NDIRECT+1];   // 数据块地址（最后一个为间接块）
};

// 内存中的 inode 结构
struct inode {
    uint32_t dev;       // 设备号
    uint32_t inum;      // inode 号
    int ref;            // 引用计数

    int valid;          // 内容是否已从磁盘加载

    // 从磁盘拷贝的内容
    uint16_t type;
    uint16_t major;
    uint16_t minor;
    uint16_t nlink;
    uint32_t size;
    uint32_t addrs[FS_NDIRECT+1];
};

// 目录项结构
struct dirent {
    uint16_t inum;
    char name[DIRSIZ];
};
// 向前声明：缓冲区头，用于块缓存（phase 2）
struct buf;

// ==================== 接口 ====================

// 全局超级块（在 fs.c 中定义）
extern struct superblock sb;

// 文件系统初始化（初始化内存磁盘与超级块）
void fs_init(void);

// 打印当前超级块信息（调试用）
void fs_debug_superblock(void);

// ========== 块缓存（buffer cache）与“内存磁盘”接口（phase 2） ==========

// 初始化块缓存
void binit(void);

// 获取/释放一个缓存块
struct buf *get_block(uint32_t dev, uint32_t blockno);
void put_block(struct buf *b);

// 将单个块或所有块同步回“磁盘”
void sync_block(struct buf *b);
void flush_all_blocks(uint32_t dev);

// 底层“内存磁盘”读写接口（被块缓存及早期 fs 代码使用）
void disk_read(uint32_t dev, uint32_t blockno, void *dst);
void disk_write(uint32_t dev, uint32_t blockno, const void *src);

// 简单自测：验证块缓存的基本读写是否正确
void fs_test_buffer_cache(void);

// ========== inode 管理接口（phase 3） ==========

// 磁盘 inode 读取/写回
void iupdate(struct inode *ip);

// 分配一个新的 inode（磁盘中 type==0 的空位）
struct inode *ialloc(uint32_t dev, uint16_t type);

// 从缓存中获取一个 inode 引用（增加 ref）
struct inode *iget(uint32_t dev, uint32_t inum);

// 释放 inode 引用（ref--，必要时回收）
void iput(struct inode *ip);

// 逻辑块号 -> 物理块号映射（必要时分配新数据块）
uint32_t bmap(struct inode *ip, uint32_t bn);

// 读写 inode 对应文件内容（以字节为单位）
int readi(struct inode *ip, uint8_t *dst, uint32_t off, uint32_t n);
int writei(struct inode *ip, const uint8_t *src, uint32_t off, uint32_t n);

// inode 层自测（phase 3）
void fs_test_inode_basic(void);

// ========== 目录与路径解析接口（phase 4） ==========

// 在目录 dp 中查找 name，对应 inode 写入 *poff（如果非空），返回 inode*
struct inode *dirlookup(struct inode *dp, const char *name, uint32_t *poff);

// 在目录 dp 中插入一条 name -> inum 的目录项
int dirlink(struct inode *dp, const char *name, uint32_t inum);

// 路径解析：namei("/a/b/c") 返回 c 的 inode；nameiparent("/a/b/c") 返回父目录 inode，并把 "c" 放入 name
struct inode *namei(const char *path);
struct inode *nameiparent(const char *path, char *name);

// 目录与路径解析自测（phase 4）
void fs_test_dir_basic(void);

// 创建文件（仅用于内核/系统调用层）：如果已存在普通文件则返回其 inode，否则分配新 inode 并插入目录
struct inode *fs_create(const char *path, uint16_t type);

// create + namei 自测
void fs_test_create_basic(void);

#endif // FS_H


