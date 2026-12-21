/**
 * @file logger.h
 * @brief Многоуровневый логгер сервера с UTC-метками (мс), тиком и ротацией по размеру.
 */

#ifndef IRONCORE_LOGGER_H
#define IRONCORE_LOGGER_H

#include <stdint.h>

typedef enum {
    LOG_DEBUG     = 0,
    LOG_INFO      = 1,
    LOG_COMBAT    = 2,
    LOG_ANTICHEAT = 3,
    LOG_WARN      = 4,
    LOG_ERROR     = 5
} LogLevel;

void logger_configure(const char *min_level_str, uint32_t max_file_size_mb, uint32_t max_backup_files);
void logger_init(const char *filepath);
void logger_log_tick(LogLevel level, uint32_t tick, const char *fmt, ...);
void logger_close(void);

#define logger_log(level, ...) logger_log_tick((level), 0u, __VA_ARGS__)

#endif // IRONCORE_LOGGER_H
