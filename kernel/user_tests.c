#include "user_tests.h"
#include "printf.h"
#include "syscall_kern_test.h"
#include "scheduler.h"
#include "../user/syscall.h"

#define printf my_printf

#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR   2

static size_t ustrlen(const char *s)
{
    size_t n = 0;
    if (!s) {
        return 0;
    }
    while (s[n]) {
        n++;
    }
    return n;
}

// ==================== 测试函数 ====================


static void test_basic_syscalls(void)
{
    printf("[SYSCALL TEST] Testing basic system calls (user API)...\n");

    // 使用用户态syscall桩接口
    int pid = getpid();
    printf("Current PID: %d\n", pid);

    int child_pid = fork();
    if (child_pid == 0) {
        printf("Child process: PID=%d\n", getpid());
        exit(42);
    } else if (child_pid > 0) {
        int status = 0;
        int waited = wait(&status);
        printf("Waited child PID: %d, status=%d\n", waited, status);
    } else {
        printf("Fork failed!\n");
    }
}

static void test_parameter_passing(void)
{
    printf("[SYSCALL TEST] Testing parameter passing (user API)...\n");

    char buffer[] = "Hello, World!";
    int fd = open("/dev/console", O_RDWR);

    if (fd >= 0) {
        int bytes_written = write(fd, buffer, (int)ustrlen(buffer));
        printf("Wrote %d bytes\n", bytes_written);
        close(fd);
    } else {
        printf("open /dev/console failed: %d\n", fd);
    }

    write(-1, buffer, 10);       // invalid fd
    write(fd, (void *)0, 10);    // null pointer
    write(fd, buffer, -1);       // negative length
}

static void test_security(void)
{
    printf("[SYSCALL TEST] Testing security corner cases (user API)...\n");

    char *invalid_ptr = (char *)0x1000000;
    int result = write(1, invalid_ptr, 10);
    printf("Invalid pointer write result: %d\n", result);

    char small_buf[4];
    result = read(0, small_buf, 1000);
    printf("Oversized read into small buffer result: %d\n", result);
}

// ==================== 新的“内核态执行版”测试函数：名字加 1 ====================

static void test_basic_syscalls1(void)
{
    printf("[SYSCALL TEST] Testing basic system calls (kernel-mode test)...\n");

    int cur_pid = current_proc_ptr ? current_proc_ptr->pid : -1;
    printf("Current PID: %d\n", cur_pid);

    int child_pid = fork();
    if (child_pid == 0) {
        int mypid = current_proc_ptr ? current_proc_ptr->pid : -1;
        printf("Child process: PID=%d\n", mypid);
        exit(42);
    } else if (child_pid > 0) {
        int status = 0;
        int waited = wait(&status);
        printf("Waited child PID: %d, status=%d\n", waited, status);
    } else {
        printf("Fork failed!\n");
    }
}

static void test_parameter_passing1(void)
{
    printf("[SYSCALL TEST] Testing parameter passing (kernel-mode test)...\n");

    char buffer[] = "Hello, World!";
    int fd = k_open("/dev/console", O_RDWR);

    if (fd >= 0) {
        int bytes_written = k_write(fd, buffer, (int)ustrlen(buffer));
        printf("Wrote %d bytes\n", bytes_written);
        k_close(fd);
    } else {
        printf("open /dev/console failed: %d\n", fd);
    }

    k_write(-1, buffer, 10);       // invalid fd
    k_write(fd, (void *)0, 10);    // null pointer
    k_write(fd, buffer, -1);       // negative length
}

static void test_security1(void)
{
    printf("[SYSCALL TEST] Testing security corner cases (kernel-mode test)...\n");

    char *invalid_ptr = (char *)0x1000000;
    int result = k_write(1, invalid_ptr, 10);
    printf("Invalid pointer write result: %d\n", result);

    char small_buf[4];
    result = k_read(0, small_buf, 1000);
    printf("Oversized read into small buffer result: %d\n", result);
}

void run_syscall_tests(void)
{
    printf("=== Running user-level syscall tests (kernel harness) ===\n");
    // 目前在内核态，只执行带“1”的版本，避免走真正的copyin/copyout路径
    test_parameter_passing1();
    test_security1();
    test_basic_syscalls1();
    printf("=== Syscall tests completed ===\n");
}

