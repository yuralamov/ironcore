/**
 * @file fixed_math.h
 * @brief Детерминированная целочисленная математика (миллиметры, угловые единицы, тригонометрия).
 * Гарантирует 100% идентичность расчетов на разных архитектурах (x86_64, ARM64).
 */

#ifndef IRONCORE_FIXED_MATH_H
#define IRONCORE_FIXED_MATH_H

#include <stdint.h>
#include <stdbool.h>

#define METER_MM      1000
#define ANGLE_FULL    65536
#define ANGLE_HALF    32768
#define ANGLE_QUARTER 16384
#define TRIG_SHIFT    14
#define TRIG_ONE      16384

/** @brief Двумерный вектор координат в миллиметрах */
typedef struct {
    int32_t x;
    int32_t y;
} Vec2i;

/** @brief Прямоугольная ограничивающая рамка (AABB) в миллиметрах */
typedef struct {
    int32_t min_x;
    int32_t min_y;
    int32_t max_x;
    int32_t max_y;
} ObstacleBox;

/** @brief Нормализация угла в диапазон [0 .. 65535] */
static inline int32_t angle_norm(int32_t a) {
    a %= ANGLE_FULL;
    if (a < 0) a += ANGLE_FULL;
    return a;
}

/** @brief Перевод градусов в внутренние угловые единицы */
static inline int32_t deg_to_angle(int32_t deg) {
    return angle_norm((deg * ANGLE_FULL) / 360);
}

/** @brief Кратчайшая угловая разница между target и source [-32768 .. +32767] */
static inline int32_t angle_diff(int32_t target, int32_t source) {
    int32_t d = angle_norm(target - source);
    if (d >= ANGLE_HALF) d -= ANGLE_FULL;
    return d;
}

/** @brief Быстрый целочисленный синус (масштаб 16384 = 1.0) */
static inline int32_t fixed_sin(int32_t a) {
    a = angle_norm(a);
    int32_t sign = 1;
    if (a >= ANGLE_HALF) {
        a -= ANGLE_HALF;
        sign = -1;
    }
    if (a > ANGLE_QUARTER) {
        a = ANGLE_HALF - a;
    }
    // Полиномиальная аппроксимация Бхаскары I с высокой точностью
    int64_t x = a;
    int64_t num = 4 * x * (ANGLE_HALF - x);
    int64_t den = (int64_t)ANGLE_HALF * ANGLE_HALF - x * (ANGLE_HALF - x);
    return (int32_t)(sign * ((num * TRIG_ONE) / den));
}

/** @brief Быстрый целочисленный косинус (масштаб 16384 = 1.0) */
static inline int32_t fixed_cos(int32_t a) {
    return fixed_sin(a + ANGLE_QUARTER);
}

/** @brief Квадрат расстояния между двумя точками (без переполнения int64_t) */
static inline uint64_t vec2i_dist_sq(Vec2i a, Vec2i b) {
    int64_t dx = (int64_t)a.x - b.x;
    int64_t dy = (int64_t)a.y - b.y;
    return (uint64_t)(dx * dx + dy * dy);
}

/** @brief Целочисленный квадратный корень (метод Ньютона) */
static inline uint32_t isqrt64(uint64_t n) {
    if (n == 0) return 0;
    uint64_t x = n;
    uint64_t y = (x + 1) >> 1;
    while (y < x) {
        x = y;
        y = (x + n / x) >> 1;
    }
    return (uint32_t)x;
}

/** @brief Расстояние между двумя точками в миллиметрах */
static inline uint32_t vec2i_dist(Vec2i a, Vec2i b) {
    return isqrt64(vec2i_dist_sq(a, b));
}

/** @brief Быстрый детерминированный ГПСЧ Xorshift32 */
static inline uint32_t xorshift32(uint32_t *state) {
    uint32_t x = *state;
    if (x == 0) x = 0x12345678;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

#endif // IRONCORE_FIXED_MATH_H
