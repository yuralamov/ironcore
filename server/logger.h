/**
 * @file logger.h
 * @brief Структурированный многоуровневый логгер событий сервера (файл + консоль).
 */

#ifndef IRONCORE_LOGGER_H
#define IRONCORE_LOGGER_H

#include <stdbool.h>

/** @brief Уровни важности журнальных сообщений */
typedef enum {
    LOG_INFO = 0,     // Штатные события сервера, входы/выходы игроков, награды
    LOG_COMBAT,       // Попадания, рикошеты, тараны, уничтожение техники
    LOG_ANTICHEAT,    // Подозрительные телепорты, спидхаки, проезд сквозь стены
    LOG_ERROR         // Ошибки БД, сети или загрузки справочников
} LogLevel;

bool logger_init(const char *filepath);
void logger_log(LogLevel level, const char *fmt, ...);
void logger_close(void);

#endif // IRONCORE_LOGGER_H
