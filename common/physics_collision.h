#ifndef IRONCORE_PHYSICS_COLLISION_H
#define IRONCORE_PHYSICS_COLLISION_H

#include <stdint.h>
#include <stdbool.h>
#include "fixed_math.h"

typedef struct {
    uint8_t damage_a;      // Повреждения узлов/ходовой машины A (0..100)
    uint8_t concussion_a;  // Контузия экипажа A (0..100)
    uint8_t damage_b;      // Повреждения узлов/ходовой машины B (0..100)
    uint8_t concussion_b;  // Контузия экипажа B (0..100)
    int32_t post_speed_a;  // Скорость A после удара (мм/с)
    int32_t post_speed_b;  // Скорость B после удара (мм/с)
} RamResult;

// Расчет столкновения танка с жестким препятствием (стена, скала, граница)
static inline void physics_resolve_wall_crash(
    int32_t speed_mm_s,
    uint8_t *out_damage,
    uint8_t *out_concussion
) {
    int32_t abs_spd = (speed_mm_s < 0) ? -speed_mm_s : speed_mm_s;
    // На скорости ниже 4 м/с (~14 км/ч) удар гасится бампером/гусеницами без урона
    if (abs_spd < 4000) {
        *out_damage = 0;
        *out_concussion = 0;
        return;
    }

    // Свыше 4 м/с: квадратичная зависимость от скорости (кинетическая энергия)
    uint32_t excess_m_s = (uint32_t)(abs_spd - 4000) / 1000;
    uint32_t dmg = (excess_m_s * excess_m_s) / 2;
    if (dmg > 65) dmg = 65;

    *out_damage = (uint8_t)dmg;
    *out_concussion = (uint8_t)((dmg * 80) / 100);
}

// Расчет импульсного тарана двух машин (учитывает массу, векторы скорости и скользящий угол)
static inline RamResult physics_resolve_tank_ram(
    Vec2i pos_a, int32_t yaw_a, int32_t speed_a, uint32_t mass_a_kg,
    Vec2i pos_b, int32_t yaw_b, int32_t speed_b, uint32_t mass_b_kg
) {
    RamResult res = { .post_speed_a = speed_a, .post_speed_b = speed_b };

    // Векторы скорости обоих танков (в мм/с)
    int64_t vx_a = ((int64_t)speed_a * fixed_cos(yaw_a)) >> TRIG_SHIFT;
    int64_t vy_a = ((int64_t)speed_a * fixed_sin(yaw_a)) >> TRIG_SHIFT;
    int64_t vx_b = ((int64_t)speed_b * fixed_cos(yaw_b)) >> TRIG_SHIFT;
    int64_t vy_b = ((int64_t)speed_b * fixed_sin(yaw_b)) >> TRIG_SHIFT;

    // Относительная скорость сближения (v_rel = v_a - v_b)
    int64_t rvx = vx_a - vx_b;
    int64_t rvy = vy_a - vy_b;

    // Нормаль удара (от центра A к центру B)
    int64_t nx = (int64_t)pos_b.x - pos_a.x;
    int64_t ny = (int64_t)pos_b.y - pos_a.y;
    uint32_t dist = isqrt64((uint64_t)(nx * nx + ny * ny));
    if (dist == 0) dist = 1;

    // Проекция относительной скорости на линию удара (учитывает лобовой vs скользящий удар!)
    // closing_speed_mm_s > 0 означает, что машины сближаются по нормали
    int64_t closing_mm_s = (rvx * nx + rvy * ny) / (int64_t)dist;
    if (closing_mm_s <= 3500) {
        // Легкое притирание бортами или разъезд без жесткого удара
        return res;
    }

    // Приведенная масса системы: (m_a * m_b) / (m_a + m_b)
    uint64_t total_mass = (uint64_t)mass_a_kg + mass_b_kg;
    if (total_mass == 0) total_mass = 1;
    uint64_t reduced_mass = ((uint64_t)mass_a_kg * mass_b_kg) / total_mass;

    // Импульс удара (в условных единицах энергии деформации)
    uint64_t excess_v = (uint64_t)(closing_mm_s - 3500) / 1000; // в м/с
    uint64_t impact_energy = (reduced_mass * excess_v * excess_v) / 15000;

    // Распределение урона обратно пропорционально массе (тяжелый танк получает меньше повреждений)
    uint32_t dmg_a = (uint32_t)((impact_energy * mass_b_kg) / total_mass);
    uint32_t dmg_b = (uint32_t)((impact_energy * mass_a_kg) / total_mass);

    if (dmg_a > 80) dmg_a = 80;
    if (dmg_b > 80) dmg_b = 80;

    res.damage_a = (uint8_t)dmg_a;
    res.concussion_a = (uint8_t)((dmg_a * 75) / 100);
    res.damage_b = (uint8_t)dmg_b;
    res.concussion_b = (uint8_t)((dmg_b * 75) / 100);

    // Гашение скорости после столкновения (при скользящем ударе сохраняется часть инерции)
    res.post_speed_a = speed_a / 3;
    res.post_speed_b = speed_b / 3;

    return res;
}

#endif // IRONCORE_PHYSICS_COLLISION_H
