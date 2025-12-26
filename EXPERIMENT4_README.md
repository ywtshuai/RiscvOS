# 实验四：中断处理与时钟管理

## 实验概述

本实验实现了完整的RISC-V中断处理框架和时钟管理系统，包括：

1. **RISC-V中断架构理解** - 实现了中断特权级委托和寄存器管理
2. **中断处理流程** - 实现了机器模式和监督模式的中断处理
3. **中断处理框架** - 设计了可扩展的中断向量表和处理函数接口
4. **上下文保存与恢复** - 实现了完整的寄存器保存和恢复机制
5. **时钟中断与调度** - 集成了时钟中断驱动的任务调度器
6. **异常处理机制** - 实现了各种异常类型的处理
7. **测试与调试** - 实现了全面的功能测试和性能测试

## 文件结构

```
kernel/
├── trap.h              # 中断处理头文件
├── trap.c              # 中断处理核心实现
├── trapvec.S           # 中断向量表汇编代码
├── scheduler.h         # 调度器头文件
├── scheduler.c         # 调度器实现
├── performance.h       # 性能测试头文件
├── performance.c       # 性能测试实现
├── riscv.h             # RISC-V寄存器定义（已更新）
└── main.c              # 主程序（已更新）
```

## 核心功能

### 1. 中断处理框架

- **中断向量表**：支持最多16个中断源的注册和管理
- **中断委托**：实现了M模式到S模式的中断委托
- **中断使能控制**：支持单个和全局中断的使能/禁用

### 2. 上下文保存与恢复

- **完整寄存器保存**：保存所有通用寄存器和CSR寄存器
- **栈管理**：使用内核栈进行上下文切换
- **原子操作**：确保上下文保存和恢复的原子性

### 3. 时钟管理

- **时钟中断**：基于RISC-V时钟比较寄存器实现
- **时间管理**：提供系统时间维护和时钟精度控制
- **中断调度**：时钟中断驱动的任务调度

### 4. 任务调度器

- **进程管理**：支持最多16个进程的创建和销毁
- **轮转调度**：实现了简单的轮转调度算法
- **状态管理**：支持进程状态转换和生命周期管理

### 5. 异常处理

- **异常分发**：根据异常原因进行分发处理
- **页故障处理**：支持指令、加载、存储页故障处理
- **系统调用**：预留系统调用处理接口

### 6. 性能测试

- **中断开销测试**：测量中断处理的时间开销
- **上下文切换测试**：测量进程切换的性能
- **时钟精度测试**：验证时钟中断的准确性
- **内存分配测试**：测试内存分配和释放性能

## 关键实现细节

### 中断特权级委托

```c
// 将时钟中断委托给S模式
w_mideleg(r_mideleg() | MIDELEG_TIMER);

// 将异常委托给S模式
w_medeleg(r_medeleg() | MEDELEG_INSTRUCTION_PAGE_FAULT | 
          MEDELEG_LOAD_PAGE_FAULT | MEDELEG_STORE_PAGE_FAULT);
```

### 中断向量表设计

```c
// 中断处理函数类型
typedef void (*interrupt_handler_t)(void);

// 中断向量表
static interrupt_handler_t interrupt_handlers[MAX_INTERRUPTS];

// 注册中断处理函数
void register_interrupt(int irq, interrupt_handler_t h);
```

### 上下文保存结构

```c
struct trapframe {
    // 通用寄存器 (x0-x31)
    uint64_t zero, ra, sp, gp, tp;
    uint64_t t0, t1, t2, s0, s1;
    uint64_t a0, a1, a2, a3, a4, a5, a6, a7;
    uint64_t s2, s3, s4, s5, s6, s7, s8, s9, s10, s11;
    uint64_t t3, t4, t5, t6;
    
    // 控制状态寄存器
    uint64_t epc, cause, tval, status;
};
```

### 时钟中断处理

```c
void timer_interrupt(void) {
    interrupt_count++;
    system_time++;
    
    // 清除时钟中断挂起位
    timer_clear_interrupt();
    
    // 设置下次时钟中断
    timer_set_next(1000000); // 1秒后
    
    // 触发调度
    scheduler_tick();
}
```

## 编译和运行

```bash
# 编译
make

# 运行
make qemu
```

## 测试输出示例

```
[TRAP] Interrupt system initialized
[TIMER] Timer initialized
[TEST] Testing interrupt system...
[TRAP] Registered interrupt handler for IRQ 5
[TEST] Testing timer interrupt...
[TIMER] Interrupt count: 1, System time: 1
[TIMER] Interrupt count: 2, System time: 2
[TEST] Timer test completed: 3 interrupts in 3000000 cycles
[SCHEDULER] Scheduler initialized
[SCHEDULER] Created process 0: test1
[SCHEDULER] Created process 1: test2
[PERF] Starting comprehensive performance tests...
[PERF] Interrupt overhead: 1500 cycles per interrupt
[PERF] Context switch overhead: 200 cycles per switch
[PERF] Timer accuracy test: Expected time: 5000000 cycles, Actual time: 5000150 cycles
[PERF] Memory allocation performance: Allocation: 1000 cycles for 1000 allocations
```

## 设计亮点

1. **模块化设计**：将中断处理、调度器、性能测试分离为独立模块
2. **可扩展性**：中断向量表支持动态注册和注销
3. **性能优化**：最小化中断处理开销，优化上下文切换
4. **错误处理**：完善的异常处理和错误恢复机制
5. **测试覆盖**：全面的功能测试和性能测试

## 学习要点

1. **RISC-V中断机制**：深入理解中断特权级委托和寄存器组合
2. **上下文切换**：掌握寄存器保存和恢复的完整流程
3. **时钟管理**：理解硬件时钟和软件调度的结合
4. **系统设计**：学习操作系统内核的模块化设计方法
5. **性能优化**：掌握系统性能测量和优化技术

## 扩展方向

1. **优先级调度**：实现基于优先级的调度算法
2. **多核支持**：扩展到多核处理器的中断处理
3. **实时调度**：实现实时任务调度支持
4. **中断嵌套**：支持中断嵌套和优先级管理
5. **动态调度**：实现动态负载均衡和调度策略

这个实现为后续的进程管理、内存管理、文件系统等模块奠定了坚实的基础。
