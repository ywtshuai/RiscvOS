#ifndef FILE_H
#define FILE_H

#include <stdint.h>
#include "fs.h"

// ==================== 文件对象层（file table） ====================

// 文件类型
#define FD_NONE   0
#define FD_INODE  1
#define FD_DEVICE 2

// 全局可打开文件数
#define NFILE 64

struct file {
    int type;          // FD_NONE / FD_INODE / FD_DEVICE
    int ref;           // 引用计数
    char readable;     // 是否可读
    char writable;     // 是否可写
    struct inode *ip;  // 普通文件/目录对应的 inode
    uint32_t off;      // 当前偏移
};

// 初始化全局 file table
void fileinit(void);

// 分配/复制/关闭文件对象
struct file *filealloc(void);
struct file *filedup(struct file *f);
void fileclose(struct file *f);

// 读写文件内容
int fileread(struct file *f, uint8_t *addr, int n);
int filewrite(struct file *f, const uint8_t *addr, int n);

#endif // FILE_H


