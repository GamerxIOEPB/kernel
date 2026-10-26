#ifndef KERNEL_LOG_H
#define KERNEL_LOG_H

#include <kernel/compiler.h>

enum log_level {
    LOG_LEVEL_DEBUG,
    LOG_LEVEL_INFO,
    LOG_LEVEL_WARN,
    LOG_LEVEL_ERROR,
    LOG_LEVEL_FATAL,
};

void log_write(enum log_level level, const char *format, ...)
    KERNEL_PRINTF(2, 3);

#define pr_debug(...) log_write(LOG_LEVEL_DEBUG, __VA_ARGS__)
#define pr_info(...)  log_write(LOG_LEVEL_INFO, __VA_ARGS__)
#define pr_warn(...)  log_write(LOG_LEVEL_WARN, __VA_ARGS__)
#define pr_error(...) log_write(LOG_LEVEL_ERROR, __VA_ARGS__)
#define pr_fatal(...) log_write(LOG_LEVEL_FATAL, __VA_ARGS__)

#endif /* KERNEL_LOG_H */
