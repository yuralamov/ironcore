/**
 * @file logger.c
 * @brief Реализация логгера: уровни DEBUG..ERROR, ротация server.log.1..N и редкий fflush.
 */

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <time.h>
#include "logger.h"

static FILE *g_log_fp = NULL;
static char g_log_path[320] = "./var/log/server.log";
static LogLevel g_min_level = LOG_INFO;
static uint64_t g_max_bytes = 5ull * 1024ull * 1024ull;
static uint32_t g_max_backups = 5u;
static uint64_t g_current_bytes = 0u;
static time_t g_last_flush_sec = 0;

static LogLevel parse_log_level(const char *s) {
    if (!s || !s[0]) return LOG_INFO;
    if (strcmp(s, "DEBUG") == 0)     return LOG_DEBUG;
    if (strcmp(s, "INFO") == 0)      return LOG_INFO;
    if (strcmp(s, "COMBAT") == 0)    return LOG_COMBAT;
    if (strcmp(s, "ANTICHEAT") == 0) return LOG_ANTICHEAT;
    if (strcmp(s, "WARN") == 0)      return LOG_WARN;
    if (strcmp(s, "ERROR") == 0)     return LOG_ERROR;
    return LOG_INFO;
}

static const char *level_name(LogLevel lv) {
    switch (lv) {
        case LOG_DEBUG:     return "DEBUG";
        case LOG_INFO:      return "INFO";
        case LOG_COMBAT:    return "COMBAT";
        case LOG_ANTICHEAT: return "ANTICHEAT";
        case LOG_WARN:      return "WARN";
        case LOG_ERROR:     return "ERROR";
    }
    return "INFO";
}

static void logger_rotate(void) {
    if (g_log_fp) {
        fflush(g_log_fp);
        fclose(g_log_fp);
        g_log_fp = NULL;
    }

    if (g_max_backups > 0u) {
        char src[352];
        char dst[352];

        snprintf(dst, sizeof(dst), "%s.%u", g_log_path, g_max_backups);
        remove(dst);

        for (uint32_t i = g_max_backups; i > 1u; i--) {
            snprintf(src, sizeof(src), "%s.%u", g_log_path, i - 1u);
            snprintf(dst, sizeof(dst), "%s.%u", g_log_path, i);
            rename(src, dst);
        }

        snprintf(dst, sizeof(dst), "%s.1", g_log_path);
        rename(g_log_path, dst);
    } else {
        remove(g_log_path);
    }

    g_log_fp = fopen(g_log_path, "a");
    g_current_bytes = 0u;
}

void logger_configure(const char *min_level_str, uint32_t max_file_size_mb, uint32_t max_backup_files) {
    g_min_level = parse_log_level(min_level_str);
    g_max_bytes = (max_file_size_mb > 0u)
                  ? ((uint64_t)max_file_size_mb * 1024ull * 1024ull)
                  : (5ull * 1024ull * 1024ull);
    g_max_backups = (max_backup_files <= 99u) ? max_backup_files : 99u;
}

void logger_init(const char *filepath) {
    if (g_log_fp) {
        fclose(g_log_fp);
        g_log_fp = NULL;
    }
    if (filepath && filepath[0]) {
        snprintf(g_log_path, sizeof(g_log_path), "%s", filepath);
    }
    g_log_fp = fopen(g_log_path, "a");
    if (g_log_fp) {
        long pos = ftell(g_log_fp);
        g_current_bytes = (pos > 0) ? (uint64_t)pos : 0u;
    }
    logger_log(LOG_INFO, "=== IronCore Server Log Started (min_level=%s) ===", level_name(g_min_level));
}

void logger_log_tick(LogLevel level, uint32_t tick, const char *fmt, ...) {
    if (level < g_min_level) return;

    struct timespec ts = {0};
    clock_gettime(CLOCK_REALTIME, &ts);
    struct tm utc_tm = {0};
    gmtime_r(&ts.tv_sec, &utc_tm);

    char tbuf[32];
    strftime(tbuf, sizeof(tbuf), "%Y-%m-%d %H:%M:%S", &utc_tm);
    long ms = ts.tv_nsec / 1000000L;

    char msg[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(msg, sizeof(msg), fmt, args);
    va_end(args);

    FILE *out = (level >= LOG_WARN) ? stderr : stdout;
    fprintf(out, "[%s.%03ld] [%s] [T:%u] %s\n", tbuf, ms, level_name(level), tick, msg);

    if (g_log_fp) {
        if (g_max_bytes > 0u && g_current_bytes >= g_max_bytes) {
            logger_rotate();
        }
        if (g_log_fp) {
            int written = fprintf(g_log_fp, "[%s.%03ld] [%s] [T:%u] %s\n",
                                  tbuf, ms, level_name(level), tick, msg);
            if (written > 0) g_current_bytes += (uint64_t)written;

            if (level >= LOG_ANTICHEAT || ts.tv_sec != g_last_flush_sec) {
                fflush(g_log_fp);
                g_last_flush_sec = ts.tv_sec;
            }
        }
    }
}

void logger_close(void) {
    logger_log(LOG_INFO, "=== IronCore Server Log Closed ===");
    if (g_log_fp) {
        fflush(g_log_fp);
        fclose(g_log_fp);
        g_log_fp = NULL;
    }
}
