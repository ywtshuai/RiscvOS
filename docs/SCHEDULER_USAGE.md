# 调度器使用说明

## 快速开始

### 1. 创建进程（使用默认优先级）

```c
#include "scheduler.h"

void my_task(void) {
    // 你的任务代码
    exit(0);
}

int main() {
    scheduler_init();
    
    // 创建默认优先级（PRIORITY_NORMAL）的进程
    int pid = scheduler_create_proc(my_task, "my_task");
    
    return 0;
}
```

### 2. 创建指定优先级的进程

```c
// 创建高优先级进程（适合实时任务、I/O密集型）
int high_pid = scheduler_create_proc_with_priority(
    realtime_task, 
    "realtime", 
    PRIORITY_HIGH
);

// 创建普通优先级进程（默认）
int normal_pid = scheduler_create_proc_with_priority(
    normal_task, 
    "normal", 
    PRIORITY_NORMAL
);

// 创建低优先级进程（适合后台任务、CPU密集型）
int low_pid = scheduler_create_proc_with_priority(
    background_task, 
    "background", 
    PRIORITY_LOW
);
```

### 3. 动态调整进程优先级

```c
// 创建进程
int pid = scheduler_create_proc(my_task, "my_task");

// 提升优先级（例如当任务变得紧急时）
scheduler_set_priority(pid, PRIORITY_HIGH);

// 降低优先级（例如进入后台模式时）
scheduler_set_priority(pid, PRIORITY_LOW);
```

### 4. 在进程内让出CPU

```c
void cooperative_task(void) {
    for (int i = 0; i < 10; i++) {
        // 做一些工作
        do_work();
        
        // 主动让出CPU，让其他进程运行
        scheduler_yield();
    }
    exit(0);
}
```

### 5. 查看进程状态

```c
// 打印进程表，包含优先级、时间片、运行时间等信息
debug_proc_table();
```

输出示例：
```
=== Process Table ===
Total processes: 3
Current process: 0
PID  State      Prio    TimeSlice  RunTime    Scheduled  Name
1    RUNNING    HIGH    95000      15000      5          realtime
2    RUNNABLE   NORMAL  50000      8000       3          normal
3    RUNNABLE   LOW     20000      2000       1          background
===================
```

## 优先级选择指南

### PRIORITY_HIGH (高优先级)
- **时间片**: 100,000 时钟周期
- **适用场景**:
  - 实时任务
  - 交互式应用
  - I/O密集型任务（需要快速响应）
  - 对延迟敏感的任务

### PRIORITY_NORMAL (普通优先级)
- **时间片**: 50,000 时钟周期
- **适用场景**:
  - 一般应用程序
  - 平衡型任务
  - 默认选择

### PRIORITY_LOW (低优先级)
- **时间片**: 20,000 时钟周期
- **适用场景**:
  - 后台任务
  - CPU密集型任务
  - 批处理作业
  - 不紧急的任务

## 注意事项

1. **防止饥饿**: 调度器会自动提升长时间等待的低优先级进程，无需手动干预

2. **时间片**: 进程的时间片会自动管理，无需担心

3. **协作式调度**: 建议在长时间运行的任务中定期调用 `scheduler_yield()`，以提高系统响应性

4. **进程退出**: 进程函数结束时必须调用 `exit(status)`

## 示例程序

完整的示例程序请参考 `kernel/scheduler_demo.c`，其中包含多个测试场景：

```bash
# 编译并运行
make clean && make all && make qemu
```

## 性能监控

使用 `debug_proc_table()` 可以监控以下信息：
- **TimeSlice**: 剩余时间片
- **RunTime**: 累计运行时间
- **Scheduled**: 被调度次数

这些信息可用于：
- 诊断性能问题
- 优化优先级设置
- 分析系统负载

## 常见问题

### Q: 如何让某个任务尽快执行？
A: 使用 `PRIORITY_HIGH` 创建进程，或使用 `scheduler_set_priority()` 提升现有进程的优先级。

### Q: 低优先级进程会不会永远得不到执行？
A: 不会。调度器有防饥饿机制，长时间等待的进程会自动提升优先级。

### Q: 如何在任务中检查自己的优先级？
A: 可以通过 `current_proc_ptr->priority` 访问当前进程的优先级。

### Q: 时间片用完后会发生什么？
A: 进程会被切换出去，时间片重置，等待下次调度。

## 更多信息

详细的算法说明请参考 `docs/SCHEDULER_ALGORITHM.md`

