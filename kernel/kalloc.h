void kvminit(void);
void kvminithart(void);
#include <stddef.h>
void panic(const char *msg);
void *memset(void *dst, int c, size_t n);
#ifndef KALLOC_H
#define KALLOC_H

// 初始化物理内存分配器
void kinit();
// 分配一页物理内存
void *kalloc(void);
// 释放一页物理内存
void kfree(void *pa);
// 分配连续n页物理内存
void *alloc_pages(int n);
// 释放连续n页物理内存
void free_pages(void *pa, int n);

#endif // KALLOC_H
