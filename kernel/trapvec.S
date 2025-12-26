# 机器模式中断向量表
.section .text
.global timervec
.global kernelvec

# 机器模式时钟中断向量
# 这个函数在M模式处理时钟中断，然后委托给S模式
timervec:
    # 保存临时寄存器
    csrrw a0, mscratch, a0
    sd a1, 0(a0)
    sd a2, 8(a0)
    sd a3, 16(a0)
    
    # 清除时钟中断挂起位
    li a1, 0x80  # MIP_MTIP = 1UL << 7
    csrrc zero, mip, a1
    
    # 设置下次时钟中断 (1秒后)
    li a1, 1000000  # 假设时钟频率为1MHz
    csrr a2, time
    add a2, a2, a1
    # 注意：timecmp寄存器在某些RISC-V实现中可能不可用
    # 这里使用SBI调用来设置时钟
    
    # 设置S模式时钟中断挂起位
    li a1, 0x20  # SIP_STIP = 1UL << 5
    csrs sip, a1
    
    # 恢复寄存器
    ld a3, 16(a0)
    ld a2, 8(a0)
    ld a1, 0(a0)
    csrrw a0, mscratch, a0
    
    mret

# 内核态中断向量 (S模式)
kernelvec:
    # 保存所有通用寄存器到当前陷阱帧
    # 通过交换 t0 与 sscratch 获取陷阱帧地址，同时保存原 t0
    csrrw t0, sscratch, t0
    
    sd ra, 0(t0)
    sd sp, 8(t0)
    sd gp, 16(t0)
    sd tp, 24(t0)
    
    # 暂存 t1/t2，之后可作为临时寄存器使用
    sd t1, 40(t0)
    sd t2, 48(t0)
    sd s0, 56(t0)
    sd s1, 64(t0)
    sd a0, 72(t0)
    sd a1, 80(t0)
    sd a2, 88(t0)
    sd a3, 96(t0)
    sd a4, 104(t0)
    sd a5, 112(t0)
    sd a6, 120(t0)
    sd a7, 128(t0)
    sd s2, 136(t0)
    sd s3, 144(t0)
    sd s4, 152(t0)
    sd s5, 160(t0)
    sd s6, 168(t0)
    sd s7, 176(t0)
    sd s8, 184(t0)
    sd s9, 192(t0)
    sd s10, 200(t0)
    sd s11, 208(t0)
    sd t3, 216(t0)
    sd t4, 224(t0)
    sd t5, 232(t0)
    sd t6, 240(t0)
    
    # 保存原始 t0 值
    csrr t1, sscratch
    sd t1, 32(t0)
    csrw sscratch, t0
    
    # 保存CSR寄存器
    csrr t1, sepc
    sd t1, 248(t0)    # epc
    csrr t1, scause
    sd t1, 256(t0)    # cause
    csrr t1, stval
    sd t1, 264(t0)    # tval
    
    # 设置全局陷阱帧指针
    la t1, current_trapframe
    sd t0, 0(t1)
    
    # 调用C语言中断处理函数
    mv a0, t0
    call kerneltrap
    
    # 使用 sscratch 中的地址恢复陷阱帧指针
    csrr t0, sscratch
    
    # 恢复通用寄存器（最后再恢复 t0，避免提前破坏基址）
    ld t6, 240(t0)
    ld t5, 232(t0)
    ld t4, 224(t0)
    ld t3, 216(t0)
    ld s11, 208(t0)
    ld s10, 200(t0)
    ld s9, 192(t0)
    ld s8, 184(t0)
    ld s7, 176(t0)
    ld s6, 168(t0)
    ld s5, 160(t0)
    ld s4, 152(t0)
    ld s3, 144(t0)
    ld s2, 136(t0)
    ld a7, 128(t0)
    ld a6, 120(t0)
    ld a5, 112(t0)
    ld a4, 104(t0)
    ld a3, 96(t0)
    ld a2, 88(t0)
    ld a1, 80(t0)
    ld a0, 72(t0)
    ld s1, 64(t0)
    ld s0, 56(t0)
    ld t2, 48(t0)
    ld t1, 40(t0)
    ld sp, 8(t0)
    ld gp, 16(t0)
    ld tp, 24(t0)
    ld ra, 0(t0)
    ld t0, 32(t0)
    
    sret

# 用户态中断向量 (U模式)
usertrapvec:
    # 用户态中断处理
    # 这里可以添加用户态中断处理逻辑
    # 目前简单返回
    sret
