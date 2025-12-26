

// 虚拟内存管理相关实现
#include "types.h"
#include "riscv.h"
#include "kalloc.h"
#include "vm.h"
#include "printf.h"
#include <stddef.h>
#include <string.h>
#include "memlayout.h"

// 内核页表全局变量
pagetable_t kernel_pagetable = 0;

static void memmove_bytes(char *dst, const char *src, size_t n) {
	if (dst == src || n == 0) {
		return;
	}
	if (dst < src) {
		for (size_t i = 0; i < n; i++) {
			dst[i] = src[i];
		}
	} else {
		for (size_t i = n; i > 0; i--) {
			dst[i - 1] = src[i - 1];
		}
	}
}

// 内存区域映射辅助函数
static void map_region(pagetable_t pt, uint64_t va, uint64_t pa, uint64_t size, int perm) {
	for (uint64_t a = 0; a < size; a += PGSIZE) {
		mappages(pt, va + a, PGSIZE, pa + a, perm);
	}
}

extern char etext[];

// 内核分页初始化
void kvminit(void) {
	// 1. 创建内核页表
	kernel_pagetable = uvmcreate();
	// 2. 映射内核代码段（R+X）
	map_region(kernel_pagetable, KERNBASE, KERNBASE, (uint64_t)etext - KERNBASE, PTE_R | PTE_X);
	// 3. 映射内核数据段（R+W）
	map_region(kernel_pagetable, (uint64_t)etext, (uint64_t)etext, PHYSTOP - (uint64_t)etext, PTE_R | PTE_W);
	// 4. 映射设备（如UART）
	map_region(kernel_pagetable, UART0, UART0, PGSIZE, PTE_R | PTE_W);
}

// 写satp寄存器并激活内核页表
static inline void w_satp(uint64_t x) {
	asm volatile("csrw satp, %0" : : "r"(x));
}
static inline void sfence_vma(void) {
	asm volatile("sfence.vma");
}

void kvminithart(void) {
	// 激活内核页表
	uint64_t satp = (8L << 60) | (((uint64_t)kernel_pagetable >> 12) & 0xFFFFFFFFFFF);
	w_satp(satp);
	sfence_vma();
}

// 递归销毁页表，释放所有页表页（不释放映射的物理页）
void destroy_pagetable(pagetable_t pt)
{
	for (int i = 0; i < 512; i++) {
		pte_t pte = pt[i];
		if ((pte & PTE_V) && (pte & (PTE_R|PTE_W|PTE_X)) == 0) {
			// 有效且为中间页表
			pagetable_t child = (pagetable_t)PTE2PA(pte);
			destroy_pagetable(child);
		}
	}
	kfree(pt);
}

// 打印页表内容，递归打印每级页表
void dump_pagetable(pagetable_t pt, int level)
{
	for (int i = 0; i < 512; i++) {
		pte_t pte = pt[i];
		if (pte & PTE_V) {
			for (int l = 0; l < level; l++)
				my_printf("  ");
			my_printf("[%d] pte=0x%lx", i, pte);
			if (pte & (PTE_R|PTE_W|PTE_X)) {
				my_printf(" -> leaf, pa=0x%lx\n", PTE2PA(pte));
			} else {
				my_printf(" -> next level\n");
				dump_pagetable((pagetable_t)PTE2PA(pte), level+1);
			}
		}
	}
}


// 遍历多级页表，返回虚拟地址 va 在页表中的页表项指针
// alloc=1 时，若中间页表不存在则自动分配
// 返回值：指向页表项的指针，失败返回 NULL
pte_t *walk(pagetable_t pagetable, uint64_t va, int alloc)
{
	// Sv39 虚拟地址最大 39 位
	if (va >= (1L << 39))
		return NULL;
	// 从顶级（2）到次级（1）依次查找
	for (int level = 2; level > 0; level--) {
		// 取当前层的页表项指针
		pte_t *pte = &pagetable[PX(level, va)];
		if (*pte & PTE_V) {
			// 有效则跳转到下一层页表
			pagetable = (pagetable_t)PTE2PA(*pte);
		} else {
			// 无效且需要分配新页表
			if (!alloc || (pagetable = (pagetable_t)kalloc()) == NULL)
				return NULL;
			memset(pagetable, 0, PGSIZE); // 新页表清零
			*pte = PA2PTE((uint64_t)pagetable) | PTE_V; // 建立映射
		}
	}
	// 返回第0级页表项指针
	return &pagetable[PX(0, va)];
}


// 在页表 pagetable 中建立从 va 到 pa 的映射，大小 size，权限 perm
// va/pa/size 必须页对齐
// perm: 权限位（如PTE_R|PTE_W等）
// 返回 0 成功，-1 失败
int mappages(pagetable_t pagetable, uint64_t va, uint64_t size, uint64_t pa, int perm)
{
	uint64_t a, last;
	pte_t *pte;
	a = PGROUNDDOWN(va); // 起始虚拟地址页对齐
	last = PGROUNDDOWN(va + size - 1); // 结束虚拟地址页对齐
	for (;;) {
		pte = walk(pagetable, a, 1); // 查找/分配页表项
		if (pte == NULL)
			return -1;
		if (*pte & PTE_V)
			return -1; // 已经映射，报错
		*pte = PA2PTE(pa) | perm | PTE_V; // 建立映射
		if (a == last)
			break;
		a += PGSIZE;
		pa += PGSIZE;
	}
	return 0;
}


// 创建一个空的用户页表（顶级页表）
// 返回新分配的页表指针，失败返回 NULL
pagetable_t uvmcreate(void)
{
	pagetable_t pagetable;
	pagetable = (pagetable_t)kalloc(); // 分配一页作为顶级页表
	if (pagetable == NULL)
		return NULL;
	memset(pagetable, 0, PGSIZE); // 清零
	return pagetable;
}

uint64_t walkaddr(pagetable_t pagetable, uint64_t va)
{
	if (va >= MAXVA) {
		return 0;
	}
	pte_t *pte = walk(pagetable, va, 0);
	if (pte == NULL) {
		return 0;
	}
	if ((*pte & PTE_V) == 0 || (*pte & PTE_U) == 0) {
		return 0;
	}
	uint64_t pa = PTE2PA(*pte);
	return pa + PAGE_OFFSET(va);
}

uint64_t uvmalloc(pagetable_t pagetable, uint64_t oldsz, uint64_t newsz)
{
	if (newsz < oldsz) {
		return oldsz;
	}
	uint64_t a = PGROUNDUP(oldsz);
	for (; a < newsz; a += PGSIZE) {
		char *mem = kalloc();
		if (mem == 0) {
			uvmdealloc(pagetable, a, oldsz);
			return 0;
		}
		memset(mem, 0, PGSIZE);
		if (mappages(pagetable, a, PGSIZE, (uint64_t)mem, PTE_R | PTE_W | PTE_U) != 0) {
			kfree(mem);
			uvmdealloc(pagetable, a, oldsz);
			return 0;
		}
	}
	return newsz;
}

uint64_t uvmdealloc(pagetable_t pagetable, uint64_t oldsz, uint64_t newsz)
{
	if (newsz >= oldsz) {
		return oldsz;
	}
	uint64_t a = PGROUNDUP(newsz);
	for (; a < oldsz; a += PGSIZE) {
		pte_t *pte = walk(pagetable, a, 0);
		if (pte == NULL) {
			continue;
		}
		if ((*pte & PTE_V) != 0) {
			uint64_t pa = PTE2PA(*pte);
			kfree((void *)pa);
			*pte = 0;
		}
	}
	return newsz;
}

void uvmfree(pagetable_t pagetable, uint64_t sz)
{
	if (sz > 0) {
		uvmdealloc(pagetable, sz, 0);
	}
	destroy_pagetable(pagetable);
}

int copyout(pagetable_t pagetable, uint64_t dstva, const void *src, uint64_t len)
{
	const char *s = (const char *)src;
	while (len > 0) {
		uint64_t pa0 = walkaddr(pagetable, dstva);
		if (pa0 == 0) {
			return -1;
		}
		uint64_t n = PGSIZE - (dstva & (PGSIZE - 1));
		if (n > len) {
			n = len;
		}
		memmove_bytes((char *)pa0, s, n);
		len -= n;
		s += n;
		dstva += n;
	}
	return 0;
}

int copyin(pagetable_t pagetable, void *dst, uint64_t srcva, uint64_t len)
{
	char *d = (char *)dst;
	while (len > 0) {
		uint64_t pa0 = walkaddr(pagetable, srcva);
		if (pa0 == 0) {
			return -1;
		}
		uint64_t n = PGSIZE - (srcva & (PGSIZE - 1));
		if (n > len) {
			n = len;
		}
		memmove_bytes(d, (const char *)pa0, n);
		len -= n;
		d += n;
		srcva += n;
	}
	return 0;
}

int copyinstr(pagetable_t pagetable, char *dst, uint64_t srcva, uint64_t max)
{
	int got_null = 0;
	while (got_null == 0 && max > 0) {
		uint64_t pa0 = walkaddr(pagetable, srcva);
		if (pa0 == 0) {
			return -1;
		}
		uint64_t n = PGSIZE - (srcva & (PGSIZE - 1));
		if (n > max) {
			n = max;
		}
		char *p = (char *)pa0;
		for (uint64_t i = 0; i < n && got_null == 0; i++) {
			char c = p[i];
			*dst = c;
			dst++;
			srcva++;
			max--;
			if (c == 0) {
				got_null = 1;
			}
		}
	}
	return got_null ? 0 : -1;
}
