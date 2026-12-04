#ifndef IRONCORE_ENVIRONMENT_H
#define IRONCORE_ENVIRONMENT_H

#include <stdint.h>
#include <stdbool.h>
#include "fixed_math.h"

typedef enum {
    TIME_MORNING = 1, // Утро (сумерки, рассвет — видимость 75%)
    TIME_DAY     = 2, // День (полная видимость 100%)
    TIME_EVENING = 3, // Вечер (закат, длинные тени — видимость 70%)
    TIME_NIGHT   = 4  // Ночь (темнота — обычная оптика 25%, но тепловизор 95%)
} TimeOfDay;

typedef enum {
    WEATHER_CLEAR = 1, // Ясно
    WEATHER_RAIN  = 2, // Дождь (размокает грунт, падает оптика)
    WEATHER_SNOW  = 3, // Снег (затрудняет ход, ухудшает обзор)
    WEATHER_FOG   = 4  // Густой туман (резко режет оптику и частично ИК-канал)
} WeatherType;

typedef struct {
    uint32_t world_time_sec;   // Игровое время в секундах (0..86399, 24-часовой цикл)
    uint8_t time_of_day;       // TimeOfDay
    uint8_t weather;           // WeatherType
    int32_t wind_dir_yaw;      // Направление ветра (угловые единицы 0..65535)
    uint16_t wind_speed_mm_s;  // Скорость ветра (мм/с, например 5000 = 5 м/с)
    uint8_t ground_wetness_pct;// Влажность/размокание грунта (0..100%)
} WorldEnvironment;

static inline void env_init_default(WorldEnvironment *env) {
    env->world_time_sec = 10 * 3600; // Старт в 10:00 утра
    env->time_of_day = TIME_DAY;
    env->weather = WEATHER_CLEAR;
    env->wind_dir_yaw = deg_to_angle(45);
    env->wind_speed_mm_s = 3000; // легкий ветер 3 м/с
    env->ground_wetness_pct = 10;
}

// Обновление времени суток и динамической погоды на сервере (1 игровая минута = 2 реальные секунды -> сутки за 48 мин)
static inline void env_update_server(WorldEnvironment *env, uint32_t dt_ms, uint32_t *rng_seed) {
    static uint32_t accum_ms = 0;
    accum_ms += dt_ms;
    if (accum_ms < 1000) return;
    uint32_t real_sec = accum_ms / 1000;
    accum_ms %= 1000;

    // Ускорение времени x30 (за 1 реальную секунду проходит 30 игровых секунд)
    env->world_time_sec = (env->world_time_sec + real_sec * 30) % 86400;
    uint32_t hour = env->world_time_sec / 3600;

    if (hour >= 5 && hour < 9)       env->time_of_day = TIME_MORNING;
    else if (hour >= 9 && hour < 18) env->time_of_day = TIME_DAY;
    else if (hour >= 18 && hour < 22) env->time_of_day = TIME_EVENING;
    else                             env->time_of_day = TIME_NIGHT;

    // Плавное изменение влажности грунта от погоды
    if (env->weather == WEATHER_RAIN || env->weather == WEATHER_SNOW) {
        if (env->ground_wetness_pct < 100) env->ground_wetness_pct++;
    } else {
        if (env->ground_wetness_pct > 5) env->ground_wetness_pct--;
    }

    // Раз в ~3 реальные минуты возможна смена погоды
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
        env->wind_speed_mm_s = (uint16_t)(1000 + (xorshift32(rng_seed) % 11000)); // 1..12 м/с
    }
}

// Множитель дальности обнаружения в процентах (учитывает время суток, погоду и наличие тепловизора)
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
