# 工具链定义
CC = riscv64-unknown-elf-gcc
AS = riscv64-unknown-elf-as
LD = riscv64-unknown-elf-ld
OBJDUMP = riscv64-unknown-elf-objdump

# 编译选项
CFLAGS = -Wall -O0 -mcmodel=medany -Ikernel -Iinclude -Iuser
ASFLAGS = 
LDFLAGS = -T kernel/kernel.ld -nostdlib

# 目标文件
OBJS = kernel/entry.o kernel/main.o kernel/uart.o kernel/console.o kernel/printf.o kernel/kalloc.o kernel/vm.o kernel/trapvec.o kernel/trap.o kernel/scheduler.o kernel/swtch.o kernel/performance.o kernel/syscall.o kernel/sysproc.o kernel/sysfile.o kernel/user_tests.o kernel/fs.o kernel/bio.o kernel/file.o kernel/log.o
# 新增内存管理相关目标
kernel/kalloc.o: kernel/kalloc.c | $(INCLUDE_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

kernel/vm.o: kernel/vm.c | $(INCLUDE_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

# 包含目录
INCLUDE_DIR = include

# 默认目标
all: kernel.elf

# 创建包含目录（如果不存在）
$(INCLUDE_DIR):
	mkdir -p $(INCLUDE_DIR)

# 编译规则 - 每个目标文件一个规则
kernel/entry.o: kernel/entry.S
	$(AS) $(ASFLAGS) -c $< -o $@

kernel/main.o: kernel/main.c | $(INCLUDE_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

kernel/uart.o: kernel/uart.c | $(INCLUDE_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

kernel/console.o: kernel/console.c | $(INCLUDE_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

kernel/printf.o: kernel/printf.c | $(INCLUDE_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

kernel/trapvec.o: kernel/trapvec.S
	$(AS) $(ASFLAGS) -c $< -o $@

kernel/swtch.o: kernel/swtch.S
	$(AS) $(ASFLAGS) -c $< -o $@

kernel/trap.o: kernel/trap.c | $(INCLUDE_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

kernel/scheduler.o: kernel/scheduler.c | $(INCLUDE_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

kernel/performance.o: kernel/performance.c | $(INCLUDE_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

kernel/syscall.o: kernel/syscall.c | $(INCLUDE_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

kernel/sysproc.o: kernel/sysproc.c | $(INCLUDE_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

kernel/sysfile.o: kernel/sysfile.c | $(INCLUDE_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

kernel/user_tests.o: kernel/user_tests.c | $(INCLUDE_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

kernel/fs.o: kernel/fs.c | $(INCLUDE_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

kernel/bio.o: kernel/bio.c | $(INCLUDE_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

kernel/file.o: kernel/file.c | $(INCLUDE_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

kernel/log.o: kernel/log.c | $(INCLUDE_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

# 链接
kernel.elf: $(OBJS)
	$(LD) $(LDFLAGS) $(OBJS) -o $@

# 生成并运行
qemu: kernel.elf
	qemu-system-riscv64 \
      -machine virt \
      -m 128M \
      -nographic \
      -kernel kernel.elf

# 生成并运行并调试
qemu-gdb: kernel.elf
	qemu-system-riscv64 \
      -machine virt \
      -m 128M \
      -nographic \
      -kernel kernel.elf \
      -s -S
# 清理
clean:
	rm -f $(OBJS) kernel.elf

.PHONY: all clean
