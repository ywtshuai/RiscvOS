
#include "uart.h"
#include "console.h"
#include "printf.h"
#include "kalloc.h"
#include "vm.h"
#include "trap.h"
#include "scheduler.h"
#include "performance.h"
#include "user_tests.h"
#include "fs.h"
#include "file.h"
#include "log.h"

// panic函数声明
void panic(const char *msg);

// 外部函数声明
void scheduler_test(void);
void performance_test_all(void);
void test_exception_handling(void);
extern struct proc *current_proc_ptr;  // 当前进程指针
extern void debug_proc_table(void);    // 调试函数

// 测试流程入口
static void run_all_tests(void);

// 来自链接脚本的外部符号
extern char _bss_start[], _bss_end[];


// 物理内存分配器测试
void test_physical_memory(void) {
    my_printf("[TEST] Physical memory allocation...\n");
    void *page1 = kalloc();
    void *page2 = kalloc();
    if (page1 == page2) panic("kalloc: page1 == page2");
    if (((uint64_t)page1 & 0xFFF) != 0) panic("kalloc: page1 not aligned");
    *(int*)page1 = 0x12345678;
    if (*(int*)page1 != 0x12345678) panic("kalloc: write/read error");
    kfree(page1);
    void *page3 = kalloc();
    // page3 可能等于 page1
    kfree(page2);
    kfree(page3);
    my_printf("[TEST] Physical memory allocation passed.\n");
}

// 页表功能测试
void test_pagetable(void) {
    my_printf("[TEST] Pagetable mapping...\n");
    pagetable_t pt = uvmcreate();
    uint64_t va = 0x1000000;
    uint64_t pa = (uint64_t)kalloc();
    if (mappages(pt, va, PGSIZE, pa, PTE_R | PTE_W) != 0) panic("mappages failed");
    pte_t *pte = walk(pt, va, 0);
    if (!(pte != 0 && (*pte & PTE_V))) panic("walk or PTE_V failed");
    if (PTE2PA(*pte) != pa) panic("PTE2PA failed");
    if (!(*pte & PTE_R)) panic("PTE_R not set");
    if (!(*pte & PTE_W)) panic("PTE_W not set");
    if (*pte & PTE_X) panic("PTE_X should not be set");
    kfree((void*)pa);
    destroy_pagetable(pt);
    my_printf("[TEST] Pagetable mapping passed.\n");
}

// 虚拟内存激活测试
void test_virtual_memory(void) {
    my_printf("[TEST] Before enabling paging...\n");
    // 启用分页
    kvminit();
    kvminithart();
    my_printf("[TEST] After enabling paging...\n");
    // 可在此处添加对内核代码、数据、设备的访问测试
}

// 中断处理系统测试
void test_interrupt_system(void) {
    my_printf("[TEST] Testing interrupt system...\n");
    
    // 初始化中断系统
    trap_init();
    
    // 初始化调度器
    scheduler_init();

    // 初始化文件表
    fileinit();
    
    // 初始化时钟
    timer_init();
    
    // 运行中断测试
    trap_test();
    
    // 运行时钟测试
    timer_test();
    
    // 运行调度器测试
    scheduler_test();
    

    
    // 运行性能测试
    //performance_test_all();
    
    // 异常处理测试
    test_exception_handling();
    
    my_printf("[TEST] Interrupt system test completed\n");
}
// 异常处理测试
void test_exception_handling(void) {
    my_printf("[TEST] Testing exception handling...\n");
    
    // 1) 非法指令异常
    asm volatile (".word 0x00000000");
    
    // 2) 断点异常（ebreak）
    asm volatile ("ebreak");
    
    // 3) 访问无效地址触发页故障
    volatile int *bad = (int*)0xdeadbeef;
    volatile int v = *bad;
    (void)v;
    
    my_printf("[TEST] Exception tests completed\n");
}


int main(void) {
    console_clear();
    run_all_tests();
    
    my_printf("\n=== All Tests Completed ===\n");
    my_printf("System running with interrupts enabled...\n");

    while (1) {
        for (volatile int i = 0; i < 10000000; i++);
    }
}

static void run_all_tests(void) {
    my_printf("=== RISC-V OS Process Management Test ===\n\n");
    
    // 首先初始化内存分配器（必须在其他初始化之前，因为进程创建需要分配内存）
    kinit();
    my_printf("[KALLOC] Memory allocator initialized\n");
    
    // 初始化中断系统
    trap_init();
    
    // 初始化调度器
    scheduler_init();
    
    // 初始化时钟
    timer_init();

    my_printf("\n=== Running Tests ===\n\n");

    //test_process_creation();
    my_printf("\n");

    //test_scheduler();
    my_printf("\n");

    //test_synchronization();
    my_printf("\n");

    debug_proc_table();

    // 初始化并调试文件系统超级块
    fs_init();
    fs_debug_superblock();

    // 初始化日志系统（写前日志）
    initlog(0);

    // 简单测试：块缓存与“内存磁盘”
    fs_test_buffer_cache();

    // inode 层基本自测
    fs_test_inode_basic();

    // 目录与路径解析基本自测
    fs_test_dir_basic();

    // create + namei 基本自测
    fs_test_create_basic();

    // 运行系统调用相关测试
    run_syscall_tests();
}

// 防止程序意外退出的安全措施
__attribute__((noreturn)) void system_halt(void) {
    uart_puts("\n*** System Halted ***\n");
    while (1) {
        // 无限循环，防止系统重启
        asm volatile ("wfi"); // 等待中断，为节能
    }
}
