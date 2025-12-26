
#include <stddef.h>
#include <string.h>
#include "types.h"
#include "riscv.h"
#include "console.h"
#include "vm.h"
#include "memlayout.h"
#include "printf.h"

// 伙伴分配器：将可用物理内存管理为 2 的幂大小的块
// 最小块大小为一页（PGSIZE）。

struct run {
	struct run *next;
};

// 伙伴分配器元数据
static uint64_t buddy_base;          // 管理区域物理起始地址（对齐到页）
static uint64_t managed_pages;       // 管理的总页数
static int max_order;                // 最大阶（块大小 = 2^order 页）

// 每个阶的空闲链表头
#define MAX_BUDDY_ORDER 27	// 足以覆盖 2^(27) 页（512GB）——远超本项目需要
static struct run *free_list[MAX_BUDDY_ORDER + 1];

// 工具函数：将块插入指定阶的空闲链表
static inline void push_free(int order, void *addr)
{
	struct run *r = (struct run*)addr;
	r->next = free_list[order];
	free_list[order] = r;
}

// 工具函数：从指定阶取出一个块
static inline void *pop_free(int order)
{
	struct run *r = free_list[order];
	if (r)
		free_list[order] = r->next;
	return r;
}

// 工具函数：页数向上取到 2 的幂，返回阶数
static int pages_to_order(uint64_t n)
{
	int order = 0;
	uint64_t sz = 1;
	while (sz < n) {
		sz <<= 1;
		order++;
	}
	return order;
}

// 计算地址在当前阶的伙伴地址
static inline uint64_t buddy_of(uint64_t addr, int order)
{
	uint64_t size = ((uint64_t)PGSIZE) << order;
	return ((addr - buddy_base) ^ size) + buddy_base;
}

// 将指定阶的块释放并尝试与伙伴合并
static void free_block(void *pa, int order)
{
	uint64_t addr = (uint64_t)pa;
	// 合法性校验
	if ((addr % PGSIZE) != 0 || addr < buddy_base || addr >= (uint64_t)PHYSTOP)
		panic("kfree");

	// 自底向上合并到不能合并为止或达到 max_order
	while (order < max_order) {
		uint64_t b = buddy_of(addr, order);
		// 仅当伙伴块完全在管理范围内并且在对应空闲链表中时合并
		struct run **pp = &free_list[order];
		struct run *prev = NULL;
		int found = 0;
		while (*pp) {
			if ((uint64_t)(*pp) == b) {
				// 从链表中移除伙伴
				struct run *buddy = *pp;
				if (prev)
					prev->next = buddy->next;
				else
					free_list[order] = buddy->next;
				found = 1;
				break;
			}
			prev = *pp;
			pp = &((*pp)->next);
		}
		if (!found)
			break;
		// 合并，新的块地址为两者中较小者
		addr = addr < b ? addr : b;
		order++;
	}
	push_free(order, (void*)addr);
}

// 从指定阶分配一个块，必要时向上寻找更大块并逐级拆分
static void *alloc_order(int order)
{
	for (int o = order; o <= max_order; o++) {
		void *blk = pop_free(o);
		if (blk) {
			// 逐级向下拆分
			while (o > order) {
				o--;
				uint64_t half = ((uint64_t)PGSIZE) << o;
				uint64_t buddy = (uint64_t)blk + half;
				push_free(o, (void*)buddy);
			}
			return blk;
		}
	}
	return NULL;
}

// 初始化：将 [buddy_base, PHYSTOP) 区间拆成多个 2 的幂对齐块
void kinit()
{
	extern char end[];
	// 起始地址：end 向上取整到页
	buddy_base = (uint64_t)PGROUNDUP((uint64_t)end);
	uint64_t managed_bytes = (uint64_t)PHYSTOP - buddy_base;
	managed_pages = managed_bytes / PGSIZE;
	if (managed_pages == 0)
		panic("kinit: no memory");

	// 计算最大阶，使得 (1<<max_order) 页不超过 managed_pages
	max_order = 0;
	while (((uint64_t)1 << (max_order + 1)) <= managed_pages && (max_order + 1) <= MAX_BUDDY_ORDER)
		max_order++;

	for (int i = 0; i <= MAX_BUDDY_ORDER; i++)
		free_list[i] = NULL;

	// 将区间分解为按地址增长的最大可用块
	uint64_t p = buddy_base;
	uint64_t remaining = managed_pages;
	while (remaining > 0) {
		int order = max_order;
		// 选择不超过 remaining 的最大阶，并且地址按该阶对齐
		while (order > 0) {
			uint64_t block_pages = (uint64_t)1 << order;
			uint64_t block_bytes = block_pages * PGSIZE;
			if (block_pages <= remaining && (p % block_bytes) == 0)
				break;
			order--;
		}
		// 插入该块
		push_free(order, (void*)p);
		p += ((uint64_t)PGSIZE) << order;
		remaining -= (uint64_t)1 << order;
	}
}

// 分配一页
void *kalloc(void)
{
	void *blk = alloc_order(0);
	if (blk)
		memset(blk, 5, PGSIZE);
	return blk;
}

// 释放一页
void kfree(void *pa)
{
	if ((uint64_t)pa % PGSIZE != 0 || (uint64_t)pa < buddy_base || (uint64_t)pa >= (uint64_t)PHYSTOP)
		panic("kfree");
	memset(pa, 1, PGSIZE);
	free_block(pa, 0);
}

// 分配连续的 n 页，返回首地址（使用最小满足的 2^k 页大小）
void* alloc_pages(int n)
{
	if (n <= 0)
		return NULL;
	int order = pages_to_order((uint64_t)n);
	if (order > max_order)
		return NULL;
	void *blk = alloc_order(order);
	if (!blk)
		return NULL;
	// 调试填充
	uint64_t bytes = ((uint64_t)PGSIZE) << order;
	memset(blk, 5, bytes);
	return blk;
}

// 释放连续的 n 页。
// 允许 n 不是 2 的幂：拆分为若干对齐的 2^k 块逐一释放。
void free_pages(void *pa, int n)
{
	if (n <= 0)
		return;
	uint64_t addr = (uint64_t)pa;
	uint64_t pages = (uint64_t)n;
	if ((addr % PGSIZE) != 0 || addr < buddy_base || addr >= (uint64_t)PHYSTOP)
		panic("free_pages");
	while (pages > 0) {
		// 找出当前地址可以使用的最大阶（受地址对齐和剩余页数限制）
		int order = 0;
		while (order < max_order) {
			uint64_t blk_pages = (uint64_t)1 << (order + 1);
			uint64_t blk_bytes = blk_pages * PGSIZE;
			if ((addr % blk_bytes) != 0)
				break;
			if (blk_pages > pages)
				break;
			order++;
		}
		uint64_t bytes = ((uint64_t)PGSIZE) << order;
		memset((void*)addr, 1, bytes);
		free_block((void*)addr, order);
		addr += bytes;
		pages -= (uint64_t)1 << order;
	}
}

// 调试占位（之前版本跟踪已分配页）。此实现不再维护分配列表。
void print_allocated_pages(void)
{
	my_printf("已分配页跟踪在伙伴分配器中未启用\n");
}
