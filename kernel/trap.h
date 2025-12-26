#ifndef TRAP_H
#define TRAP_H

#include "riscv.h"

// 中断处理函数类型
typedef void (*interrupt_handler_t)(void);

// 陷阱帧结构 - 保存中断/异常时的寄存器状态
// 注意：字段顺序需与 trapvec.S 的保存顺序保持一致
struct trapframe {
    uint64_t ra;    // 0
    uint64_t sp;    // 8
    uint64_t gp;    // 16
    uint64_t tp;    // 24
    uint64_t t0;    // 32
    uint64_t t1;    // 40
    uint64_t t2;    // 48
    uint64_t s0;    // 56
    uint64_t s1;    // 64
    uint64_t a0;    // 72
    uint64_t a1;    // 80
    uint64_t a2;    // 88
    uint64_t a3;    // 96
    uint64_t a4;    // 104
    uint64_t a5;    // 112
    uint64_t a6;    // 120
    uint64_t a7;    // 128
    uint64_t s2;    // 136
    uint64_t s3;    // 144
    uint64_t s4;    // 152
    uint64_t s5;    // 160
    uint64_t s6;    // 168
    uint64_t s7;    // 176
    uint64_t s8;    // 184
    uint64_t s9;    // 192
    uint64_t s10;   // 200
    uint64_t s11;   // 208
    uint64_t t3;    // 216
    uint64_t t4;    // 224
    uint64_t t5;    // 232
    uint64_t t6;    // 240
    // CSR snapshots saved in trapvec.S
    uint64_t epc;   // 248
    uint64_t cause; // 256
    uint64_t tval;  // 264
};

// 中断向量表大小
#define MAX_INTERRUPTS 16

// 中断处理框架接口
void trap_init(void);                                    // 初始化中断系统
void register_interrupt(int irq, interrupt_handler_t h); // 注册中断处理函数
void enable_interrupt(int irq);                          // 开启特定中断
void disable_interrupt(int irq);                         // 关闭特定中断
void enable_all_interrupts(void);                        // 开启所有中断
void disable_all_interrupts(void);                       // 关闭所有中断

// 中断处理函数
void kerneltrap(void);                                   // 内核态中断处理入口
void timer_interrupt(void);                              // 时钟中断处理
void external_interrupt(void);                           // 外部中断处理
void software_interrupt(void);                           // 软件中断处理

// 异常处理函数
void handle_exception(struct trapframe *tf);             // 异常处理分发
void handle_syscall(struct trapframe *tf);               // 系统调用处理
void handle_instruction_page_fault(struct trapframe *tf); // 指令页故障
void handle_load_page_fault(struct trapframe *tf);       // 加载页故障
void handle_store_page_fault(struct trapframe *tf);      // 存储页故障

// 时钟管理接口
void timer_init(void);                                   // 初始化时钟
void timer_set_next(uint64_t cycles);                    // 设置下次时钟中断
uint64_t timer_get_time(void);                           // 获取当前时间
void timer_clear_interrupt(void);                        // 清除时钟中断

// 调试和测试函数
void trap_test(void);                                    // 中断功能测试
void exception_test(void);                               // 异常处理测试
void timer_test(void);                                   // 时钟中断测试

// 全局变量声明
extern struct trapframe *current_trapframe;              // 当前陷阱帧
extern int interrupt_count;                              // 中断计数
extern uint64_t system_time;                             // 系统时间

#endif
