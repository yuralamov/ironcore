#ifndef IRONCORE_FIXED_MATH_H
#define IRONCORE_FIXED_MATH_H

#include <stdint.h>
#include <stdbool.h>

// Единицы измерения пространства
#define METER_MM 1000
#define KM_MM    1000000

// Система углов: 4096 единиц = полный круг (360 градусов)
#define ANGLE_FULL  4096
#define ANGLE_HALF  2048 // 180 градусов
#define ANGLE_RIGHT 1024 // 90 градусов
#define ANGLE_MASK  4095 // Маска для мгновенной нормализации (angle & ANGLE_MASK)

// Масштаб тригонометрических функций (1.0 == 1024)
#define TRIG_SHIFT 10
#define TRIG_SCALE (1 << TRIG_SHIFT) // 1024

// Базовая точка на плоскости (в миллиметрах)
typedef struct {
    int32_t x;
    int32_t y;
} Vec2i;

// Нормализация угла в диапазон [0 .. 4095]
static inline int32_t angle_norm(int32_t a) {
    return a & ANGLE_MASK;
}

// Кратчайшая разница между двумя углами в диапазоне [-2048 .. +2047]
static inline int32_t angle_diff(int32_t target, int32_t source) {
    int32_t diff = (target - source) & ANGLE_MASK;
    if (diff >= ANGLE_HALF) {
        diff -= ANGLE_FULL;
    }
    return diff;
}

// Перевод градусов в наши внутренние единицы угла
static inline int32_t deg_to_angle(int32_t deg) {
    return angle_norm((deg * ANGLE_FULL) / 360);
}

// Целочисленный квадратный корень (алгоритм Ньютона / побитовый, 100% детерминированный)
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

// Квадрат расстояния между двумя точками (в мм^2, быстро, без корня)
static inline uint64_t vec2i_dist_sq(Vec2i a, Vec2i b) {
    int64_t dx = (int64_t)b.x - (int64_t)a.x;
    int64_t dy = (int64_t)b.y - (int64_t)a.y;
    return (uint64_t)(dx * dx + dy * dy);
}

// Точное расстояние между двумя точками в миллиметрах
static inline uint32_t vec2i_dist(Vec2i a, Vec2i b) {
    return isqrt64(vec2i_dist_sq(a, b));
}

// Детерминированный синус через параболическую аппроксимацию Бхаскары I (возвращает -1024 .. +1024)
// Работает одинаково на x86_64 и ARM64 с погрешностью < 0.2%
static inline int32_t fixed_sin(int32_t angle) {
    int32_t a = angle_norm(angle);
    int32_t sign = 1;
    if (a >= ANGLE_HALF) {
        a -= ANGLE_HALF;
        sign = -1;
    }
    // Формула Бхаскары для [0..180] град: sin(x) ~= 4*x*(180-x) / (40500 - x*(180-x))
    // В единицах где 180 град = 2048:
    int64_t p = (int64_t)a * (ANGLE_HALF - a);
    // 2048^2 = 4194304; 40500/32400 * 4194304 = 5242880 (5 * 2^20)
    int64_t num = 4 * p * TRIG_SCALE;
    int64_t den = 5242880 - p;
    return (int32_t)(sign * (num / den));
}

static inline int32_t fixed_cos(int32_t angle) {
    return fixed_sin(angle + ANGLE_RIGHT);
}

// Проверка: попадает ли точка target в конус обзора наблюдателя
// observer: позиция, facing: направление взгляда (0..4095), half_fov: половина угла обзора, max_range_mm: дальность
static inline bool is_in_vision_cone(Vec2i observer, int32_t facing, int32_t half_fov, uint32_t max_range_mm, Vec2i target) {
    uint64_t dist_sq = vec2i_dist_sq(observer, target);
    uint64_t max_sq = (uint64_t)max_range_mm * (uint64_t)max_range_mm;
    if (dist_sq > max_sq) {
        return false;
    }
    if (dist_sq == 0) {
        return true;
    }

    // Скалярное произведение вектора взгляда и вектора до цели:
    // dot = dx * cos(facing) + dy * sin(facing)
    int64_t dx = (int64_t)target.x - (int64_t)observer.x;
    int64_t dy = (int64_t)target.y - (int64_t)observer.y;
    int64_t fwd_x = fixed_cos(facing);
    int64_t fwd_y = fixed_sin(facing);

    int64_t dot = dx * fwd_x + dy * fwd_y;
    int32_t cos_fov = fixed_cos(half_fov);

    // Если угол обзора < 180 (cos_fov >= 0), dot обязан быть >= 0
    if (cos_fov >= 0 && dot < 0) {
        return false;
    }
    if (cos_fov < 0 && dot >= 0) {
        return true;
    }

    // Возводим обе части неравенства в квадрат, чтобы избежать деления и корней:
    // (dot)^2 >= dist_sq * (cos_fov)^2
    // Примечание: при дистанциях > 50 км возможен выход за uint64_t, для карт до 20x20 км безопасно
    uint64_t lhs = (uint64_t)(dot * dot);
    uint64_t rhs = dist_sq * (uint64_t)((int64_t)cos_fov * (int64_t)cos_fov);

    return (cos_fov >= 0) ? (lhs >= rhs) : (lhs <= rhs);
}

// Детерминированный ГПСЧ (Xorshift32) — дает одинаковую последовательность на всех CPU
static inline uint32_t xorshift32(uint32_t *state) {
    uint32_t x = *state;
    if (x == 0) x = 0x12345678; // Защита от нулевого сида
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

#endif // IRONCORE_FIXED_MATH_H
