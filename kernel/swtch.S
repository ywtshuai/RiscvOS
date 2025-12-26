# 上下文切换汇编代码
# swtch(old_context, new_context)
# 保存当前上下文到old_context，然后从new_context恢复

.section .text
.global swtch

swtch:
    # a0 = old context (struct context *)
    # a1 = new context (struct context *)
    
    # 保存当前上下文到old context
    sd ra, 0(a0)    # 保存返回地址 (offset 0)
    sd sp, 8(a0)    # 保存栈指针 (offset 8)
    sd s0, 16(a0)   # 保存s0 (offset 16)
    sd s1, 24(a0)   # 保存s1 (offset 24)
    sd s2, 32(a0)   # 保存s2 (offset 32)
    sd s3, 40(a0)   # 保存s3 (offset 40)
    sd s4, 48(a0)   # 保存s4 (offset 48)
    sd s5, 56(a0)   # 保存s5 (offset 56)
    sd s6, 64(a0)   # 保存s6 (offset 64)
    sd s7, 72(a0)   # 保存s7 (offset 72)
    sd s8, 80(a0)   # 保存s8 (offset 80)
    sd s9, 88(a0)   # 保存s9 (offset 88)
    sd s10, 96(a0)  # 保存s10 (offset 96)
    sd s11, 104(a0) # 保存s11 (offset 104)
    
    # 从new context恢复
    ld ra, 0(a1)    # 恢复返回地址
    ld sp, 8(a1)    # 恢复栈指针
    ld s0, 16(a1)   # 恢复s0
    ld s1, 24(a1)   # 恢复s1
    ld s2, 32(a1)   # 恢复s2
    ld s3, 40(a1)   # 恢复s3
    ld s4, 48(a1)   # 恢复s4
    ld s5, 56(a1)   # 恢复s5
    ld s6, 64(a1)   # 恢复s6
    ld s7, 72(a1)   # 恢复s7
    ld s8, 80(a1)   # 恢复s8
    ld s9, 88(a1)   # 恢复s9
    ld s10, 96(a1)  # 恢复s10
    ld s11, 104(a1) # 恢复s11
    
    ret             # 返回到新上下文的ra地址

