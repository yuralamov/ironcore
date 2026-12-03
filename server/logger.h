#ifndef IRONCORE_LOGGER_H
#define IRONCORE_LOGGER_H

#include <stdbool.h>

typedef enum {
    LOG_INFO = 0,
    LOG_WARN,
    LOG_ANTICHEAT,
    LOG_COMBAT,
    LOG_ERROR
} LogLevel;

bool logger_init(const char *filepath);
void logger_log(LogLevel level, const char *fmt, ...);
void logger_close(void);

#endif // IRONCORE_LOGGER_H
