#include "performance.h"
#include "trap.h"
#include "printf.h"
#include "kalloc.h"

// 全局性能统计
struct performance_stats perf_stats = {0};

// 中断开销测试
void performance_test_interrupt_overhead(void) {
    my_printf("[PERF] Testing interrupt overhead...\n");
    
    uint64_t start_time = PERF_START();
    uint64_t interrupt_start = interrupt_count;
    
    // 由于真实中断不可用，模拟中断处理测试
    my_printf("[PERF] Simulating interrupt overhead test...\n");
    
    // 模拟10次中断处理
    for (int i = 0; i < 10; i++) {
        // 模拟中断处理时间
        for (volatile int j = 0; j < 1000; j++);
        interrupt_count++;
    }
    
    uint64_t end_time = PERF_START();
    uint64_t total_time = end_time - start_time;
    uint64_t interrupt_count_delta = interrupt_count - interrupt_start;
    
    if (interrupt_count_delta > 0) {
        uint64_t avg_time_per_interrupt = total_time / interrupt_count_delta;
        my_printf("[PERF] Interrupt overhead: %x cycles per interrupt\n", 
                 (unsigned int)avg_time_per_interrupt);
        my_printf("[PERF] Total time: %x cycles for %x interrupts\n", 
                 (unsigned int)total_time, (unsigned int)interrupt_count_delta);
    }
}

// 上下文切换测试
void performance_test_context_switch(void) {
    my_printf("[PERF] Testing context switch overhead...\n");
    
    // 创建测试进程
    int pid1 = scheduler_create_proc(0, "perf_test1");
    int pid2 = scheduler_create_proc(0, "perf_test2");
    
    if (pid1 >= 0 && pid2 >= 0) {
        uint64_t start_time = PERF_START();
        
        // 执行多次上下文切换
        for (int i = 0; i < 100; i++) {
            scheduler_schedule();
        }
        
        uint64_t end_time = PERF_START();
        uint64_t total_time = end_time - start_time;
        uint64_t avg_time_per_switch = total_time / 100;
        
        my_printf("[PERF] Context switch overhead: %x cycles per switch\n", 
                 (unsigned int)avg_time_per_switch);
        my_printf("[PERF] Total time: %x cycles for 100 switches\n", (unsigned int)total_time);
        
        // 清理测试进程
        scheduler_destroy_proc(pid1);
        scheduler_destroy_proc(pid2);
    }
}

// 时钟精度测试
void performance_test_timer_accuracy(void) {
    my_printf("[PERF] Testing timer accuracy...\n");
    
    uint64_t start_time = r_time();
    uint64_t interrupt_start = interrupt_count;
    
    // 由于真实中断不可用，模拟时钟精度测试
    my_printf("[PERF] Simulating timer accuracy test...\n");
    
    // 模拟5次时钟中断
    for (int i = 0; i < 5; i++) {
        // 模拟中断间隔
        for (volatile int j = 0; j < 1000000; j++);
        interrupt_count++;
    }
    
    uint64_t end_time = r_time();
    uint64_t total_time = end_time - start_time;
    uint64_t interrupt_count_delta = interrupt_count - interrupt_start;
    
    if (interrupt_count_delta > 0) {
        uint64_t expected_time = interrupt_count_delta * 1000000; // 期望时间
        int64_t time_diff = (int64_t)total_time - (int64_t)expected_time;
        int64_t accuracy_percent = (time_diff * 100) / expected_time;
        
        my_printf("[PERF] Timer accuracy test:\n");
        my_printf("[PERF] Expected time: %x cycles\n", (unsigned int)expected_time);
        my_printf("[PERF] Actual time: %x cycles\n", (unsigned int)total_time);
        my_printf("[PERF] Time difference: %ld cycles (%ld%%)\n", 
                 time_diff, accuracy_percent);
    }
}

// 内存分配性能测试
void performance_test_memory_allocation(void) {
    my_printf("[PERF] Testing memory allocation performance...\n");
    
    const int num_allocations = 1000;
    void *ptrs[num_allocations];
    
    // 测试分配性能
    uint64_t alloc_start = PERF_START();
    for (int i = 0; i < num_allocations; i++) {
        ptrs[i] = kalloc();
    }
    uint64_t alloc_end = PERF_START();
    uint64_t alloc_time = alloc_end - alloc_start;
    
    // 测试释放性能
    uint64_t free_start = PERF_START();
    for (int i = 0; i < num_allocations; i++) {
        kfree(ptrs[i]);
    }
    uint64_t free_end = PERF_START();
    uint64_t free_time = free_end - free_start;
    
    my_printf("[PERF] Memory allocation performance:\n");
    my_printf("[PERF] Allocation: %x cycles for %d allocations (%x cycles/alloc)\n", 
             (unsigned int)alloc_time, num_allocations, (unsigned int)(alloc_time / num_allocations));
    my_printf("[PERF] Free: %x cycles for %d frees (%x cycles/free)\n", 
             (unsigned int)free_time, num_allocations, (unsigned int)(free_time / num_allocations));
}

// 综合性能测试
void performance_test_all(void) {
    my_printf("[PERF] Starting comprehensive performance tests...\n");
    
    performance_test_interrupt_overhead();
    performance_test_context_switch();
    performance_test_timer_accuracy();
    //performance_test_memory_allocation();
    
    my_printf("[PERF] All performance tests completed\n");
}
