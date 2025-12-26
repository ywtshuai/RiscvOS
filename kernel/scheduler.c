#include "scheduler.h"
#include "trap.h"
#include "printf.h"
#include "kalloc.h"
#include "vm.h"
#include "memlayout.h"
#include <stddef.h>

// memset函数声明（在printf.c中定义）
void *memset(void *dst, int c, size_t n);

// 全局变量
struct proc processes[MAX_PROCESSES];
struct proc *current_proc_ptr = 0;  // 当前运行进程指针
int current_proc = -1;
int next_proc = 0;
int proc_count = 0;
int next_pid = 1;  // 从1开始分配PID

struct proc* myproc(void) {
    return current_proc_ptr;
}

// 进程表锁
static struct spinlock proc_table_lock;

// 调度来源标记：0 = 来自时钟中断（抢占检查），1 = 主动让出 CPU（必然切换）
static int scheduler_from_yield = 0;

// ==================== 锁操作 ====================

static void reap_orphan_zombies(void);
static void wait_for_all_processes(void);

void initlock(struct spinlock *lk, const char *name) {
    (void)name;  // 未使用，避免警告
    lk->locked = 0;
}

void acquire(struct spinlock *lk) {
    // 简单的自旋锁实现
    // 注意：在实际多核系统中需要原子操作
    while (lk->locked) {
        // 自旋等待
    }
    lk->locked = 1;
}

void release(struct spinlock *lk) {
    lk->locked = 0;
}

// ==================== 进程分配和释放 ====================

// 分配一个空闲的进程控制块
struct proc* allocproc(void) {
    struct proc *p;
    
    acquire(&proc_table_lock);
    
    for (p = processes; p < &processes[MAX_PROCESSES]; p++) {
        acquire(&p->lock);
        if (p->state == PROC_UNUSED) {
            // 找到空闲进程槽
            p->pid = next_pid++;
            if (next_pid >= MAX_PROCESSES * 1000) {
                next_pid = 1;  // 防止溢出
            }
            p->state = PROC_USED;
            p->killed = 0;
            p->xstate = 0;
            p->chan = 0;
            p->parent = 0;
            p->children = 0;
            p->sibling = 0;
            p->create_time = timer_get_time();
            p->run_time = 0;
            
            // 初始化调度信息
            p->priority = PRIORITY_NORMAL;
            p->static_priority = PRIORITY_NORMAL;
            p->total_time_slice = TIME_SLICE_NORMAL;
            p->time_slice = p->total_time_slice;
            p->last_run_time = p->create_time;
            p->wait_time = 0;
            p->schedule_count = 0;

            // 初始化文件描述符表
            for (int i = 0; i < 16; i++) {
                p->ofile[i] = 0;
            }
            
            // ==================== 虚拟内存集成 ====================
            
            // 1. 创建进程页表
            p->pagetable = uvmcreate();
            if (!p->pagetable) {
                my_printf("[ALLOCPROC] Failed to create page table for PID %d\n", p->pid);
                p->state = PROC_UNUSED;
                release(&p->lock);
                release(&proc_table_lock);
                return 0;
            }
            
            // 2. 分配内核栈（物理地址，内核态使用）
            p->kstack = (uint64_t)kalloc();
            if (!p->kstack) {
                destroy_pagetable(p->pagetable);
                p->state = PROC_UNUSED;
                release(&p->lock);
                release(&proc_table_lock);
                return 0;
            }
            
            // 3. 分配并映射 Trapframe
            p->trapframe = (struct trapframe*)kalloc();
            if (!p->trapframe) {
                kfree((void*)p->kstack);
                destroy_pagetable(p->pagetable);
                p->state = PROC_UNUSED;
                release(&p->lock);
                release(&proc_table_lock);
                return 0;
            }
            memset(p->trapframe, 0, sizeof(struct trapframe));
            
            // 映射 trapframe 到用户虚拟地址空间的高端
            if (mappages(p->pagetable, TRAPFRAME, PGSIZE, 
                        (uint64_t)p->trapframe, PTE_R | PTE_W) < 0) {
                my_printf("[ALLOCPROC] Failed to map trapframe for PID %d\n", p->pid);
                kfree((void*)p->trapframe);
                kfree((void*)p->kstack);
                destroy_pagetable(p->pagetable);
                p->state = PROC_UNUSED;
                release(&p->lock);
                release(&proc_table_lock);
                return 0;
            }
            
            // 4. 分配并映射用户栈
            char *ustack_pa = kalloc();
            if (!ustack_pa) {
                kfree((void*)p->trapframe);
                kfree((void*)p->kstack);
                destroy_pagetable(p->pagetable);
                p->state = PROC_UNUSED;
                release(&p->lock);
                release(&proc_table_lock);
                return 0;
            }
            p->ustack_pa = (uint64_t)ustack_pa;  // 记录物理地址以便释放
            p->ustack = USTACK_TOP;               // 虚拟地址（栈顶）
            
            // 映射用户栈到虚拟地址空间
            if (mappages(p->pagetable, USTACK_BASE, USTACK_SIZE, 
                        (uint64_t)ustack_pa, PTE_R | PTE_W | PTE_U) < 0) {
                my_printf("[ALLOCPROC] Failed to map user stack for PID %d\n", p->pid);
                kfree((void*)ustack_pa);
                kfree((void*)p->trapframe);
                kfree((void*)p->kstack);
                destroy_pagetable(p->pagetable);
                p->state = PROC_UNUSED;
                release(&p->lock);
                release(&proc_table_lock);
                return 0;
            }
            
            // 5. 初始化上下文
            memset(&p->context, 0, sizeof(p->context));
            
            // 6. 设置 trapframe 中的栈指针为虚拟地址
            p->trapframe->sp = USTACK_TOP;  // 用户栈顶（虚拟地址）
            
            my_printf("[ALLOCPROC] Created process PID %d with virtual memory\n", p->pid);
            my_printf("  - Page table: 0x%lx\n", (uint64_t)p->pagetable);
            my_printf("  - User stack VA: 0x%lx (PA: 0x%lx)\n", p->ustack, p->ustack_pa);
            my_printf("  - Trapframe VA: 0x%lx (PA: 0x%lx)\n", TRAPFRAME, (uint64_t)p->trapframe);
            
            proc_count++;
            release(&p->lock);
            release(&proc_table_lock);
            return p;
        }
        release(&p->lock);
    }
    
    release(&proc_table_lock);
    return 0;
}

// 释放进程资源
// 注意：调用者必须已经持有p->lock
void freeproc(struct proc *p) {
    my_printf("[FREEPROC] Freeing process PID %d\n", p->pid);
    
    // 1. 释放 trapframe 物理页
    if (p->trapframe) {
        kfree((void*)p->trapframe);
        p->trapframe = 0;
    }
    
    // 2. 释放内核栈
    if (p->kstack) {
        kfree((void*)p->kstack);
        p->kstack = 0;
    }
    
    // 3. 释放用户栈物理页（注意：现在用 ustack_pa）
    if (p->ustack_pa) {
        kfree((void*)p->ustack_pa);
        p->ustack_pa = 0;
    }
    
    // 4. 销毁页表（会递归释放所有页表页，但不释放映射的物理页，因为我们已经手动释放了）
    if (p->pagetable) {
        uvmfree(p->pagetable, p->size);
        p->pagetable = 0;
    }

    // 清理进程字段（不要memset整个结构体，会破坏锁）
    p->pid = -1;
    p->state = PROC_UNUSED;
    memset(p->name, 0, sizeof(p->name));
    p->entry = 0;
    p->started = 0;
    p->parent = 0;
    p->children = 0;
    p->sibling = 0;
    memset(&p->context, 0, sizeof(p->context));
    p->create_time = 0;
    p->run_time = 0;
    p->killed = 0;
    p->xstate = 0;
    p->chan = 0;
    p->size = 0;
    p->ustack = 0;
    
    // 清理调度信息
    p->priority = 0;
    p->static_priority = 0;
    p->time_slice = 0;
    p->total_time_slice = 0;
    p->last_run_time = 0;
    p->wait_time = 0;
    p->schedule_count = 0;

    // 清理文件表
    for (int i = 0; i < 16; i++) {
        p->ofile[i] = 0;
    }

    proc_count--;

    my_printf("[FREEPROC] Process freed, proc_count=%d\n", proc_count);

    // 释放锁（调用者已经持有）
    release(&p->lock);
}

// ==================== 进程同步 ====================

// 在通道上睡眠
void sleep(void *chan, struct spinlock *lk) {
    struct proc *p = current_proc_ptr;
    
    if (p == 0) {
        // 没有当前进程，直接返回
        if (lk) release(lk);
        return;
    }
    
    acquire(&p->lock);
    if (lk != &p->lock) {
        release(lk);
    }
    
    // 进入睡眠状态
    p->chan = chan;
    p->state = PROC_SLEEPING;
    
    // 释放进程锁并让出CPU
    release(&p->lock);
    scheduler_yield();
    
    // 被唤醒后重新获取锁
    acquire(&p->lock);
    p->chan = 0;
}

// 唤醒等待通道的所有进程
void wakeup(void *chan) {
    struct proc *p;
    
    for (p = processes; p < &processes[MAX_PROCESSES]; p++) {
        acquire(&p->lock);
        if (p->state == PROC_SLEEPING && p->chan == chan) {
            p->state = PROC_RUNNABLE;
        }
        release(&p->lock);
    }
}

// ==================== 进程管理 ====================

// 创建子进程
int fork(void) {
    struct proc *np;
    struct proc *p = current_proc_ptr;
    
    if (p == 0) {
        return -1;  // 没有当前进程
    }
    
    // 分配新进程
    np = allocproc();
    if (np == 0) {
        return -1;
    }
    
    acquire(&np->lock);
    
    // 复制进程信息
    np->parent = p;
    np->state = PROC_RUNNABLE;
    
    // 继承父进程的优先级
    np->priority = p->priority;
    np->static_priority = p->static_priority;
    np->total_time_slice = p->total_time_slice;
    np->time_slice = np->total_time_slice;
    
    // 复制名称
    int i = 0;
    while (p->name[i] && i < 15) {
        np->name[i] = p->name[i];
        i++;
    }
    np->name[i] = '\0';
    
    // 复制入口函数
    np->entry = p->entry;
    np->started = 0;
    
    // 设置陷阱帧（使用虚拟地址）
    // 子进程从父进程的entry开始执行
    np->trapframe->epc = (uint64_t)np->entry;
    np->trapframe->sp = USTACK_TOP;  // 用户栈顶虚拟地址
    // 注意：trapframe中没有a0字段（a0在trapvec.S中用于传递trapframe地址）
    // 子进程的返回值在真正的fork实现中通过系统调用返回，这里简化处理
    
    // 设置上下文（新进程从entry开始执行）
    // 注意：子进程需要从fork_test_child开始执行，而不是父进程的entry
    // 这里简化处理：子进程从父进程的entry开始，但实际应该从子进程特定的入口开始
    // 为了测试，我们让子进程从fork_test_child开始
    // 但这里我们保持从父进程entry开始，因为fork_test_parent会创建子进程
    np->context.ra = (uint64_t)np->entry;
    np->context.sp = np->kstack + PGSIZE;  // 内核栈顶
    
    // 将新进程添加到父进程的子进程链表
    np->sibling = p->children;
    p->children = np;
    
    release(&np->lock);
    
    my_printf("[FORK] Created child process %d from parent %d\n", np->pid, p->pid);
    return np->pid;
}

// 退出当前进程
__attribute__((noreturn)) void exit(int status) {
    struct proc *p = current_proc_ptr;

    if (p == 0) {
        // 没有当前进程，直接进入死循环
        while (1) {
            asm volatile ("wfi");
        }
    }

    acquire(&p->lock);

    my_printf("[EXIT] Process %d exiting with status %d, parent=%p\n", p->pid, status, p->parent);

    // 设置退出状态
    p->xstate = status;

    // 将子进程的父进程设置为init进程（简化：设为0）
    struct proc *child;
    for (child = p->children; child; child = child->sibling) {
        acquire(&child->lock);
        child->parent = 0;
        release(&child->lock);
    }

    // 所有进程都先设置为ZOMBIE，然后让出CPU
    // 这样可以在进程不再运行时再释放资源，避免在栈上执行时释放栈
    p->state = PROC_ZOMBIE;
    
    if (p->parent) {
        // 有父进程：唤醒父进程
        my_printf("[EXIT] Process %d set to ZOMBIE, waking parent\n", p->pid);
        wakeup(p->parent);
    } else {
        // 孤儿进程：标记为僵尸，由reap_orphan_zombies()清理
        my_printf("[EXIT] Process %d is orphan, set to ZOMBIE\n", p->pid);
    }
    
    release(&p->lock);

    // 让出CPU，等待被回收（由父进程的wait()或reap_orphan_zombies()）
    scheduler_yield();

    // 不应该到达这里
    while (1) {
        asm volatile ("wfi");
    }
}

// 等待子进程退出
int wait(int *status) {
    struct proc *p = current_proc_ptr;
    struct proc *child;
    
    if (p == 0) {
        return -1;
    }
    
    acquire(&proc_table_lock);
    
    for (;;) {
        // 查找僵尸子进程
        for (child = processes; child < &processes[MAX_PROCESSES]; child++) {
            acquire(&child->lock);
            if (child->parent == p && child->state == PROC_ZOMBIE) {
                // 找到僵尸子进程
                if (status) {
                    *status = child->xstate;
                }
                int pid = child->pid;
                
                // 从父进程的子进程链表中移除
                struct proc **prev = &p->children;
                while (*prev && *prev != child) {
                    prev = &(*prev)->sibling;
                }
                if (*prev) {
                    *prev = child->sibling;
                }
                
                // 释放子进程资源（freeproc内部会释放child->lock）
                freeproc(child);
                // 注意：freeproc已经释放了child->lock，不要再次释放
                release(&proc_table_lock);
                
                my_printf("[WAIT] Process %d waited for child %d\n", p->pid, pid);
                return pid;
            }
            release(&child->lock);
        }
        
        // 没有找到僵尸子进程，检查是否还有子进程
        int has_children = 0;
        for (child = processes; child < &processes[MAX_PROCESSES]; child++) {
            acquire(&child->lock);
            if (child->parent == p) {
                has_children = 1;
                release(&child->lock);
                break;
            }
            release(&child->lock);
        }
        
        if (!has_children) {
            // 没有子进程了
            release(&proc_table_lock);
            return -1;
        }
        
        // 有子进程但都不是僵尸，等待
        release(&proc_table_lock);
        sleep(p, &proc_table_lock);
        acquire(&proc_table_lock);
    }
}

int growproc(int n) {
    struct proc *p = myproc();
    if (p == 0) {
        return -1;
    }
    
    acquire(&p->lock);
    uint64_t sz = p->size;
    uint64_t new_sz = sz;
    
    if (n > 0) {
        uint64_t target = sz + (uint64_t)n;
        uint64_t updated = uvmalloc(p->pagetable, sz, target);
        if (updated == 0) {
            release(&p->lock);
            return -1;
        }
        new_sz = updated;
    } else if (n < 0) {
        uint64_t dec = (uint64_t)(-n);
        uint64_t target = (dec > sz) ? 0 : (sz - dec);
        new_sz = uvmdealloc(p->pagetable, sz, target);
    }
    
    p->size = new_sz;
    release(&p->lock);
    return 0;
}

int kill(int pid) {
    for (struct proc *p = processes; p < &processes[MAX_PROCESSES]; p++) {
        acquire(&p->lock);
        if (p->pid == pid) {
            p->killed = 1;
            if (p->state == PROC_SLEEPING) {
                p->state = PROC_RUNNABLE;
            }
            release(&p->lock);
            return 0;
        }
        release(&p->lock);
    }
    return -1;
}

// ==================== 调度器 ====================

// 初始化调度器
void scheduler_init(void) {
    // 初始化进程表锁
    initlock(&proc_table_lock, "proc_table");
    
    // 清零所有进程控制块
    for (int i = 0; i < MAX_PROCESSES; i++) {
        initlock(&processes[i].lock, "proc");
        processes[i].pid = -1;
        processes[i].state = PROC_UNUSED;
        processes[i].pagetable = 0;     // 页表
        processes[i].kstack = 0;
        processes[i].ustack = 0;
        processes[i].ustack_pa = 0;     // 用户栈物理地址
        processes[i].trapframe = 0;
        processes[i].chan = 0;
        processes[i].killed = 0;
        processes[i].xstate = 0;
        processes[i].size = 0;
        processes[i].name[0] = '\0';
        processes[i].entry = 0;
        processes[i].started = 0;
        processes[i].parent = 0;
        processes[i].children = 0;
        processes[i].sibling = 0;
        processes[i].create_time = 0;
        processes[i].run_time = 0;
        
        // 初始化调度信息
        processes[i].priority = PRIORITY_NORMAL;
        processes[i].static_priority = PRIORITY_NORMAL;
        processes[i].time_slice = TIME_SLICE_NORMAL;
        processes[i].total_time_slice = TIME_SLICE_NORMAL;
        processes[i].last_run_time = 0;
        processes[i].wait_time = 0;
        processes[i].schedule_count = 0;
    }
    
    my_printf("[SCHEDULER] Scheduler initialized with virtual memory support\n");
}

// 时钟中断调度
void scheduler_tick(void) {
    // 时钟中断触发的调度：根据时间片和优先级决定是否抢占
    if (proc_count > 0) {
        scheduler_schedule();
    }
}

// 主动让出CPU
void scheduler_yield(void) {
    if (proc_count > 0) {
        // 标记本次调度来源为主动让出，强制进行一次调度切换
        scheduler_from_yield = 1;
        scheduler_schedule();
        scheduler_from_yield = 0;
    }
}

// 根据优先级获取时间片大小
static uint64_t get_time_slice_for_priority(int priority) {
    switch (priority) {
        case PRIORITY_HIGH:   return TIME_SLICE_HIGH;
        case PRIORITY_LOW:    return TIME_SLICE_LOW;
        default:              return TIME_SLICE_NORMAL;
    }
}

// 设置进程优先级
int scheduler_set_priority(int pid, int priority) {
    if (priority < PRIORITY_HIGH || priority >= PRIORITY_LEVELS) {
        my_printf("[SCHEDULER] Invalid priority %d (must be 0-%d)\n", priority, PRIORITY_LEVELS - 1);
        return -1;
    }
    
    struct proc *p = getproc(pid);
    if (p == 0 || p->state == PROC_UNUSED) {
        my_printf("[SCHEDULER] Process %d not found\n", pid);
        return -1;
    }
    
    acquire(&p->lock);
    p->priority = priority;
    p->static_priority = priority;
    p->total_time_slice = get_time_slice_for_priority(priority);
    p->time_slice = p->total_time_slice;
    release(&p->lock);
    
    my_printf("[SCHEDULER] Set process %d priority to %d (time_slice=%lu)\n", 
             pid, priority, p->total_time_slice);
    return 0;
}

// 创建进程（默认优先级为PRIORITY_NORMAL）
int scheduler_create_proc(void (*entry)(void), const char *name) {
    return scheduler_create_proc_with_priority(entry, name, PRIORITY_NORMAL);
}

// 创建进程（指定优先级）
int scheduler_create_proc_with_priority(void (*entry)(void), const char *name, int priority) {
    if (priority < PRIORITY_HIGH || priority >= PRIORITY_LEVELS) {
        my_printf("[SCHEDULER] Invalid priority %d, using PRIORITY_NORMAL\n", priority);
        priority = PRIORITY_NORMAL;
    }
    
    struct proc *p = allocproc();
    if (p == 0) {
        my_printf("[SCHEDULER] Failed to create process: no free slots\n");
        return -1;
    }
    
    acquire(&p->lock);
    
    p->state = PROC_RUNNABLE;
    p->entry = entry;
    p->started = 0;
    
    // 设置优先级和时间片
    p->priority = priority;
    p->static_priority = priority;
    p->total_time_slice = get_time_slice_for_priority(priority);
    p->time_slice = p->total_time_slice;
            
    // 复制进程名称
    int i = 0;
    while (name[i] && i < 15) {
        p->name[i] = name[i];
        i++;
    }
    p->name[i] = '\0';
    
    // 设置陷阱帧（使用虚拟地址）
    p->trapframe->epc = (uint64_t)entry;
    p->trapframe->sp = USTACK_TOP;  // 用户栈顶虚拟地址
    
    // 设置上下文（内核栈使用物理地址）
    p->context.ra = 0;
    p->context.sp = p->kstack + PGSIZE;
    
    release(&p->lock);
    
    my_printf("[SCHEDULER] Created process %d: %s (priority=%d, time_slice=%lu, entry=0x%lx)\n", 
             p->pid, name, priority, p->total_time_slice, (uint64_t)entry);
    return p->pid;
}

// 销毁进程
void scheduler_destroy_proc(int pid) {
    struct proc *p = getproc(pid);
    if (p == 0) {
        my_printf("[SCHEDULER] Invalid process ID: %d\n", pid);
        return;
    }
    
    acquire(&p->lock);
    
    if (p->state == PROC_UNUSED) {
        release(&p->lock);
        my_printf("[SCHEDULER] Process %d already destroyed\n", pid);
        return;
    }
    
    // 释放资源（freeproc内部会释放p->lock）
    freeproc(p);
    // 注意：freeproc已经释放了p->lock，不要再次释放
    
    my_printf("[SCHEDULER] Destroyed process %d\n", pid);
}

// 动态优先级调整：长时间等待的进程提升优先级，避免饥饿
static void adjust_priority(struct proc *p, uint64_t current_time) {
    // 计算等待时间
    p->wait_time = current_time - p->last_run_time;
    
    // 如果等待时间超过阈值，临时提升优先级
    // 对低优先级进程更敏感，避免长期饥饿
    uint64_t boost_threshold;
    if (p->static_priority == PRIORITY_LOW) {
        boost_threshold = 200000;      // 低优先级等待较短时间即可提升
    } else {
        boost_threshold = 400000;      // 普通优先级稍长一点
    }

    if (p->wait_time > boost_threshold && p->priority > PRIORITY_HIGH) {
        p->priority--;
        my_printf("[SCHEDULER] Process %d priority boosted to %d (wait_time=%lu)\n", 
                 p->pid, p->priority, p->wait_time);
    }
}

// 查找最高优先级的可运行进程
static struct proc* find_highest_priority_proc(uint64_t current_time) {
    struct proc *best = 0;
    int best_priority = PRIORITY_LEVELS;
    
    // 遍历所有进程，找到最高优先级的可运行进程
    for (int i = 0; i < MAX_PROCESSES; i++) {
        struct proc *p = &processes[i];
        acquire(&p->lock);
        
        if (p->state == PROC_RUNNABLE) {
            // 调整动态优先级
            adjust_priority(p, current_time);
            
            // 选择优先级最高的进程
            // 如果优先级相同，选择等待时间最长的
            if (p->priority < best_priority || 
                (p->priority == best_priority && (!best || p->wait_time > best->wait_time))) {
                if (best) {
                    release(&best->lock);
                }
                best = p;
                best_priority = p->priority;
                continue;  // 保持锁定
            }
        }
        
        release(&p->lock);
    }
    
    return best;  // 注意：返回时保持best的锁定状态
}

// 调度函数
void scheduler_schedule(void) {
    struct context *old_context = 0;
    uint64_t current_time = timer_get_time();
    int from_yield = scheduler_from_yield;
    struct proc *prev = current_proc_ptr;
    int prev_priority = PRIORITY_LEVELS;
    uint64_t prev_time_slice = 0;
    int prev_was_running = 0;
    
    // 先尝试回收孤儿僵尸，避免占用进程槽
    reap_orphan_zombies();
    
    if (proc_count == 0) {
        return;
    }

    // 记录当前正在运行进程的状态，但先不急着切换，后面根据时间片/优先级决定是否真正抢占
    if (prev) {
        acquire(&prev->lock);
        if (prev->state == PROC_RUNNING) {
            prev_was_running = 1;

            // 更新运行时间统计
            uint64_t run_duration = current_time - prev->last_run_time;
            prev->run_time += run_duration;
            
            // 检查时间片是否用完
            if (prev->time_slice > run_duration) {
                prev->time_slice -= run_duration;
            } else {
                // 时间片用完，重置时间片并恢复静态优先级
                prev->time_slice = prev->total_time_slice;
                prev->priority = prev->static_priority;
                my_printf("[SCHEDULER] Process %d time slice exhausted, priority reset to %d\n",
                         prev->pid, prev->priority);
            }

            prev_time_slice = prev->time_slice;
            prev_priority = prev->priority;
        }
        release(&prev->lock);
    }
    
    // 查找最高优先级的可运行进程
    struct proc *next = find_highest_priority_proc(current_time);

    // 决定是否需要从当前进程切换到 next：
    // 1) 当前没有在运行的进程，或者
    // 2) 来自 scheduler_yield 主动让出，或者
    // 3) 时间片用完，或者
    // 4) 存在比当前优先级更高的可运行进程（高优先级实时任务抢占）
    int need_switch = 0;
    if (!prev || !prev_was_running) {
        need_switch = 1;
    } else if (from_yield) {
        need_switch = 1;
    } else if (prev_time_slice == 0) {
        need_switch = 1;
    } else if (next && next->priority < prev_priority) {
        need_switch = 1;
    }

    // 如果不需要切换（例如时间片未到且没有更高优先级进程），释放 next 的锁后直接返回
    if (!need_switch) {
        if (next) {
            release(&next->lock);
        }
        return;
    }

    // 如果需要切换但没有找到可运行的进程，输出调试信息
    if (!next) {
        my_printf("[SCHEDULER] No runnable processes found when scheduling, proc_count=%d\n", proc_count);
        // 输出所有进程的状态用于调试
        for (int i = 0; i < MAX_PROCESSES; i++) {
            struct proc *p = &processes[i];
            acquire(&p->lock);
            my_printf("[SCHEDULER] Process %d: state=%d, pid=%d, priority=%d\n", 
                     i, p->state, p->pid, p->priority);
            release(&p->lock);
        }
        reap_orphan_zombies();
        return;
    }

    // 将当前运行进程重新标记为 RUNNABLE，并保存上下文
    if (prev && prev_was_running) {
        acquire(&prev->lock);
        if (prev->state == PROC_RUNNING) {
            prev->state = PROC_RUNNABLE;
            old_context = &prev->context;
        }
        release(&prev->lock);
    }

    // 切换到下一个进程
    if (next) {
        // 注意：next的锁已经在find_highest_priority_proc中获取
        
        // 更新调度统计
        next->schedule_count++;
        next->last_run_time = current_time;
        next->state = PROC_RUNNING;
        
        // 恢复静态优先级（如果之前被临时提升过）
        if (next->priority != next->static_priority) {
            next->priority = next->static_priority;
        }
        
        // 重置等待时间
        next->wait_time = 0;
        
        // 找到next在进程表中的索引
        int next_idx = next - processes;
        current_proc_ptr = next;
        current_proc = next_idx;

        my_printf("[SCHEDULER] Selected process %d (PID %d, priority=%d, time_slice=%lu, scheduled=%lu times)\n", 
                 current_proc, next->pid, next->priority, next->time_slice, next->schedule_count);

        // 如果进程还未启动，需要初始化上下文
        if (!next->started && next->entry) {
            // 设置上下文，让进程从entry开始执行
            // 注意：进程执行完后应该调用exit()来退出
            next->context.ra = (uint64_t)next->entry;
            next->context.sp = next->kstack + PGSIZE;
            next->started = 1;
        }
        
        // ==================== 虚拟内存：切换页表 ====================
        // 构造 satp 值：MODE(Sv39=8) | ASID(0) | PPN(页表物理页号)
        // satp 格式 (RISC-V Sv39):
        //   [63:60] MODE = 8 (Sv39)
        //   [59:44] ASID = 0 (地址空间标识符，简化为0)
        //   [43:0]  PPN  = 页表物理地址 >> 12
        uint64_t satp = (8L << 60) | (((uint64_t)next->pagetable >> 12) & 0xFFFFFFFFFFF);
        
        my_printf("[SCHEDULER] Switching to page table 0x%lx (satp=0x%lx)\n", 
                 (uint64_t)next->pagetable, satp);
        
        release(&next->lock);
        
        my_printf("[SCHEDULER] Switched to process %d: %s (run_time=%lu)\n", 
                 current_proc, current_proc_ptr->name, next->run_time);
        
        // 执行上下文切换
        // 如果没有old_context，说明这是第一次调度，需要创建一个临时上下文
        struct context scheduler_context;
        struct context *old_ctx = old_context;
        
        if (!old_ctx) {
            // 第一次调度，保存当前调度器上下文
            // 注意：这里简化处理，实际应该保存调度器的上下文
            old_ctx = &scheduler_context;
            // 初始化临时上下文（实际上不会被使用，因为新进程会从entry开始）
            memset(old_ctx, 0, sizeof(struct context));
        }
        
        // 写入 satp 寄存器，切换到新进程的页表
        asm volatile("csrw satp, %0" : : "r" (satp));
        
        // 刷新 TLB（Translation Lookaside Buffer），确保旧的地址映射失效
        asm volatile("sfence.vma zero, zero");
        
        // 执行上下文切换
        swtch(old_ctx, &next->context);
        
        // ==================== 切换回来后 ====================
        // 注意：此时我们可能还在用户进程的页表中，需要切回内核页表（如果有的话）
        // 简化处理：这里假设内核代码段是恒等映射（物理地址=虚拟地址）
        
        // 如果返回到这里，说明从某个进程切换回来
        // 检查当前进程是否已经退出
        if (current_proc_ptr) {
            acquire(&current_proc_ptr->lock);
            if (current_proc_ptr->state == PROC_ZOMBIE) {
                // 进程已退出，清理并继续调度
                release(&current_proc_ptr->lock);
                // 这里应该由父进程的wait来清理，暂时跳过
            } else {
                release(&current_proc_ptr->lock);
            }
        }
        
        // 切换回来后再清理孤儿僵尸，避免在其栈上执行时被释放
        reap_orphan_zombies();
    }
}

// ==================== 调试和工具函数 ====================

// 根据PID获取进程
struct proc* getproc(int pid) {
    struct proc *p;
    for (p = processes; p < &processes[MAX_PROCESSES]; p++) {
        if (p->pid == pid) {
            return p;
        }
    }
    return 0;
}

// 打印进程表
void debug_proc_table(void) {
    struct proc *p;
    
    my_printf("=== Process Table ===\n");
    my_printf("Total processes: %d\n", proc_count);
    my_printf("Current process: %d\n", current_proc);
    my_printf("PID\tState\t\tPrio\tTimeSlice\tRunTime\t\tScheduled\tName\n");
    
    for (p = processes; p < &processes[MAX_PROCESSES]; p++) {
        acquire(&p->lock);
        if (p->state != PROC_UNUSED) {
            const char *state_str = "UNKNOWN";
            switch (p->state) {
                case PROC_UNUSED: state_str = "UNUSED"; break;
                case PROC_USED: state_str = "USED"; break;
                case PROC_SLEEPING: state_str = "SLEEPING"; break;
                case PROC_RUNNABLE: state_str = "RUNNABLE"; break;
                case PROC_RUNNING: state_str = "RUNNING"; break;
                case PROC_ZOMBIE: state_str = "ZOMBIE"; break;
            }
            
            const char *priority_str = "NORMAL";
            switch (p->priority) {
                case PRIORITY_HIGH: priority_str = "HIGH"; break;
                case PRIORITY_LOW: priority_str = "LOW"; break;
                default: priority_str = "NORMAL"; break;
            }
            
            my_printf("%d\t%s\t%s\t%lu\t\t%lu\t%lu\t\t%s\n", 
                     p->pid, state_str, priority_str, p->time_slice, 
                     p->run_time, p->schedule_count, p->name);
        }
        release(&p->lock);
    }
    my_printf("===================\n");
}

// ==================== 进程管理测试 ====================

static int create_test_process(void (*entry)(void)) {
    return scheduler_create_proc(entry, "test_proc");
}

static uint64_t get_time_cycles(void) {
    return timer_get_time();
}

static void wait_for_all_processes(void) {
    // 暂时禁用定时器中断，避免冲突
    disable_interrupt(5);

    my_printf("[DEBUG] Waiting for all processes to finish (proc_count=%d)...\n", proc_count);

    int guard = 0;
    int last_proc_count = proc_count;
    int stable_count = 0;  // 连续不变的次数
    
    while (proc_count > 0 && guard < 10000) {
        // 先清理僵尸进程
        reap_orphan_zombies();
        
        // 然后尝试调度（可能会触发更多进程退出）
        if (proc_count > 0) {
            scheduler_tick();
        }
        
        // 再次清理（调度后可能有新的僵尸）
        reap_orphan_zombies();
        
        for (volatile int j = 0; j < 10000; j++);

        // 检查进程计数是否变化
        if (proc_count == last_proc_count) {
            stable_count++;
            // 如果连续10次没有变化，强制清理所有僵尸进程
            if (stable_count >= 10) {
                my_printf("[DEBUG] proc_count stable at %d, forcing cleanup...\n", proc_count);
                // 强制清理所有僵尸进程
                struct proc *p;
                for (p = processes; p < &processes[MAX_PROCESSES]; p++) {
                    acquire(&p->lock);
                    if (p->state == PROC_ZOMBIE) {
                        my_printf("[DEBUG] Force cleaning zombie process %d (parent=%p)\n", 
                                 p->pid, (void*)p->parent);
                        freeproc(p);
                        continue;
                    }
                    release(&p->lock);
                }
                stable_count = 0;
            }
        } else {
            stable_count = 0;
            my_printf("[DEBUG] proc_count changed from %d to %d\n", last_proc_count, proc_count);
            last_proc_count = proc_count;
        }

        // 每100次循环输出一次状态
        if (guard % 100 == 0) {
            my_printf("[DEBUG] proc_count=%d, guard=%d, stable=%d\n", proc_count, guard, stable_count);
        }
        guard++;
    }

    my_printf("[DEBUG] wait_for_all_processes finished (proc_count=%d, guard=%d)\n", proc_count, guard);

    // 最后再清理一次，确保所有僵尸都被清理
    if (proc_count > 0) {
        my_printf("[WARN] wait_for_all_processes timeout, remaining=%d processes, forcing cleanup\n", proc_count);
        struct proc *p;
        for (p = processes; p < &processes[MAX_PROCESSES]; p++) {
            acquire(&p->lock);
            if (p->state == PROC_ZOMBIE || p->state == PROC_RUNNABLE) {
                my_printf("[DEBUG] Force cleaning process %d (state=%d)\n", p->pid, p->state);
                freeproc(p);
                continue;
            }
            release(&p->lock);
        }
        my_printf("[DEBUG] After force cleanup, proc_count=%d\n", proc_count);
    } else {
        my_printf("[DEBUG] All processes finished successfully\n");
    }

    // 重新启用定时器中断
    enable_interrupt(5);
}

// 测试任务：简单进程
static void simple_task(void) {
    int pid = current_proc_ptr ? current_proc_ptr->pid : -1;
    my_printf("[SIMPLE_TASK] Process %d starting\n", pid);
    for (int i = 0; i < 3; i++) {
        my_printf("[SIMPLE_TASK] Process %d - Iteration %d\n", pid, i);
        scheduler_yield();
        my_printf("[SIMPLE_TASK] Process %d - Back from yield %d\n", pid, i);
        for (volatile int j = 0; j < 100000; j++);  // 减少延迟
    }
    my_printf("[SIMPLE_TASK] Process %d finished, calling exit(0)\n", pid);
    exit(0);
}

// 测试任务：CPU密集型进程
static void cpu_intensive_task(void) {
    int pid = current_proc_ptr ? current_proc_ptr->pid : -1;
    my_printf("[CPU_TASK] Process %d running\n", pid);
    volatile uint64_t sum = 0;
    for (int i = 0; i < 100; i++) {
        for (volatile int j = 0; j < 100000; j++) {
            sum += j;
        }
        scheduler_yield();
    }
    my_printf("[CPU_TASK] Process %d finished, sum=%x\n", pid, (unsigned int)sum);
    exit(0);
}

#define BUFFER_SIZE 10
static volatile int shared_buffer[BUFFER_SIZE];
static volatile int buffer_count = 0;
static volatile int buffer_in = 0;
static volatile int buffer_out = 0;
static struct spinlock buffer_lock;
static void *producer_chan = (void*)&shared_buffer;
static void *consumer_chan = (void*)(&shared_buffer + 1);

static void reap_orphan_zombies(void) {
    struct proc *p;
    for (p = processes; p < &processes[MAX_PROCESSES]; p++) {
        acquire(&p->lock);
        if (p->state == PROC_ZOMBIE && p->parent == 0) {
            // freeproc()内部会释放锁，所以这里直接调用即可
            freeproc(p);
            // 注意：freeproc已经释放了锁，不要再次释放
            continue;
        }
        release(&p->lock);
    }
}

static void shared_buffer_init(void) {
    initlock(&buffer_lock, "buffer");
    buffer_count = 0;
    buffer_in = 0;
    buffer_out = 0;
    for (int i = 0; i < BUFFER_SIZE; i++) {
        shared_buffer[i] = 0;
    }
    my_printf("[BUFFER] Shared buffer initialized\n");
}

static void producer_task(void) {
    int pid = current_proc_ptr ? current_proc_ptr->pid : -1;
    my_printf("[PRODUCER] Process %d started\n", pid);
    
    for (int i = 1; i <= 20; i++) {
        acquire(&buffer_lock);
        while (buffer_count >= BUFFER_SIZE) {
            release(&buffer_lock);
            sleep(producer_chan, &buffer_lock);
            acquire(&buffer_lock);
        }
        shared_buffer[buffer_in] = i;
        buffer_in = (buffer_in + 1) % BUFFER_SIZE;
        buffer_count++;
        my_printf("[PRODUCER] Produced item %d, count=%d\n", i, buffer_count);
        release(&buffer_lock);
        wakeup(consumer_chan);
        scheduler_yield();
    }
    
    my_printf("[PRODUCER] Process %d finished\n", pid);
    exit(0);
}

static void consumer_task(void) {
    int pid = current_proc_ptr ? current_proc_ptr->pid : -1;
    my_printf("[CONSUMER] Process %d started\n", pid);
    
    int consumed = 0;
    while (consumed < 20) {
        acquire(&buffer_lock);
        while (buffer_count == 0) {
            release(&buffer_lock);
            sleep(consumer_chan, &buffer_lock);
            acquire(&buffer_lock);
        }
        int item = shared_buffer[buffer_out];
        shared_buffer[buffer_out] = 0;
        buffer_out = (buffer_out + 1) % BUFFER_SIZE;
        buffer_count--;
        consumed++;
        my_printf("[CONSUMER] Consumed item %d, count=%d\n", item, buffer_count);
        release(&buffer_lock);
        wakeup(producer_chan);
        scheduler_yield();
    }
    
    my_printf("[CONSUMER] Process %d finished, consumed %d items\n", pid, consumed);
    exit(0);
}

void test_process_creation(void) {
    my_printf("[TEST] Testing process creation...\n");

    int total = 0;
    int pid = create_test_process(simple_task);
    if (pid <= 0) {
        panic("create_process failed");
    }
    total++;
    my_printf("[TEST] Created process with PID: %d\n", pid);

    for (int i = 0; i < MAX_PROCESSES + 5; i++) {
        int new_pid = create_test_process(simple_task);
        if (new_pid > 0) {
            total++;
        } else {
            break;
        }
    }
    my_printf("[TEST] Created %d processes (max: %d)\n", total - 1, MAX_PROCESSES);

    my_printf("[TEST] Running scheduler briefly to let processes start...\n");
    for (int i = 0; i < 10; i++) {
        scheduler_tick();
        for (volatile int j = 0; j < 50000; j++);
    }
    my_printf("[TEST] Finished initial ticks, proc_count=%d, calling wait_for_all_processes()...\n", proc_count);

    wait_for_all_processes();

    my_printf("[TEST] Process creation test completed\n");
}

void test_scheduler(void) {
    my_printf("[TEST] Testing scheduler...\n");

    for (int i = 0; i < 3; i++) {
        create_test_process(cpu_intensive_task);
    }

    uint64_t start_time = get_time_cycles();
    for (int i = 0; i < 500; i++) {
        scheduler_tick();
        for (volatile int j = 0; j < 100000; j++);
    }
    uint64_t end_time = get_time_cycles();
    my_printf("[TEST] Scheduler test completed in %x cycles\n",
             (unsigned int)(end_time - start_time));

    wait_for_all_processes();

    my_printf("[TEST] Scheduler test finished\n");
}

void test_synchronization(void) {
    my_printf("[TEST] Testing synchronization...\n");

    shared_buffer_init();
    create_test_process(producer_task);
    create_test_process(consumer_task);

    for (int i = 0; i < 800; i++) {
        scheduler_tick();
        for (volatile int j = 0; j < 100000; j++);
    }

    wait_for_all_processes();

    my_printf("[TEST] Synchronization test completed\n");
}

// ==================== 测试进程 ====================

void test_proc1(void) {
    my_printf("[PROC1] Process 1 running\n");
    for (int i = 0; i < 5; i++) {
        my_printf("[PROC1] Iteration %d\n", i);
        scheduler_yield();  // 主动让出CPU
        for (volatile int j = 0; j < 1000000; j++);
    }
    my_printf("[PROC1] Process 1 finished\n");
    exit(0);
}

void test_proc2(void) {
    my_printf("[PROC2] Process 2 running\n");
    for (int i = 0; i < 5; i++) {
        my_printf("[PROC2] Iteration %d\n", i);
        scheduler_yield();  // 主动让出CPU
        for (volatile int j = 0; j < 1000000; j++);
    }
    my_printf("[PROC2] Process 2 finished\n");
    exit(0);
}

// 调度器测试
void scheduler_test(void) {
    my_printf("[TEST] Testing scheduler...\n");
    
    // 创建测试进程
    int pid1 = scheduler_create_proc(test_proc1, "test1");
    int pid2 = scheduler_create_proc(test_proc2, "test2");
    
    if (pid1 >= 0 && pid2 >= 0) {
        my_printf("[TEST] Created test processes: %d, %d\n", pid1, pid2);
        
        // 运行几个调度周期
        for (int i = 0; i < 20; i++) {
            scheduler_tick();
            for (volatile int j = 0; j < 1000000; j++);
        }
        
        // 打印进程表
        debug_proc_table();
    }
    
    my_printf("[TEST] Scheduler test completed\n");
}

// Fork/Wait测试进程
void fork_test_child(void) {
    my_printf("[FORK_TEST] Child process running, PID: %d\n", 
             current_proc_ptr ? current_proc_ptr->pid : -1);
    for (int i = 0; i < 3; i++) {
        my_printf("[FORK_TEST] Child iteration %d\n", i);
        scheduler_yield();
        for (volatile int j = 0; j < 500000; j++);
    }
    my_printf("[FORK_TEST] Child process exiting\n");
    exit(42);  // 退出状态42
}

void fork_test_parent(void) {
    my_printf("[FORK_TEST] Parent process running, PID: %d\n",
             current_proc_ptr ? current_proc_ptr->pid : -1);
    
    // 创建子进程（使用fork_test_child作为子进程入口）
    // 注意：在真正的fork中，子进程从fork调用点继续执行
    // 这里我们简化：直接创建子进程并设置其入口为fork_test_child
    struct proc *child = allocproc();
    if (child == 0) {
        my_printf("[FORK_TEST] Failed to create child process\n");
        exit(1);
    }
    
    acquire(&child->lock);
    child->parent = current_proc_ptr;
    child->state = PROC_RUNNABLE;
    child->entry = fork_test_child;  // 子进程从fork_test_child开始
    child->started = 0;
    
    // 复制名称
    int i = 0;
    while (current_proc_ptr->name[i] && i < 15) {
        child->name[i] = current_proc_ptr->name[i];
        i++;
    }
    child->name[i] = '\0';
    
    // 设置陷阱帧（使用虚拟地址）
    child->trapframe->epc = (uint64_t)child->entry;
    child->trapframe->sp = USTACK_TOP;  // 用户栈顶虚拟地址
    // 注意：trapframe中没有a0字段（a0在trapvec.S中用于传递trapframe地址）
    // 子进程的返回值在真正的fork实现中通过系统调用返回，这里简化处理
    
    // 设置上下文
    child->context.ra = (uint64_t)child->entry;
    child->context.sp = child->kstack + PGSIZE;
    
    // 添加到子进程链表
    child->sibling = current_proc_ptr->children;
    current_proc_ptr->children = child;
    
    int child_pid = child->pid;
    release(&child->lock);
    
    my_printf("[FORK_TEST] Parent forked child with PID: %d\n", child_pid);
    
    // 等待子进程
    int status;
    int waited_pid = wait(&status);
    if (waited_pid == child_pid) {
        my_printf("[FORK_TEST] Parent waited for child %d, exit status: %d\n", 
                 waited_pid, status);
    } else {
        my_printf("[FORK_TEST] Wait returned unexpected PID: %d\n", waited_pid);
    }
    
    my_printf("[FORK_TEST] Parent process exiting\n");
    exit(0);
}

// Fork/Wait测试
void test_fork_wait(void) {
    my_printf("[TEST] Testing fork/wait...\n");
    
    // 创建一个父进程来测试fork/wait
    int parent_pid = scheduler_create_proc(fork_test_parent, "fork_parent");
    if (parent_pid >= 0) {
        my_printf("[TEST] Created parent process: %d\n", parent_pid);
        
        // 运行调度，让进程执行
        for (int i = 0; i < 30; i++) {
            scheduler_tick();
            for (volatile int j = 0; j < 1000000; j++);
        }
        
        // 打印进程表
        debug_proc_table();
    }
    
    my_printf("[TEST] Fork/wait test completed\n");
}
