/**
 * @file environment.h
 * @brief Динамическая атмосфера мира: цикл времени суток (утро/день/вечер/ночь),
 * погода (ясно/дождь/снег/туман), вектор ветра и размокание грунта.
 */

#ifndef IRONCORE_ENVIRONMENT_H
#define IRONCORE_ENVIRONMENT_H

#include <stdint.h>
#include <stdbool.h>
#include <time.h>
#include "fixed_math.h"

/** @brief Фазы суток */
typedef enum {
    TIME_MORNING = 1, // Утро (рассветная дымка — оптика 75%)
    TIME_DAY     = 2, // День (полная видимость 100%)
    TIME_EVENING = 3, // Вечер (сумерки — оптика 70%)
    TIME_NIGHT   = 4  // Ночь (темнота — оптика 25%, но тепловизор 95%)
} TimeOfDay;

/** @brief Метеорологические условия */
typedef enum {
    WEATHER_CLEAR = 1, // Ясно
    WEATHER_RAIN  = 2, // Дождь (размокание грунта, ухудшение обзора)
    WEATHER_SNOW  = 3, // Снег (повышение влажности/снежного покрова)
    WEATHER_FOG   = 4  // Густой туман (резкое падение дальности обзора)
} WeatherType;

/** @brief Состояние атмосферы игровой сессии */
typedef struct {
    uint32_t world_time_sec;    // Игровое время в секундах (0..86399)
    uint8_t time_of_day;        // TimeOfDay
    uint8_t weather;            // WeatherType
    int32_t wind_dir_yaw;       // Направление ветра (0..65535)
    uint16_t wind_speed_mm_s;   // Скорость ветра (мм/с)
    uint8_t ground_wetness_pct; // Влажность/размокание грунта (0..100%)
} WorldEnvironment;

/** @brief Инициализация стартовой атмосферы (реальное время UTC, ясная погода) */
static inline void env_init_default(WorldEnvironment *env) {
    env->world_time_sec = (uint32_t)(time(NULL) % 86400);
    uint32_t hour = env->world_time_sec / 3600;
    if (hour >= 5 && hour < 9)       env->time_of_day = TIME_MORNING;
    else if (hour >= 9 && hour < 18) env->time_of_day = TIME_DAY;
    else if (hour >= 18 && hour < 22) env->time_of_day = TIME_EVENING;
    else                             env->time_of_day = TIME_NIGHT;

    env->weather = WEATHER_CLEAR;
    env->wind_dir_yaw = deg_to_angle(45);
    env->wind_speed_mm_s = 3000;
    env->ground_wetness_pct = 10;
}

/** @brief Серверное обновление времени суток, погоды и влажности почвы */
static inline void env_update_server(WorldEnvironment *env, uint32_t dt_ms, uint32_t *rng_seed) {
    static uint32_t accum_ms = 0;
    accum_ms += dt_ms;
    if (accum_ms < 1000) return;
    uint32_t real_sec = accum_ms / 1000;
    accum_ms %= 1000;

    // Ускорение хода времени x30 (игровые сутки проходят за 48 реальных минут)
    env->world_time_sec = (uint32_t)(time(NULL) % 86400);
    uint32_t hour = env->world_time_sec / 3600;

    if (hour >= 5 && hour < 9)       env->time_of_day = TIME_MORNING;
    else if (hour >= 9 && hour < 18) env->time_of_day = TIME_DAY;
    else if (hour >= 18 && hour < 22) env->time_of_day = TIME_EVENING;
    else                             env->time_of_day = TIME_NIGHT;

    // Динамика влажности грунта
    if (env->weather == WEATHER_RAIN || env->weather == WEATHER_SNOW) {
        if (env->ground_wetness_pct < 100) env->ground_wetness_pct++;
    } else {
        if (env->ground_wetness_pct > 5) env->ground_wetness_pct--;
    }

    // Периодическая смена погоды и ветра раз в ~3 реальные минуты
    static uint32_t weather_timer = 0;
    weather_timer += real_sec;
    if (weather_timer >= 180) {
        weather_timer = 0;
        uint32_t r = xorshift32(rng_seed) % 100;
        if (r < 45)      env->weather = WEATHER_CLEAR;
        else if (r < 70) env->weather = WEATHER_RAIN;
        else if (r < 85) env->weather = WEATHER_FOG;
        else             env->weather = WEATHER_SNOW;

        env->wind_dir_yaw = angle_norm(env->wind_dir_yaw + (int32_t)(xorshift32(rng_seed) % 16000) - 8000);
        env->wind_speed_mm_s = (uint16_t)(1000 + (xorshift32(rng_seed) % 11000));
    }
}

/** @brief Множитель дальности обнаружения (%) с учетом времени суток, погоды и тепловизора */
static inline uint32_t env_get_vision_multiplier_pct(const WorldEnvironment *env, bool has_thermal) {
    uint32_t time_mult = 100;
    if (env->time_of_day == TIME_MORNING)      time_mult = has_thermal ? 100 : 75;
    else if (env->time_of_day == TIME_EVENING) time_mult = has_thermal ? 100 : 70;
    else if (env->time_of_day == TIME_NIGHT)   time_mult = has_thermal ? 95  : 25;

    uint32_t weather_mult = 100;
    if (env->weather == WEATHER_RAIN)      weather_mult = has_thermal ? 85 : 65;
    else if (env->weather == WEATHER_SNOW) weather_mult = has_thermal ? 80 : 60;
    else if (env->weather == WEATHER_FOG)  weather_mult = has_thermal ? 65 : 30;

    return (time_mult * weather_mult) / 100;
}

#endif // IRONCORE_ENVIRONMENT_H
