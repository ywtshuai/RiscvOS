#ifndef PERFORMANCE_H
#define PERFORMANCE_H

#include "riscv.h"

// 性能测试接口
void performance_test_interrupt_overhead(void);  // 中断开销测试
void performance_test_context_switch(void);      // 上下文切换测试
void performance_test_timer_accuracy(void);      // 时钟精度测试
void performance_test_memory_allocation(void);   // 内存分配性能测试

// 性能统计结构
struct performance_stats {
    uint64_t interrupt_count;
    uint64_t context_switch_count;
    uint64_t total_interrupt_time;
    uint64_t total_context_switch_time;
    uint64_t min_interrupt_time;
    uint64_t max_interrupt_time;
    uint64_t min_context_switch_time;
    uint64_t max_context_switch_time;
};

// 全局性能统计
extern struct performance_stats perf_stats;

// 性能测量宏
#define PERF_START() ({ \
    uint64_t __start_time = r_time(); \
    __start_time; \
})

#define PERF_END(start_time) ({ \
    uint64_t __end_time = r_time(); \
    __end_time - start_time; \
})

#endif
