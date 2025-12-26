#ifndef MEMLAYOUT_H
#define MEMLAYOUT_H

#include <stddef.h>
void panic(const char *msg);

// ==================== 物理内存布局 ====================
#define KERNBASE 0x80000000L
#define PHYSTOP  0x88000000L  // 假设物理内存 128MB

// ==================== 设备地址 ====================
#define UART0 0x10000000L

// ==================== 用户虚拟地址空间布局 ====================
// 用户空间从 0x0 开始，到 MAXVA 结束
// Sv39 模式下，虚拟地址空间为 39 位 (512GB)
#define MAXVA (1L << 38)  // 用户空间最大地址 (256GB)

// 用户栈和 trapframe 放在虚拟地址空间的高端
#define TRAPFRAME    (MAXVA - PGSIZE)           // 0x3FFFFFF000 - trapframe 页
#define USTACK_TOP   (TRAPFRAME - PGSIZE)       // 0x3FFFFFE000 - 用户栈顶
#define USTACK_SIZE  PGSIZE                     // 用户栈大小（1页，4KB）
#define USTACK_BASE  (USTACK_TOP - USTACK_SIZE) // 用户栈底

// 用户代码段从低地址开始（为简化，这里不实际加载代码，只是预留）
#define UTEXT_BASE   0x1000                     // 用户代码起始地址

#endif // MEMLAYOUT_H
