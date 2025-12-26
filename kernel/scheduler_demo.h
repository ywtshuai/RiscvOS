/*
 * 优先级调度算法演示头文件
 */

#ifndef SCHEDULER_DEMO_H
#define SCHEDULER_DEMO_H

// 运行所有调度器演示
void run_scheduler_demo(void);

// 单独的测试函数
void test_priority_scheduling(void);
void test_priority_boost(void);
void test_time_slice(void);
void test_mixed_workload(void);
void test_dynamic_priority(void);

#endif

