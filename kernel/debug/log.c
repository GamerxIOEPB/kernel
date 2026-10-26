#include <stdarg.h>
#include <stddef.h>

#include <kernel/log.h>
#include <kernel/printf.h>
#include <kernel/serial.h>

static const char *log_level_name(enum log_level level)
{
    switch (level) {
    case LOG_LEVEL_DEBUG:
        return "DEBUG";
    case LOG_LEVEL_INFO:
        return "INFO";
    case LOG_LEVEL_WARN:
        return "WARN";
    case LOG_LEVEL_ERROR:
        return "ERROR";
    case LOG_LEVEL_FATAL:
        return "FATAL";
    default:
        return "UNKNOWN";
    }
}

void log_write(enum log_level level, const char *format, ...)
{
    char buffer[1024];
    int prefix_length = ksnprintf(buffer, sizeof(buffer), "[%s] ", log_level_name(level));
    size_t used = 0;

    if (prefix_length > 0) {
        used = (size_t)prefix_length;
        if (used >= sizeof(buffer)) {
            used = sizeof(buffer) - 1;
        }
    }

    va_list arguments;
    va_start(arguments, format);
    int message_length = kvsnprintf(buffer + used, sizeof(buffer) - used, format, arguments);
    va_end(arguments);

    if (message_length > 0) {
        size_t available = sizeof(buffer) - used;
        size_t copied = (size_t)message_length;
        if (available != 0 && copied >= available) {
            copied = available - 1;
        }
        used += copied;
    }

    if (used + 1 < sizeof(buffer)) {
        if (used == 0 || buffer[used - 1] != '\n') {
            buffer[used++] = '\n';
            buffer[used] = '\0';
        }
    }

    serial_write_len(buffer, used);
}
