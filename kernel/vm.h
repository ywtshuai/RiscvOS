

#ifndef VM_H
#define VM_H

#include <stdint.h>
#include "riscv.h"
#include <stddef.h>

void panic(const char *msg);
void *memset(void *dst, int c, size_t n);

// 页表类型声明

typedef uint64_t* pagetable_t;
// 内核虚拟内存初始化函数声明
void kvminit(void);

void kvminithart(void);

// 页表操作函数声明
pte_t *walk(pagetable_t pagetable, uint64_t va, int alloc);
int mappages(pagetable_t pagetable, uint64_t va, uint64_t size, uint64_t pa, int perm);
pagetable_t uvmcreate(void);
void destroy_pagetable(pagetable_t pt);
void dump_pagetable(pagetable_t pt, int level);
uint64_t walkaddr(pagetable_t pagetable, uint64_t va);
uint64_t uvmalloc(pagetable_t pagetable, uint64_t oldsz, uint64_t newsz);
uint64_t uvmdealloc(pagetable_t pagetable, uint64_t oldsz, uint64_t newsz);
void uvmfree(pagetable_t pagetable, uint64_t sz);
int copyout(pagetable_t pagetable, uint64_t dstva, const void *src, uint64_t len);
int copyin(pagetable_t pagetable, void *dst, uint64_t srcva, uint64_t len);
int copyinstr(pagetable_t pagetable, char *dst, uint64_t srcva, uint64_t max);

#endif // VM_H
