/* 内存布局定义 */
SECTIONS {
   /* 确定起始地址，是内核的默认加载地址 */
    . = 0x80200000;
    
    /* 代码段 */
    .text : {
        *(.text) /* 包含的所有文件的代码段 */
        . = ALIGN(16);
        etext = .;
        PROVIDE(etext = .);
    }
    
    /* 只读数据段 */
    .rodata : {
        *(.rodata)
    }
    
    /* 数据段 */
    .data : {
        *(.data)
    }
    

    .bss : {
        _bss_start = .;
        *(.bss)
        _bss_end = .;
    }

    /* 定义内核映像结尾符号 end，供C代码引用 */
    . = ALIGN(16);
    end = .;
    PROVIDE(end = .);
}
