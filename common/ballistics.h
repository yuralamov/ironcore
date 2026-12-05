/**
 * @file ballistics.h
 * @brief Физическая модель баллистики, бронепробития, рикошетов и заброневого поражения.
 */

#ifndef IRONCORE_BALLISTICS_H
#define IRONCORE_BALLISTICS_H

#include <stdint.h>
#include <stdbool.h>
#include "fixed_math.h"

/** @brief Типы боеприпасов танкового вооружения */
typedef enum {
    SHELL_AP    = 1, // Бронебойный калиберный снаряд (БР)
    SHELL_HE    = 2, // Осколочно-фугасный снаряд (ОФ)
    SHELL_SMOKE = 3, // Дымовой снаряд (постановка завесы)
    SHELL_MG    = 4  // Пулеметный боеприпас (7.62 / 12.7 мм)
} ShellType;

/** @brief Зоны поражения бронетехники */
typedef enum {
    ZONE_HULL_FRONT = 1, // Лоб корпуса
    ZONE_HULL_SIDE  = 2, // Борт корпуса
    ZONE_HULL_REAR  = 3, // Корма корпуса
    ZONE_TURRET     = 4  // Башня / рубка
} HitZone;

/** @brief Исход попадания боеприпаса в цель */
typedef enum {
    HIT_RICOCHET        = 1, // Рикошет от наклонной брони
    HIT_NON_PENETRATION = 2, // Непробитие (броня выдержала)
    HIT_HE_CONCUSSION   = 3, // Фугасное воздействие (контузия без пробития)
    HIT_PENETRATION     = 4  // Сквозное пробитие брони с заброневым уроном
} HitOutcome;

/** @brief Бронезащита машины по проекциям (в миллиметрах приведенной толщины) */
typedef struct {
    uint16_t front_mm;    // Лоб
    uint16_t side_mm;     // Борт
    uint16_t rear_mm;     // Корма
    uint8_t quality_pct;  // Качество броневой стали (80..115%)
} ArmorProfile;

/** @brief Баллистические характеристики боеприпаса */
typedef struct {
    ShellType type;
    uint16_t caliber_mm;       // Калибр (мм)
    uint32_t muzzle_vel_mm_s;  // Начальная скорость у дульного среза (мм/с)
    uint16_t base_pen_mm;      // Пробитие в упор по нормали (мм)
    uint16_t pen_loss_per_km;  // Падение пробития на 1 км дистанции (мм)
    uint16_t explosive_g;      // Масса взрывчатого вещества в тротиловом эквиваленте (г)
} ShellSpec;

/** @brief Детальный результат расчета попадания */
typedef struct {
    HitOutcome outcome;
    HitZone hit_zone;
    uint16_t actual_pen_mm;
    uint16_t effective_armor_mm;
    uint8_t internal_damage;
    uint8_t concussion_power;
    bool engine_hit;
    bool fuel_leak;
    bool ammo_rack_detonated;
} HitResult;

/** @brief Получить паспортные характеристики стандартного 76-мм боеприпаса */
static inline ShellSpec ballistics_get_default_shell(ShellType type) {
    if (type == SHELL_HE) {
        return (ShellSpec){
            .type = SHELL_HE,
            .caliber_mm = 76,
            .muzzle_vel_mm_s = 680 * METER_MM,
            .base_pen_mm = 12,
            .pen_loss_per_km = 0,
            .explosive_g = 620
        };
    }
    if (type == SHELL_SMOKE) {
        return (ShellSpec){
            .type = SHELL_SMOKE,
            .caliber_mm = 76,
            .muzzle_vel_mm_s = 650 * METER_MM,
            .base_pen_mm = 5,
            .pen_loss_per_km = 0,
            .explosive_g = 50
        };
    }
    if (type == SHELL_MG) {
        return (ShellSpec){
            .type = SHELL_MG,
            .caliber_mm = 12,
            .muzzle_vel_mm_s = 820 * METER_MM,
            .base_pen_mm = 16,
            .pen_loss_per_km = 8,
            .explosive_g = 0
        };
    }
    return (ShellSpec){
        .type = SHELL_AP,
        .caliber_mm = 76,
        .muzzle_vel_mm_s = 662 * METER_MM,
        .base_pen_mm = 78,
        .pen_loss_per_km = 18,
        .explosive_g = 150
    };
}

/**
 * @brief Расчет пробития, угла встречи, рикошетов и заброневого поражения узлов.
 */
static inline HitResult ballistics_resolve_hit(
    const ShellSpec *shell,
    const ArmorProfile *armor,
    int32_t shell_yaw,
    int32_t target_hull_yaw,
    uint32_t dist_mm,
    uint32_t *rng_seed
) {
    HitResult res = {0};

    // Определение проекции попадания (лоб / борт / корма / башня)
    int32_t rel = angle_diff(angle_norm(shell_yaw + ANGLE_HALF), target_hull_yaw);
    int32_t abs_rel = (rel < 0) ? -rel : rel;

    uint16_t base_armor = armor->front_mm;
    int32_t impact_angle = abs_rel;

    if ((xorshift32(rng_seed) % 100) < 35) {
        res.hit_zone = ZONE_TURRET;
        base_armor = armor->front_mm;
        impact_angle = (abs_rel > ANGLE_QUARTER) ? (ANGLE_HALF - abs_rel) : abs_rel;
    } else if (abs_rel <= deg_to_angle(45)) {
        res.hit_zone = ZONE_HULL_FRONT;
        base_armor = armor->front_mm;
        impact_angle = abs_rel;
    } else if (abs_rel >= deg_to_angle(135)) {
        res.hit_zone = ZONE_HULL_REAR;
        base_armor = armor->rear_mm;
        impact_angle = ANGLE_HALF - abs_rel;
    } else {
        res.hit_zone = ZONE_HULL_SIDE;
        base_armor = armor->side_mm;
        impact_angle = abs_rel - ANGLE_QUARTER;
        if (impact_angle < 0) impact_angle = -impact_angle;
    }

    // Проверка на рикошет при остром угле встречи (> 68 градусов от нормали)
    if (shell->type == SHELL_AP && impact_angle > deg_to_angle(68)) {
        if ((xorshift32(rng_seed) % 100) < 75) {
            res.outcome = HIT_RICOCHET;
            return res;
        }
    }

    // Приведенная толщина брони с учетом наклона и качества стали
    int32_t cos_a = fixed_cos(impact_angle);
    if (cos_a < 2000) cos_a = 2000;
    uint32_t eff_armor = ((uint32_t)base_armor * TRIG_ONE) / (uint32_t)cos_a;
    eff_armor = (eff_armor * armor->quality_pct) / 100;
    res.effective_armor_mm = (uint16_t)eff_armor;

    // Падение бронепробития на дистанции + случайный разброс +-10%
    uint32_t loss = (dist_mm / 1000) * shell->pen_loss_per_km / 1000;
    int32_t pen = (int32_t)shell->base_pen_mm - (int32_t)loss;
    if (pen < 1) pen = 1;
    int32_t jitter = (int32_t)(xorshift32(rng_seed) % 21) - 10;
    pen = (pen * (100 + jitter)) / 100;
    res.actual_pen_mm = (uint16_t)(pen > 0 ? pen : 1);

    // Осколочно-фугасный снаряд (ОФ) наносит контузию и повреждает узлы даже без сквозного пробития
    if (shell->type == SHELL_HE) {
        if (res.actual_pen_mm >= res.effective_armor_mm) {
            res.outcome = HIT_PENETRATION;
            res.internal_damage = 45;
            res.concussion_power = 40;
        } else {
            res.outcome = HIT_HE_CONCUSSION;
            res.internal_damage = (res.effective_armor_mm < 60) ? 15 : 5;
            res.concussion_power = 30;
        }
    } else {
        // Бронебойный или пулеметный боеприпас
        if (res.actual_pen_mm < res.effective_armor_mm) {
            res.outcome = HIT_NON_PENETRATION;
            return res;
        }
        res.outcome = HIT_PENETRATION;
        res.internal_damage = (shell->type == SHELL_MG) ? 4 : (uint8_t)(22 + (shell->explosive_g / 15));
        res.concussion_power = (shell->type == SHELL_MG) ? 2 : 18;
    }

    // Вторичные повреждения внутренних узлов при пробитии
    if (res.outcome == HIT_PENETRATION && shell->type != SHELL_MG) {
        uint32_t r = xorshift32(rng_seed) % 100;
        if (res.hit_zone == ZONE_HULL_REAR && r < 55) {
            res.engine_hit = true;
            res.fuel_leak = (r < 30);
        } else if (res.hit_zone == ZONE_HULL_SIDE && r < 18) {
            res.ammo_rack_detonated = true;
        } else if (res.hit_zone == ZONE_HULL_SIDE && r < 40) {
            res.fuel_leak = true;
        }
    }

    return res;
}

#endif // IRONCORE_BALLISTICS_H
