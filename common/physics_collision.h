/**
 * @file physics_collision.h
 * @brief Физика столкновений и тарана бронетехники с учетом масс, относительной скорости и бронирования.
 */

#ifndef IRONCORE_PHYSICS_COLLISION_H
#define IRONCORE_PHYSICS_COLLISION_H

#include <stdint.h>
#include "fixed_math.h"

#define TANK_RADIUS_MM 2200 // Условный радиус габарита машины (2.2 м)

/** @brief Результат физического тарана двух машин */
typedef struct {
    uint8_t damage_a;      // Повреждение корпуса машины A (%)
    uint8_t damage_b;      // Повреждение корпуса машины B (%)
    uint8_t concussion_a;  // Контузия экипажа A (%)
    uint8_t concussion_b;  // Контузия экипажа B (%)
} RamResult;

/**
 * @brief Расчет урона и контузии при столкновении (таране) двух машин.
 */
static inline RamResult physics_resolve_tank_ram(
    Vec2i pos_a, int32_t yaw_a, int32_t speed_a, uint32_t mass_a_kg,
    Vec2i pos_b, int32_t yaw_b, int32_t speed_b, uint32_t mass_b_kg
) {
    (void)pos_a;
    (void)pos_b;
    RamResult res = {0};

    // Векторы скоростей обеих машин
    int64_t vax = ((int64_t)speed_a * fixed_cos(yaw_a)) >> TRIG_SHIFT;
    int64_t vay = ((int64_t)speed_a * fixed_sin(yaw_a)) >> TRIG_SHIFT;
    int64_t vbx = ((int64_t)speed_b * fixed_cos(yaw_b)) >> TRIG_SHIFT;
    int64_t vby = ((int64_t)speed_b * fixed_sin(yaw_b)) >> TRIG_SHIFT;

    // Относительная скорость сближения (мм/с)
    int64_t dvx = vax - vbx;
    int64_t dvy = vay - vby;
    uint32_t rel_speed_mm_s = isqrt64((uint64_t)(dvx * dvx + dvy * dvy));

    // Легкие касания на скорости до 10 км/ч (~2800 мм/с) не наносят критического урона
    if (rel_speed_mm_s < 2800) return res;

    uint32_t rel_kmh = (rel_speed_mm_s * 36) / 10000;
    uint32_t total_mass = (mass_a_kg + mass_b_kg > 0) ? (mass_a_kg + mass_b_kg) : 1;

    // Доля импульса, приходящаяся на каждую машину (более легкая страдает сильнее)
    uint32_t share_a = (mass_b_kg * 100) / total_mass;
    uint32_t share_b = (mass_a_kg * 100) / total_mass;

    uint32_t dmg_a = (rel_kmh * share_a) / 80;
    uint32_t dmg_b = (rel_kmh * share_b) / 80;

    res.damage_a = (dmg_a > 65) ? 65 : (uint8_t)dmg_a;
    res.damage_b = (dmg_b > 65) ? 65 : (uint8_t)dmg_b;
    res.concussion_a = (res.damage_a > 5) ? (res.damage_a + 10) : 5;
    res.concussion_b = (res.damage_b > 5) ? (res.damage_b + 10) : 5;

    return res;
}

#endif // IRONCORE_PHYSICS_COLLISION_H
