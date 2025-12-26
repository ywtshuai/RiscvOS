#ifndef LOG_H
#define LOG_H

#include <stdint.h>
#include "fs.h"   // for struct buf, superblock, spinlock

// 简化版写前日志（WAL）接口，仿照 xv6

void initlog(int dev);
void begin_op(void);
void end_op(void);
void log_write(struct buf *b);
void recover_from_log(void);

#endif // LOG_H


