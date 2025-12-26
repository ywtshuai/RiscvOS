#ifndef SCHEDULER_H
#define SCHEDULER_H

#include "riscv.h"
#include "trap.h"
#include "vm.h"  // 引入虚拟内存相关定义
#include "file.h"

// 进程状态
#define PROC_UNUSED 0
#define PROC_USED   1
#define PROC_SLEEPING 2
#define PROC_RUNNABLE 3
#define PROC_RUNNING  4
#define PROC_ZOMBIE   5  // 僵尸进程：已退出但父进程还未wait

// 最大进程数
#define MAX_PROCESSES 16

// 简单的自旋锁结构
struct spinlock {
    int locked;  // 0 = 未锁定, 1 = 已锁定
};

// 上下文结构体 - 保存被调用者保存的寄存器
// RISC-V调用约定：ra, sp, s0-s11需要被调用者保存
struct context {
    uint64_t ra;   // 返回地址
    uint64_t sp;   // 栈指针
    uint64_t s0;   // 被调用者保存寄存器
    uint64_t s1;
    uint64_t s2;
    uint64_t s3;
    uint64_t s4;
    uint64_t s5;
    uint64_t s6;
    uint64_t s7;
    uint64_t s8;
    uint64_t s9;
    uint64_t s10;
    uint64_t s11;
};

// 优先级定义
#define PRIORITY_HIGH     0     // 高优先级
#define PRIORITY_NORMAL   1     // 普通优先级
#define PRIORITY_LOW      2     // 低优先级
#define PRIORITY_LEVELS   3     // 优先级级别数

// 时间片定义（以时钟周期为单位）
// 结合定时器中断间隔（见 trap.c 中 timer_interrupt 的 timer_set_next 调用）：
// 这里默认一个时间片约为若干个时钟 tick，保证高优先级任务响应快、普通任务公平、低优先级偶尔运行
#define TIME_SLICE_HIGH    (5 * 10000)   // 高优先级：约 5 个 tick
#define TIME_SLICE_NORMAL  (3 * 10000)   // 普通优先级：约 3 个 tick
#define TIME_SLICE_LOW     (1 * 10000)   // 低优先级：约 1 个 tick

// 进程控制块
struct proc {
    struct spinlock lock;       // 进程锁
    int pid;                    // 进程ID
    int state;                  // 进程状态
    void *chan;                 // 等待通道（用于sleep/wakeup）
    int killed;                 // 是否被杀死
    int xstate;                  // 退出状态
    
    // ==================== 内存管理 ====================
    pagetable_t pagetable;      // 进程页表（虚拟地址空间）
    uint64_t kstack;            // 内核栈物理地址
    uint64_t ustack;            // 用户栈虚拟地址（映射到用户空间高端）
    uint64_t ustack_pa;         // 用户栈物理地址（用于释放内存）
    struct trapframe *trapframe; // 陷阱帧物理地址
    
    struct context context;     // 调度上下文
    uint64_t size;              // 进程大小
    char name[16];              // 进程名称
    void (*entry)(void);        // 进程入口函数
    int started;                // 是否已启动（0=未启动，1=已启动）
    
    // 父子关系
    struct proc *parent;        // 父进程指针
    struct proc *children;      // 子进程链表头
    struct proc *sibling;       // 兄弟进程链表
    
    // ==================== 调度信息 ====================
    int priority;               // 进程优先级（0=高，1=普通，2=低）
    int static_priority;        // 静态优先级（不变）
    uint64_t time_slice;        // 剩余时间片
    uint64_t total_time_slice;  // 总时间片大小
    uint64_t last_run_time;     // 上次运行的时间戳
    uint64_t wait_time;         // 等待时间（用于动态优先级调整）
    
    // 统计信息
    uint64_t create_time;       // 创建时间
    uint64_t run_time;          // 累计运行时间
    uint64_t schedule_count;    // 被调度次数

    // ==================== 文件描述符表 ====================
    struct file *ofile[16];     // 每个进程最多打开的文件数（简化版）
};

// 锁操作
void acquire(struct spinlock *lk);
void release(struct spinlock *lk);
void initlock(struct spinlock *lk, const char *name);

// 调度器接口
void scheduler_init(void);      // 初始化调度器
void scheduler_tick(void);      // 时钟中断调度
void scheduler_yield(void);     // 主动让出CPU
int scheduler_create_proc(void (*entry)(void), const char *name); // 创建进程（默认优先级）
int scheduler_create_proc_with_priority(void (*entry)(void), const char *name, int priority); // 创建进程（指定优先级）
void scheduler_destroy_proc(int pid); // 销毁进程
void scheduler_schedule(void);  // 调度函数
int scheduler_set_priority(int pid, int priority); // 设置进程优先级

// 进程管理接口
struct proc* allocproc(void);   // 分配进程结构
void freeproc(struct proc *p);  // 释放进程资源
//int fork(void);                 // 创建子进程
//void exit(int status);          // 退出当前进程
//int wait(int *status);         // 等待子进程
int growproc(int n);           // 调整进程内存大小
//int kill(int pid);             // 杀死进程
struct proc* myproc(void);     // 获取当前进程

// 进程同步接口
void sleep(void *chan, struct spinlock *lk);  // 在通道上睡眠
void wakeup(void *chan);                      // 唤醒等待通道的进程

// 上下文切换
void swtch(struct context *old, struct context *new);

// 调试接口
void debug_proc_table(void);    // 打印进程表
struct proc* getproc(int pid);  // 根据PID获取进程

// 测试接口
void test_fork_wait(void);      // Fork/Wait测试
void test_process_creation(void);
void test_scheduler(void);
void test_synchronization(void);

// 全局变量
extern struct proc processes[MAX_PROCESSES];
extern struct proc *current_proc_ptr;  // 当前运行进程指针
extern int current_proc;
extern int next_proc;
extern int proc_count;
extern int next_pid;            // 下一个分配的PID


#endif
