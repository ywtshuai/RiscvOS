#ifndef SYSCALL_KERN_TEST_H
#define SYSCALL_KERN_TEST_H

// 仅用于内核态测试的“伪用户态”接口，不走 copyin/copyout

int k_open(const char *path, int flags);
int k_close(int fd);
int k_read(int fd, char *buf, int count);
int k_write(int fd, const char *buf, int count);

#endif


