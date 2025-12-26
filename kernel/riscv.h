#include <stddef.h>
void panic(const char *msg);
#ifndef RISCV_H
#define RISCV_H

#include <stdint.h>

// RISC-V Sv39 页表相关
#define PGSIZE 4096
#define PGSHIFT 12
#define PXMASK 0x1FF // 9 bits
#define PXSHIFT(level) (PGSHIFT + (9 * (level)))

// 获取虚拟地址的第 level 层页表索引
#define PX(level, va) ((((uint64_t)(va)) >> PXSHIFT(level)) & PXMASK)

// 取页内偏移
#define PAGE_OFFSET(va) ((va) & (PGSIZE-1))

// 取页对齐
#define PGROUNDDOWN(a) (((a)) & ~(PGSIZE-1))
#define PGROUNDUP(a) ((((a) + PGSIZE-1) & ~(PGSIZE-1)))

// Sv39 页表项 flag
#define PTE_V (1L << 0) // valid
#define PTE_R (1L << 1) // readable
#define PTE_W (1L << 2) // writable
#define PTE_X (1L << 3) // executable
#define PTE_U (1L << 4) // user
#define PTE_G (1L << 5) // global
#define PTE_A (1L << 6) // accessed
#define PTE_D (1L << 7) // dirty

// 取物理页号
#define PTE2PA(pte) (((pte) >> 10) << 12)
// 物理地址转页表项
#define PA2PTE(pa)  (((pa) >> 12) << 10)

typedef uint64_t pte_t;
typedef uint64_t* pagetable_t;

// RISC-V 中断和异常相关定义
// 中断原因 (mcause/scause)
#define CAUSE_MISALIGNED_FETCH    0x0
#define CAUSE_FETCH_ACCESS        0x1
#define CAUSE_ILLEGAL_INSTRUCTION 0x2
#define CAUSE_BREAKPOINT          0x3
#define CAUSE_MISALIGNED_LOAD     0x4
#define CAUSE_LOAD_ACCESS         0x5
#define CAUSE_MISALIGNED_STORE    0x6
#define CAUSE_STORE_ACCESS        0x7
#define CAUSE_ECALL_U_MODE        0x8
#define CAUSE_ECALL_S_MODE        0x9
#define CAUSE_ECALL_M_MODE        0xb
#define CAUSE_INSTRUCTION_PAGE_FAULT 0xc
#define CAUSE_LOAD_PAGE_FAULT     0xd
#define CAUSE_STORE_PAGE_FAULT    0xf

// 中断类型 (最高位为1表示中断，0表示异常)
#define CAUSE_INTERRUPT_MASK      (1UL << 63)
#define CAUSE_INTERRUPT_TIMER     (CAUSE_INTERRUPT_MASK | 5)
#define CAUSE_INTERRUPT_EXTERNAL  (CAUSE_INTERRUPT_MASK | 9)
#define CAUSE_INTERRUPT_SOFTWARE  (CAUSE_INTERRUPT_MASK | 1)

// 中断使能位
#define MIE_MTIE (1UL << 7)  // Machine timer interrupt enable
#define MIE_MEIE (1UL << 11) // Machine external interrupt enable
#define MIE_MSIE (1UL << 3)  // Machine software interrupt enable
#define SIE_STIE (1UL << 5)  // Supervisor timer interrupt enable
#define SIE_SEIE (1UL << 9)  // Supervisor external interrupt enable
#define SIE_SSIE (1UL << 1)  // Supervisor software interrupt enable

// 中断挂起位
#define MIP_MTIP (1UL << 7)  // Machine timer interrupt pending
#define MIP_MEIP (1UL << 11) // Machine external interrupt pending
#define MIP_MSIP (1UL << 3)  // Machine software interrupt pending
#define SIP_STIP (1UL << 5)  // Supervisor timer interrupt pending
#define SIP_SEIP (1UL << 9)  // Supervisor external interrupt pending
#define SIP_SSIP (1UL << 1)  // Supervisor software interrupt pending

// 中断委托位
#define MIDELEG_TIMER (1UL << 5)  // Timer interrupt delegation
#define MIDELEG_EXTERNAL (1UL << 9) // External interrupt delegation
#define MIDELEG_SOFTWARE (1UL << 1) // Software interrupt delegation

// 异常委托位
#define MEDELEG_INSTRUCTION_PAGE_FAULT (1UL << 12)
#define MEDELEG_LOAD_PAGE_FAULT (1UL << 13)
#define MEDELEG_STORE_PAGE_FAULT (1UL << 15)

// CSR寄存器读写宏
#define r_mstatus() ({ unsigned long __tmp; \
    asm volatile ("csrr %0, mstatus" : "=r"(__tmp)); __tmp; })
#define w_mstatus(x) asm volatile ("csrw mstatus, %0" : : "r"(x))

#define r_mie() ({ unsigned long __tmp; \
    asm volatile ("csrr %0, mie" : "=r"(__tmp)); __tmp; })
#define w_mie(x) asm volatile ("csrw mie, %0" : : "r"(x))

#define r_mip() ({ unsigned long __tmp; \
    asm volatile ("csrr %0, mip" : "=r"(__tmp)); __tmp; })
#define w_mip(x) asm volatile ("csrw mip, %0" : : "r"(x))

#define r_mtvec() ({ unsigned long __tmp; \
    asm volatile ("csrr %0, mtvec" : "=r"(__tmp)); __tmp; })
#define w_mtvec(x) asm volatile ("csrw mtvec, %0" : : "r"(x))

#define r_mepc() ({ unsigned long __tmp; \
    asm volatile ("csrr %0, mepc" : "=r"(__tmp)); __tmp; })
#define w_mepc(x) asm volatile ("csrw mepc, %0" : : "r"(x))

#define r_mcause() ({ unsigned long __tmp; \
    asm volatile ("csrr %0, mcause" : "=r"(__tmp)); __tmp; })

#define r_mideleg() ({ unsigned long __tmp; \
    asm volatile ("csrr %0, mideleg" : "=r"(__tmp)); __tmp; })
#define w_mideleg(x) asm volatile ("csrw mideleg, %0" : : "r"(x))

#define r_medeleg() ({ unsigned long __tmp; \
    asm volatile ("csrr %0, medeleg" : "=r"(__tmp)); __tmp; })
#define w_medeleg(x) asm volatile ("csrw medeleg, %0" : : "r"(x))

// Supervisor模式CSR
#define r_sstatus() ({ unsigned long __tmp; \
    asm volatile ("csrr %0, sstatus" : "=r"(__tmp)); __tmp; })
#define w_sstatus(x) asm volatile ("csrw sstatus, %0" : : "r"(x))

#define r_sie() ({ unsigned long __tmp; \
    asm volatile ("csrr %0, sie" : "=r"(__tmp)); __tmp; })
#define w_sie(x) asm volatile ("csrw sie, %0" : : "r"(x))

#define r_sip() ({ unsigned long __tmp; \
    asm volatile ("csrr %0, sip" : "=r"(__tmp)); __tmp; })
#define w_sip(x) asm volatile ("csrw sip, %0" : : "r"(x))

#define r_stvec() ({ unsigned long __tmp; \
    asm volatile ("csrr %0, stvec" : "=r"(__tmp)); __tmp; })
#define w_stvec(x) asm volatile ("csrw stvec, %0" : : "r"(x))

#define r_sepc() ({ unsigned long __tmp; \
    asm volatile ("csrr %0, sepc" : "=r"(__tmp)); __tmp; })
#define w_sepc(x) asm volatile ("csrw sepc, %0" : : "r"(x))

#define r_scause() ({ unsigned long __tmp; \
    asm volatile ("csrr %0, scause" : "=r"(__tmp)); __tmp; })

// stval CSR
#define r_stval() ({ unsigned long __tmp; \
    asm volatile ("csrr %0, stval" : "=r"(__tmp)); __tmp; })

// sscratch CSR
#define r_sscratch() ({ unsigned long __tmp; \
    asm volatile ("csrr %0, sscratch" : "=r"(__tmp)); __tmp; })
#define w_sscratch(x) asm volatile ("csrw sscratch, %0" : : "r"(x))

// 时间相关CSR
#define r_time() ({ unsigned long __tmp; \
    asm volatile ("csrr %0, time" : "=r"(__tmp)); __tmp; })

// 注意：timecmp寄存器在某些RISC-V实现中可能不可用
// 这里通过 SBI 的 set_timer 设置时钟（兼容常见的 v0.1 legacy 接口）
static inline void sbi_set_timer(uint64_t next)
{
    register uint64_t a0 asm("a0") = next; // RV64: 低64位在 a0
    register uint64_t a7 asm("a7") = 0;    // SBI legacy: set_timer = 0
    asm volatile ("ecall" : : "r"(a0), "r"(a7) : "memory");
}

#define r_timecmp() 0
#define w_timecmp(x) do { sbi_set_timer((uint64_t)(x)); } while(0)

// 中断控制位
#define MSTATUS_MIE (1UL << 3)  // Machine interrupt enable
#define MSTATUS_SIE (1UL << 1)  // Supervisor interrupt enable
#define SSTATUS_SIE (1UL << 1)  // Supervisor interrupt enable

// 中断向量模式
#define MTVEC_MODE_DIRECT 0
#define MTVEC_MODE_VECTORED 1

#endif
