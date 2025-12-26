# 优先级时间片调度算法

## 概述

本调度器实现了一个改进的**优先级时间片轮转调度算法**（Priority-based Time Slice Round Robin），相比原来的简单轮转调度有显著改进。

## 主要特性

### 1. 优先级调度

- **三个优先级级别**：
  - `PRIORITY_HIGH (0)`: 高优先级
  - `PRIORITY_NORMAL (1)`: 普通优先级
  - `PRIORITY_LOW (2)`: 低优先级

- **调度策略**：
  - 总是优先调度高优先级进程
  - 同优先级进程之间按等待时间长短排序
  - 支持动态调整进程优先级

### 2. 时间片管理

不同优先级的进程获得不同大小的时间片：

- 高优先级：100,000 时钟周期
- 普通优先级：50,000 时钟周期
- 低优先级：20,000 时钟周期

时间片用完后，进程会被切换，时间片重置，确保CPU时间公平分配。

### 3. 动态优先级调整（防饥饿）

为了防止低优先级进程长时间得不到执行（饥饿问题），调度器会：

- 跟踪每个进程的等待时间
- 当进程等待时间超过阈值（1,000,000 时钟周期）时，临时提升其优先级
- 进程被调度执行后，优先级恢复到静态优先级

这确保了即使在高优先级进程很多的情况下，低优先级进程也能得到执行机会。

### 4. 运行时间统计

调度器会跟踪以下统计信息：

- `run_time`: 累计运行时间
- `schedule_count`: 被调度次数
- `wait_time`: 等待时间
- `create_time`: 创建时间

这些信息可用于性能分析和调试。

## API接口

### 创建进程

```c
// 创建默认优先级（PRIORITY_NORMAL）的进程
int scheduler_create_proc(void (*entry)(void), const char *name);

// 创建指定优先级的进程
int scheduler_create_proc_with_priority(void (*entry)(void), const char *name, int priority);
```

### 设置优先级

```c
// 动态调整进程优先级
int scheduler_set_priority(int pid, int priority);
```

### 调试接口

```c
// 打印进程表（包含优先级、时间片、运行时间等信息）
void debug_proc_table(void);
```

## 使用示例

### 示例1：创建不同优先级的进程

```c
// 创建高优先级进程
int high_pid = scheduler_create_proc_with_priority(
    high_priority_task, 
    "high_task", 
    PRIORITY_HIGH
);

// 创建普通优先级进程
int normal_pid = scheduler_create_proc(
    normal_task, 
    "normal_task"
);

// 创建低优先级进程
int low_pid = scheduler_create_proc_with_priority(
    low_priority_task, 
    "low_task", 
    PRIORITY_LOW
);
```

### 示例2：动态调整优先级

```c
// 创建进程
int pid = scheduler_create_proc(my_task, "my_task");

// 运行一段时间后提升优先级
scheduler_set_priority(pid, PRIORITY_HIGH);

// 再运行一段时间后降低优先级
scheduler_set_priority(pid, PRIORITY_LOW);
```

## 调度算法详解

### 调度流程

1. **保存当前进程状态**
   - 如果当前进程正在运行，更新其运行时间
   - 检查时间片是否用完，如果用完则重置
   - 将进程状态改为 RUNNABLE

2. **选择下一个进程**
   - 遍历所有进程，找到可运行的进程
   - 对每个可运行进程调整动态优先级
   - 选择优先级最高的进程
   - 同优先级进程选择等待时间最长的

3. **切换到新进程**
   - 更新进程统计信息
   - 恢复静态优先级
   - 切换页表
   - 执行上下文切换

### 时间复杂度

- 查找下一个进程：O(n)，其中 n 是进程总数
- 对于小规模系统（如16个进程）性能足够好
- 对于大规模系统，可以考虑使用优先级队列优化到 O(log n)

## 与原调度器的对比

| 特性 | 原调度器 | 新调度器 |
|------|---------|---------|
| 调度策略 | 简单轮转 | 优先级调度 |
| 时间片管理 | 无 | 有（根据优先级分配） |
| 防饥饿机制 | 无 | 有（动态优先级提升） |
| 运行时间统计 | 不准确 | 准确统计 |
| 优先级支持 | 无 | 三级优先级 |
| 公平性 | 完全公平 | 优先级+公平 |

## 性能特点

### 优势

1. **响应性好**：高优先级进程可以快速得到响应
2. **吞吐量高**：时间片管理减少了上下文切换开销
3. **防止饥饿**：动态优先级调整确保所有进程都能执行
4. **灵活性强**：支持动态调整优先级

### 适用场景

1. **实时任务**：为实时任务分配高优先级
2. **后台任务**：为后台任务分配低优先级
3. **交互式应用**：为I/O密集型任务分配高优先级
4. **批处理任务**：为CPU密集型任务分配低优先级

## 调试建议

### 使用 debug_proc_table() 查看进程状态

```c
debug_proc_table();
```

输出示例：
```
=== Process Table ===
Total processes: 3
Current process: 0
PID  State      Prio    TimeSlice  RunTime    Scheduled  Name
1    RUNNING    HIGH    95000      15000      5          high_task
2    RUNNABLE   NORMAL  50000      8000       3          normal_task
3    RUNNABLE   LOW     20000      2000       1          low_task
===================
```

### 监控关键信息

1. **优先级提升**：查看日志中的 "priority boosted" 消息
2. **时间片耗尽**：查看 "time slice exhausted" 消息
3. **调度频率**：通过 schedule_count 观察进程被调度的频率
4. **运行时间**：通过 run_time 分析进程的实际执行时间

## 未来改进方向

1. **多级反馈队列**：根据进程行为自动调整优先级
2. **优先级队列**：使用堆数据结构优化进程选择，降低时间复杂度
3. **CPU亲和性**：在多核系统中支持进程绑定到特定CPU
4. **实时调度**：支持实时进程的截止时间调度
5. **负载均衡**：在多核系统中平衡各CPU的负载

## 参考资料

- 《操作系统概念》（Operating System Concepts）
- Linux完全公平调度器（CFS）
- RISC-V特权架构规范

