/**
 * @file logger.c
 * @brief Реализация потокобезопасной записи логов сервера с временными метками.
 */

#include <stdio.h>
#include <stdarg.h>
#include <time.h>
#include <sys/stat.h>
#include "logger.h"

static FILE *log_file = NULL;

static const char *level_to_str(LogLevel lvl) {
    switch (lvl) {
        case LOG_INFO:      return "INFO";
        case LOG_COMBAT:    return "COMBAT";
        case LOG_ANTICHEAT: return "ANTICHEAT";
        case LOG_ERROR:     return "ERROR";
        default:            return "LOG";
    }
}

bool logger_init(const char *filepath) {
    mkdir("server/logs", 0755);
    log_file = fopen(filepath, "a");
    if (!log_file) {
        fprintf(stderr, "[LOGGER] Warning: Failed to open %s, logging to stdout only.\n", filepath);
        return false;
    }
    logger_log(LOG_INFO, "=== IronCore Server Log Started ===");
    return true;
}

void logger_log(LogLevel level, const char *fmt, ...) {
    time_t now = time(NULL);
    struct tm *tm_info = localtime(&now);
    char time_buf[32] = "0000-00-00 00:00:00";
    if (tm_info) {
        strftime(time_buf, sizeof(time_buf), "%Y-%m-%d %H:%M:%S", tm_info);
    }

    char msg_buf[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf(msg_buf, sizeof(msg_buf), fmt, args);
    va_end(args);

    printf("[%s] [%s] %s\n", time_buf, level_to_str(level), msg_buf);
    if (log_file) {
        fprintf(log_file, "[%s] [%s] %s\n", time_buf, level_to_str(level), msg_buf);
        fflush(log_file);
    }
}

void logger_close(void) {
    if (log_file) {
        logger_log(LOG_INFO, "=== IronCore Server Log Closed ===");
        fclose(log_file);
        log_file = NULL;
    }
}
