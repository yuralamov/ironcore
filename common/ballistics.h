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

/** @brief Индивидуальные 3D-габариты корпуса и башни в миллиметрах */
typedef struct {
    int32_t hull_half_len_mm;   // Половина длины корпуса
    int32_t hull_half_wid_mm;   // Половина ширины корпуса
    int32_t hull_height_mm;     // Высота крыши корпуса над грунтом
    int32_t turret_half_len_mm; // Половина длины башни
    int32_t turret_half_wid_mm; // Половина ширины башни
    int32_t turret_height_mm;   // Высота башни (от крыши корпуса до крыши башни)
    uint8_t front_slope_deg;    // Конструктивный угол наклона лобовой брони (градусы)
} VehicleHitbox3D;

/** @brief Получить 3D-габариты и наклон брони по классу машины */
static inline VehicleHitbox3D ballistics_get_hitbox_by_class(uint8_t vclass) {
    if (vclass == 1) { // ЛТ / БА-64 (компактный, тонкий, без отдельной высокой башни)
        return (VehicleHitbox3D){ 1850, 880, 1450, 750, 700, 450, 30 };
    }
    if (vclass == 3) { // Тяжелый танк / Тигр (крупный габарит, почти вертикальный лоб 12 град)
        return (VehicleHitbox3D){ 3150, 1780, 1800, 1450, 1250, 950, 12 };
    }
    if (vclass == 4) { // ПТ-САУ / СУ-85 (низкий силуэт, без вращающейся башни, сильный наклон рубки 50 град)
        return (VehicleHitbox3D){ 2950, 1500, 1550, 1200, 1100, 550, 50 };
    }
    // Средний танк / Т-34 (рациональный наклон лба 55 град)
    return (VehicleHitbox3D){ 2900, 1500, 1600, 1250, 1050, 850, 55 };
}

/**
 * @brief Проверка пересечения 3D-отрезка снаряда с ориентированным параллелепипедом (OBB).
 * Возвращает true при попадании и определяет точную грань (лоб / борт / корма).
 */
static inline bool ballistics_raycast_obb(
    Vec2i p1, int32_t z1, Vec2i p2, int32_t z2,
    Vec2i center, int32_t z_min, int32_t z_max,
    int32_t yaw, int32_t half_len, int32_t half_wid,
    HitZone *out_face, int32_t *out_impact_angle
) {
    if ((z1 < z_min && z2 < z_min) || (z1 > z_max && z2 > z_max)) return false;

    // Перевод начала и конца отрезка в локальную систему координат коробки (ось X = вперед)
    int32_t cos_y = fixed_cos(yaw);
    int32_t sin_y = fixed_sin(yaw);

    int64_t dx1 = (int64_t)p1.x - center.x, dy1 = (int64_t)p1.y - center.y;
    int64_t dx2 = (int64_t)p2.x - center.x, dy2 = (int64_t)p2.y - center.y;

    int32_t lx1 = (int32_t)(( dx1 * cos_y + dy1 * sin_y) >> TRIG_SHIFT);
    int32_t ly1 = (int32_t)((-dx1 * sin_y + dy1 * cos_y) >> TRIG_SHIFT);
    int32_t lx2 = (int32_t)(( dx2 * cos_y + dy2 * sin_y) >> TRIG_SHIFT);
    int32_t ly2 = (int32_t)((-dx2 * sin_y + dy2 * cos_y) >> TRIG_SHIFT);

    ObstacleBox local_box = { -half_len, -half_wid, half_len, half_wid };
    if (!line_intersects_box((Vec2i){lx1, ly1}, (Vec2i){lx2, ly2}, &local_box)) return false;

    // Определение грани попадания по локальному вектору входа
    int32_t mx = (lx1 + lx2) / 2;
    int32_t my = (ly1 + ly2) / 2;
    int64_t nx_ratio = ((int64_t)(mx < 0 ? -mx : mx) * 1000) / (half_len > 0 ? half_len : 1);
    int64_t ny_ratio = ((int64_t)(my < 0 ? -my : my) * 1000) / (half_wid > 0 ? half_wid : 1);

    int32_t vdx = lx2 - lx1;
    int32_t vdy = ly2 - ly1;
    uint32_t vlen = isqrt64((uint64_t)((int64_t)vdx * vdx + (int64_t)vdy * vdy));
    if (vlen == 0) vlen = 1;

    if (nx_ratio >= ny_ratio) {
        *out_face = (mx >= 0) ? ZONE_HULL_FRONT : ZONE_HULL_REAR;
        int32_t cos_a = (int32_t)(((int64_t)(vdx < 0 ? -vdx : vdx) * TRIG_ONE) / vlen);
        // Перевод косинуса в примерный угол от нормали
        *out_impact_angle = (cos_a >= TRIG_ONE) ? 0 : deg_to_angle((int32_t)(((TRIG_ONE - cos_a) * 90) / TRIG_ONE));
    } else {
        *out_face = ZONE_HULL_SIDE;
        int32_t cos_a = (int32_t)(((int64_t)(vdy < 0 ? -vdy : vdy) * TRIG_ONE) / vlen);
        *out_impact_angle = (cos_a >= TRIG_ONE) ? 0 : deg_to_angle((int32_t)(((TRIG_ONE - cos_a) * 90) / TRIG_ONE));
    }
    return true;
}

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
static inline HitResult ballistics_resolve_hit_3d(
    const ShellSpec *shell,
    const ArmorProfile *armor,
    HitZone exact_zone,
    int32_t impact_angle,
    uint8_t slope_deg,
    uint32_t dist_mm,
    uint32_t *rng_seed
) {
    HitResult res = {0};
    res.hit_zone = exact_zone;

    uint16_t base_armor = armor->front_mm;
    int32_t total_angle = impact_angle;

    if (exact_zone == ZONE_HULL_FRONT || exact_zone == ZONE_TURRET) {
        base_armor = armor->front_mm;
        total_angle = angle_norm(impact_angle + deg_to_angle(slope_deg));
        if (total_angle > deg_to_angle(85)) total_angle = deg_to_angle(85);
    } else if (exact_zone == ZONE_HULL_REAR) {
        base_armor = armor->rear_mm;
    } else {
        base_armor = armor->side_mm;
    }

    // Правило трех калибров: если калибр БР >= 3 * толщина листа, рикошет невозможен
    bool overmatch = (shell->type == SHELL_AP && shell->caliber_mm >= base_armor * 3);

    if (shell->type == SHELL_AP && !overmatch && total_angle > deg_to_angle(68)) {
        if ((xorshift32(rng_seed) % 100) < 75) {
            res.outcome = HIT_RICOCHET;
            return res;
        }
    }

    int32_t cos_a = fixed_cos(total_angle);
    if (cos_a < 2200) cos_a = 2200;
    uint32_t eff_armor = ((uint32_t)base_armor * TRIG_ONE) / (uint32_t)cos_a;
    eff_armor = (eff_armor * armor->quality_pct) / 100;
    res.effective_armor_mm = (uint16_t)eff_armor;

    uint32_t loss = (dist_mm / 1000) * shell->pen_loss_per_km / 1000;
    int32_t pen = (int32_t)shell->base_pen_mm - (int32_t)loss;
    if (pen < 1) pen = 1;
    int32_t jitter = (int32_t)(xorshift32(rng_seed) % 21) - 10;
    pen = (pen * (100 + jitter)) / 100;
    res.actual_pen_mm = (uint16_t)(pen > 0 ? pen : 1);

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
        if (res.actual_pen_mm < res.effective_armor_mm) {
            res.outcome = HIT_NON_PENETRATION;
            return res;
        }
        res.outcome = HIT_PENETRATION;
        res.internal_damage = (shell->type == SHELL_MG) ? 4 : (uint8_t)(22 + (shell->explosive_g / 15));
        res.concussion_power = (shell->type == SHELL_MG) ? 2 : 18;
    }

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
