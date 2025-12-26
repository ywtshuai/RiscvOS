#include "trap.h"
#include "riscv.h"
#include "printf.h"
#include "scheduler.h"
#include "syscall.h"
#include <stddef.h>

// 外部函数声明
extern void kernelvec(void);
extern void timervec(void);

// 全局变量
static struct trapframe kernel_trapframe; // S 态陷阱帧存放区
struct trapframe *current_trapframe = 0;
int interrupt_count = 0;
uint64_t system_time = 0;

static void copy_trapframe(struct trapframe *dst, const struct trapframe *src) {
    if (!dst || !src) {
        return;
    }
    const uint64_t *s = (const uint64_t *)src;
    uint64_t *d = (uint64_t *)dst;
    for (size_t i = 0; i < sizeof(struct trapframe) / sizeof(uint64_t); i++) {
        d[i] = s[i];
    }
}

// 中断向量表
static interrupt_handler_t interrupt_handlers[MAX_INTERRUPTS];

static inline void advance_sepc_4(void) {
    uint64_t pc = r_sepc();
    w_sepc(pc + 4);
}

// 初始化中断系统
void trap_init(void) {
    // 清零中断向量表
    for (int i = 0; i < MAX_INTERRUPTS; i++) {
        interrupt_handlers[i] = 0;
    }
    
    // 设置中断向量地址
    w_stvec((uint64_t)kernelvec);

    // 设置 S 态陷阱帧指针（trapvec.S 使用 sscratch 交换获取 a0=trapframe 基址）
    w_sscratch((uint64_t)&kernel_trapframe);
    
    // 设置机器模式中断向量
    //w_mtvec((uint64_t)timervec);
    
    // 配置中断委托
    // 将时钟中断委托给S模式
    //w_mideleg(r_mideleg() | MIDELEG_TIMER);
    
    // 将异常委托给S模式
    //w_medeleg(r_medeleg() | MEDELEG_INSTRUCTION_PAGE_FAULT | 
             // MEDELEG_LOAD_PAGE_FAULT | MEDELEG_STORE_PAGE_FAULT);
    
    // 注：不在此处开启中断，避免初始化过程中被打断
    
    my_printf("[TRAP] Interrupt system initialized\n");
}

// 注册中断处理函数
void register_interrupt(int irq, interrupt_handler_t h) {
    if (irq >= 0 && irq < MAX_INTERRUPTS) {
        interrupt_handlers[irq] = h;
        my_printf("[TRAP] Registered interrupt handler for IRQ %d\n", irq);
    }
}

// 开启特定中断
void enable_interrupt(int irq) {
    switch (irq) {
        case 5: // 时钟中断
            w_sie(r_sie() | SIE_STIE);
            break;
        case 9: // 外部中断
            w_sie(r_sie() | SIE_SEIE);
            break;
        case 1: // 软件中断
            w_sie(r_sie() | SIE_SSIE);
            break;
        default:
            my_printf("[TRAP] Unknown interrupt IRQ %d\n", irq);
            break;
    }
}

// 关闭特定中断
void disable_interrupt(int irq) {
    switch (irq) {
        case 5: // 时钟中断
            w_sie(r_sie() & ~SIE_STIE);
            break;
        case 9: // 外部中断
            w_sie(r_sie() & ~SIE_SEIE);
            break;
        case 1: // 软件中断
            w_sie(r_sie() & ~SIE_SSIE);
            break;
        default:
            my_printf("[TRAP] Unknown interrupt IRQ %d\n", irq);
            break;
    }
}

// 开启所有中断
void enable_all_interrupts(void) {
    w_sstatus(r_sstatus() | SSTATUS_SIE);
}

// 关闭所有中断
void disable_all_interrupts(void) {
    w_sstatus(r_sstatus() & ~SSTATUS_SIE);
}

// 内核态中断处理入口
void kerneltrap(void) {
    uint64_t cause = r_scause();
    
    // 检查是中断还是异常
    if (cause & CAUSE_INTERRUPT_MASK) {
        // 处理中断
        cause &= ~CAUSE_INTERRUPT_MASK; // 清除中断标志位
        
        switch (cause) {
            case 5: // 时钟中断
                timer_interrupt();
                break;
            case 9: // 外部中断
                external_interrupt();
                break;
            case 1: // 软件中断
                software_interrupt();
                break;
            default:
                my_printf("[TRAP] Unknown interrupt: %lu\n", cause);
                break;
        }
    } else {
        // 处理异常
        handle_exception(current_trapframe);
    }
}

// 时钟中断处理
void timer_interrupt(void) {
    interrupt_count++;
    system_time++;

    // 设置下一次中断
    // 缩短时钟中断周期，使时间片和优先级调度更加精细
    // 这里设置为约 1/100 秒，可结合 TIME_SLICE_* 实现“多个 tick 为一个时间片”
    timer_set_next(10000);

    // 可选清理（SBI 路径通常无需）
    timer_clear_interrupt();
    
    // 触发调度
    scheduler_tick();
    
    if (interrupt_count % 100 == 0) {
        my_printf("[TIMER] Interrupt count: %d, System time: %lu\n",
                 interrupt_count, system_time);
    }
}

// 外部中断处理
void external_interrupt(void) {
    my_printf("[TRAP] External interrupt received\n");
    // 这里可以处理外部设备中断
}

// 软件中断处理
void software_interrupt(void) {
    my_printf("[TRAP] Software interrupt received\n");
    // 这里可以处理软件中断
}

// 异常处理分发
void handle_exception(struct trapframe *tf) {
    uint64_t cause = r_scause();
    
    switch (cause) {
        case CAUSE_ECALL_U_MODE:
        case CAUSE_ECALL_S_MODE:
            handle_syscall(tf);
            break;
        case CAUSE_LOAD_ACCESS:
            my_printf("[EXCEPTION] Load access fault at 0x%x, stval=0x%x\n",
                      (unsigned int)r_sepc(), (unsigned int)r_stval());
            advance_sepc_4();
            break;
        case CAUSE_STORE_ACCESS:
            my_printf("[EXCEPTION] Store access fault at 0x%x, stval=0x%x\n",
                      (unsigned int)r_sepc(), (unsigned int)r_stval());
            advance_sepc_4();
            break;
        case CAUSE_INSTRUCTION_PAGE_FAULT:
            handle_instruction_page_fault(tf);
            advance_sepc_4();
            break;
        case CAUSE_LOAD_PAGE_FAULT:
            handle_load_page_fault(tf);
            advance_sepc_4();
            break;
        case CAUSE_STORE_PAGE_FAULT:
            handle_store_page_fault(tf);
            advance_sepc_4();
            break;
        case CAUSE_ILLEGAL_INSTRUCTION:
            my_printf("[EXCEPTION] Illegal instruction at 0x%x\n", (unsigned int)r_sepc());
            advance_sepc_4();
            break;
        case CAUSE_BREAKPOINT:
            my_printf("[EXCEPTION] Breakpoint at 0x%x\n", (unsigned int)r_sepc());
            advance_sepc_4();
            break;
        default:
            my_printf("[EXCEPTION] Unknown exception %x at 0x%x (stval=%x)\n",
                      (unsigned int)cause, (unsigned int)r_sepc(), (unsigned int)r_stval());
            // 防止重复陷入，保底推进PC
            advance_sepc_4();
            break;
    }
}

// 系统调用处理
void handle_syscall(struct trapframe *tf) {
    struct proc *p = myproc();
    if (!tf) {
        return;
    }
    if (p == 0) {
        tf->epc += 4;
        return;
    }
    
    struct trapframe *active_tf = tf;
    int need_copy_back = 0;
    
    if (p->trapframe && p->trapframe != tf) {
        copy_trapframe(p->trapframe, tf);
        active_tf = p->trapframe;
        need_copy_back = 1;
    } else if (p->trapframe == 0) {
        p->trapframe = tf;
    }
    
    active_tf->epc += 4; // 跳过 ecall 指令
    syscall_dispatch();
    
    if (need_copy_back) {
        copy_trapframe(tf, active_tf);
    } else {
        tf->epc = active_tf->epc;
    }
    
    if (p->killed) {
        exit(-1);
    }
}

// 指令页故障处理
void handle_instruction_page_fault(struct trapframe *tf) {
    my_printf("[PAGE_FAULT] Instruction page fault at 0x%x, fault address: 0x%x\n", 
             (unsigned int)r_sepc(), (unsigned int)r_stval());
    // 这里可以添加页故障处理逻辑
}

// 加载页故障处理
void handle_load_page_fault(struct trapframe *tf) {
    my_printf("[PAGE_FAULT] Load page fault at 0x%x, fault address: 0x%x\n", 
             (unsigned int)r_sepc(), (unsigned int)r_stval());
    // 这里可以添加页故障处理逻辑
}

// 存储页故障处理
void handle_store_page_fault(struct trapframe *tf) {
    my_printf("[PAGE_FAULT] Store page fault at 0x%x, fault address: 0x%x\n", 
             (unsigned int)r_sepc(), (unsigned int)r_stval());
    // 这里可以添加页故障处理逻辑
}

// 时钟管理函数
void timer_init(void) {
    // 设置时钟比较寄存器
    uint64_t current_time = r_time();
    my_printf("[TIMER] Current time: %x\n", (unsigned int)current_time);
    
    // 设置下一次时钟中断（通过 SBI set_timer 生效）
    w_timecmp(current_time + 1000000); // 1秒后触发中断
    my_printf("[TIMER] Timecmp set to: %x\n", (unsigned int)(current_time + 1000000));
    
    // 启用时钟中断
    enable_interrupt(5);
    // 启用全局中断
    w_sstatus(r_sstatus() | SSTATUS_SIE);
    
    my_printf("[TIMER] Timer initialized (timecmp may not be available)\n");
}

void timer_set_next(uint64_t cycles) {
    uint64_t current_time = r_time();
    w_timecmp(current_time + cycles);
}

// 统一通过 riscv.h 的 w_timecmp/sbi_set_timer 调用

uint64_t timer_get_time(void) {
    return r_time();
}

void timer_clear_interrupt(void) {
    // 时钟中断由硬件自动清除
    // 这里可以添加额外的清理逻辑
}

// 测试函数
void trap_test(void) {
    my_printf("[TEST] Testing interrupt system...\n");
    
    // 测试中断注册
    register_interrupt(5, timer_interrupt);
    
    // 测试中断使能
    enable_interrupt(5);
    
    my_printf("[TEST] Interrupt system test completed\n");
}

void exception_test(void) {
    my_printf("[TEST] Testing exception handling...\n");
    
    // 测试非法指令异常
    asm volatile (".word 0x00000000"); // 非法指令
    
    my_printf("[TEST] Exception test completed\n");
}

void timer_test(void) {
    my_printf("[TEST] Testing timer interrupt...\n");
    
    uint64_t start_time = timer_get_time();
    int start_count = interrupt_count;
    
    my_printf("[TEST] Start time: %x, Start count: %d\n", (unsigned int)start_time, start_count);
    
    // 初始化一次真实的时钟中断
    timer_init();

    // 等待最多 ~3 秒，观察是否至少触发 2 次中断
    int target = start_count + 2;
    uint64_t deadline = start_time + 3000000ULL; // 3s 超时
    while (interrupt_count < target && timer_get_time() < deadline) {
        // busy-wait
    }

    uint64_t end_time = timer_get_time();
    int fired = interrupt_count - start_count;
    my_printf("[TEST] Timer test: interrupts=%d, elapsed=%x cycles\n", fired, (unsigned int)(end_time - start_time));
    if (fired >= 2) {
        my_printf("[TEST] Timer interrupt works.\n");
    } else {
        my_printf("[TEST] Timer interrupt not firing, check SBI/CLINT configuration.\n");
    }
}
