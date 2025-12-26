/*
 * 优先级调度算法演示
 * 
 * 此文件演示了新的优先级调度算法的使用方法和特性
 */

#include "scheduler.h"
#include "printf.h"

// 高优先级任务
void high_priority_task(void) {
    int pid = current_proc_ptr ? current_proc_ptr->pid : -1;
    my_printf("[HIGH_PRIO] Process %d starting (HIGH priority)\n", pid);
    
    for (int i = 0; i < 5; i++) {
        my_printf("[HIGH_PRIO] Process %d - Iteration %d\n", pid, i);
        scheduler_yield();
        
        // 短暂的计算
        volatile int sum = 0;
        for (int j = 0; j < 50000; j++) {
            sum += j;
        }
    }
    
    my_printf("[HIGH_PRIO] Process %d finished\n", pid);
    exit(0);
}

// 普通优先级任务
void normal_priority_task(void) {
    int pid = current_proc_ptr ? current_proc_ptr->pid : -1;
    my_printf("[NORMAL_PRIO] Process %d starting (NORMAL priority)\n", pid);
    
    for (int i = 0; i < 5; i++) {
        my_printf("[NORMAL_PRIO] Process %d - Iteration %d\n", pid, i);
        scheduler_yield();
        
        // 中等计算量
        volatile int sum = 0;
        for (int j = 0; j < 100000; j++) {
            sum += j;
        }
    }
    
    my_printf("[NORMAL_PRIO] Process %d finished\n", pid);
    exit(0);
}

// 低优先级任务
void low_priority_task(void) {
    int pid = current_proc_ptr ? current_proc_ptr->pid : -1;
    my_printf("[LOW_PRIO] Process %d starting (LOW priority)\n", pid);
    
    for (int i = 0; i < 5; i++) {
        my_printf("[LOW_PRIO] Process %d - Iteration %d\n", pid, i);
        scheduler_yield();
        
        // 较长的计算
        volatile int sum = 0;
        for (int j = 0; j < 200000; j++) {
            sum += j;
        }
    }
    
    my_printf("[LOW_PRIO] Process %d finished\n", pid);
    exit(0);
}

// CPU密集型任务（用于测试时间片）
void cpu_bound_task(void) {
    int pid = current_proc_ptr ? current_proc_ptr->pid : -1;
    my_printf("[CPU_BOUND] Process %d starting\n", pid);
    
    volatile uint64_t sum = 0;
    for (int i = 0; i < 50; i++) {
        for (int j = 0; j < 200000; j++) {
            sum += j;
        }
        
        if (i % 10 == 0) {
            my_printf("[CPU_BOUND] Process %d - Progress: %d%%\n", pid, i * 2);
        }
    }
    
    my_printf("[CPU_BOUND] Process %d finished, sum=%x\n", pid, (unsigned int)sum);
    exit(0);
}

// I/O密集型任务（模拟）
void io_bound_task(void) {
    int pid = current_proc_ptr ? current_proc_ptr->pid : -1;
    my_printf("[IO_BOUND] Process %d starting\n", pid);
    
    for (int i = 0; i < 10; i++) {
        my_printf("[IO_BOUND] Process %d - I/O operation %d\n", pid, i);
        
        // 模拟I/O操作：主动让出CPU
        scheduler_yield();
        
        // 短暂的处理
        volatile int sum = 0;
        for (int j = 0; j < 10000; j++) {
            sum += j;
        }
    }
    
    my_printf("[IO_BOUND] Process %d finished\n", pid);
    exit(0);
}

// 测试1：基本优先级调度
void test_priority_scheduling(void) {
    my_printf("\n=== Test 1: Priority Scheduling ===\n");
    my_printf("Creating processes with different priorities...\n\n");
    
    // 创建不同优先级的进程
    int high_pid = scheduler_create_proc_with_priority(high_priority_task, "high_prio", PRIORITY_HIGH);
    int normal_pid = scheduler_create_proc_with_priority(normal_priority_task, "normal_prio", PRIORITY_NORMAL);
    int low_pid = scheduler_create_proc_with_priority(low_priority_task, "low_prio", PRIORITY_LOW);
    
    my_printf("Created processes: HIGH=%d, NORMAL=%d, LOW=%d\n\n", high_pid, normal_pid, low_pid);
    
    // 运行一段时间
    for (int i = 0; i < 100; i++) {
        scheduler_tick();
        for (volatile int j = 0; j < 100000; j++);
    }
    
    my_printf("\n=== Test 1 Completed ===\n\n");
}

// 测试2：动态优先级调整（防饥饿）
void test_priority_boost(void) {
    my_printf("\n=== Test 2: Priority Boost (Anti-Starvation) ===\n");
    my_printf("Creating 2 HIGH priority + 1 LOW priority process...\n");
    my_printf("The LOW priority process should eventually be boosted.\n\n");
    
    // 创建2个高优先级进程和1个低优先级进程
    scheduler_create_proc_with_priority(high_priority_task, "high1", PRIORITY_HIGH);
    scheduler_create_proc_with_priority(high_priority_task, "high2", PRIORITY_HIGH);
    int low_pid = scheduler_create_proc_with_priority(low_priority_task, "low_starve", PRIORITY_LOW);
    
    my_printf("Watch for priority boost messages for process %d...\n\n", low_pid);
    
    // 运行一段时间，观察优先级提升
    for (int i = 0; i < 150; i++) {
        scheduler_tick();
        for (volatile int j = 0; j < 100000; j++);
    }
    
    my_printf("\n=== Test 2 Completed ===\n\n");
}

// 测试3：时间片管理
void test_time_slice(void) {
    my_printf("\n=== Test 3: Time Slice Management ===\n");
    my_printf("Creating CPU-bound processes to test time slice...\n\n");
    
    // 创建几个CPU密集型进程
    scheduler_create_proc_with_priority(cpu_bound_task, "cpu1", PRIORITY_NORMAL);
    scheduler_create_proc_with_priority(cpu_bound_task, "cpu2", PRIORITY_NORMAL);
    
    my_printf("Watch for time slice exhausted messages...\n\n");
    
    // 运行一段时间
    for (int i = 0; i < 200; i++) {
        scheduler_tick();
        for (volatile int j = 0; j < 100000; j++);
    }
    
    my_printf("\n=== Test 3 Completed ===\n\n");
}

// 测试4：混合工作负载
void test_mixed_workload(void) {
    my_printf("\n=== Test 4: Mixed Workload ===\n");
    my_printf("Creating mix of CPU-bound and I/O-bound processes...\n\n");
    
    // 创建混合工作负载
    scheduler_create_proc_with_priority(cpu_bound_task, "cpu", PRIORITY_NORMAL);
    scheduler_create_proc_with_priority(io_bound_task, "io1", PRIORITY_HIGH);
    scheduler_create_proc_with_priority(io_bound_task, "io2", PRIORITY_HIGH);
    
    my_printf("I/O-bound processes should complete faster...\n\n");
    
    // 运行一段时间
    for (int i = 0; i < 250; i++) {
        scheduler_tick();
        for (volatile int j = 0; j < 100000; j++);
        
        // 定期显示进程表
        if (i % 50 == 0) {
            debug_proc_table();
        }
    }
    
    my_printf("\n=== Test 4 Completed ===\n\n");
}

// 测试5：动态优先级调整
void test_dynamic_priority(void) {
    my_printf("\n=== Test 5: Dynamic Priority Adjustment ===\n");
    my_printf("Creating process and dynamically changing its priority...\n\n");
    
    // 创建一个普通优先级进程
    int pid = scheduler_create_proc(normal_priority_task, "dynamic");
    
    // 运行一段时间
    for (int i = 0; i < 30; i++) {
        scheduler_tick();
        for (volatile int j = 0; j < 100000; j++);
    }
    
    // 提升优先级
    my_printf("\n[TEST] Boosting process %d priority to HIGH...\n\n", pid);
    scheduler_set_priority(pid, PRIORITY_HIGH);
    
    // 继续运行
    for (int i = 0; i < 30; i++) {
        scheduler_tick();
        for (volatile int j = 0; j < 100000; j++);
    }
    
    // 降低优先级
    my_printf("\n[TEST] Lowering process %d priority to LOW...\n\n", pid);
    scheduler_set_priority(pid, PRIORITY_LOW);
    
    // 继续运行
    for (int i = 0; i < 30; i++) {
        scheduler_tick();
        for (volatile int j = 0; j < 100000; j++);
    }
    
    my_printf("\n=== Test 5 Completed ===\n\n");
}

// 运行所有测试
void run_scheduler_demo(void) {
    my_printf("\n");
    my_printf("================================================\n");
    my_printf("  Priority-based Scheduler Demonstration\n");
    my_printf("================================================\n");
    my_printf("\n");
    my_printf("Features:\n");
    my_printf("  - Priority-based scheduling (HIGH, NORMAL, LOW)\n");
    my_printf("  - Time slice management\n");
    my_printf("  - Dynamic priority adjustment (anti-starvation)\n");
    my_printf("  - Running time statistics\n");
    my_printf("\n");
    
    // 可以根据需要运行不同的测试
    // test_priority_scheduling();
    // test_priority_boost();
    // test_time_slice();
    // test_mixed_workload();
    // test_dynamic_priority();
    
    // 或者运行所有测试
    test_priority_scheduling();
    
    // 等待所有进程完成
    my_printf("\n[DEMO] Waiting for all processes to complete...\n");
    while (proc_count > 0) {
        scheduler_tick();
        for (volatile int j = 0; j < 100000; j++);
    }
    
    my_printf("\n");
    my_printf("================================================\n");
    my_printf("  Demo Completed Successfully!\n");
    my_printf("================================================\n");
    my_printf("\n");
}

