#ifndef IRONCORE_BALLISTICS_H
#define IRONCORE_BALLISTICS_H

#include <stdint.h>
#include <stdbool.h>
#include "fixed_math.h"

typedef enum {
    SHELL_AP = 1,    // Бронебойный (каморный/сплошной)
    SHELL_HE = 2,    // Осколочно-фугасный
    SHELL_SMOKE = 3, // Дымовой снаряд (ставит завесу в точке падения)
    SHELL_MG    = 4  // Пулеметная очередь (7.62 / 12.7 мм)
} ShellType;

typedef enum {
    HIT_RICOCHET = 1,        // Рикошет (угол встречи > 70 градусов)
    HIT_NON_PENETRATION = 2, // Броня не пробита (без серьезных последствий)
    HIT_HE_CONCUSSION = 3,   // Непробитие фугасом, но ударная волна контузила экипаж
    HIT_PENETRATION = 4      // Броня пробита! Поражение внутренних узлов и экипажа
} HitOutcome;

// Характеристики боеприпаса (позже будут загружаться из server/data/shells.csv)
typedef struct {
    ShellType type;
    uint16_t caliber_mm;
    uint32_t muzzle_vel_mm_s;  // Начальная скорость (мм/с), например 792000 (792 м/с)
    uint16_t base_pen_mm;      // Бронепробитие в упор (мм)
    uint16_t pen_loss_per_km;  // Потеря пробития на 1000 м (мм)
    uint16_t explosive_g;      // Масса взрывчатки в тротиловом эквиваленте (граммы)
} ShellSpec;

// Бронирование корпуса цели (номинал в мм)
typedef struct {
    uint16_t front_mm;
    uint16_t side_mm;
    uint16_t rear_mm;
    uint8_t quality_pct;       // Качество стали (100% - норма, 85% - перекаленная/хрупкая)
} HullArmor;

typedef enum {
    ZONE_HULL_FRONT = 1,
    ZONE_HULL_SIDE  = 2,
    ZONE_HULL_REAR  = 3,
    ZONE_TURRET     = 4
} HitZone;

// Результат расчета попадания
typedef struct {
    HitOutcome outcome;
    HitZone hit_zone;
    uint16_t effective_armor_mm;
    uint16_t actual_pen_mm;
    uint8_t concussion_power;  // Сила контузии экипажа (0..100)
    uint8_t internal_damage;   // Урон внутренним узлам при пробитии (0..100)
    bool ammo_rack_detonated; // Фатальный точечный удар ББ в боеукладку
    bool engine_hit;          // Повреждение двигателя / трансмиссии
    bool fuel_leak;           // Пробитие топливных баков
} HitResult;

// Получить характеристики стандартного 76-мм снаряда (уровень Т-34-76 / Ф-34)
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

// Расчет попадания снаряда в танк цели
// shot_dir: направление полета снаряда (0..4095)
// target_yaw: направление корпуса цели (0..4095)
// distance_mm: дистанция выстрела в миллиметрах
static inline HitResult ballistics_resolve_hit(
    const ShellSpec *shell,
    const HullArmor *armor,
    int32_t shot_dir,
    int32_t target_yaw,
    uint32_t distance_mm,
    uint32_t *rng_state
) {
    HitResult res = {0};

    // Вектор навстречу снаряду (откуда прилетел выстрел)
    int32_t incoming_dir = angle_norm(shot_dir + ANGLE_HALF);
    // Угол между носом танка и направлением прилета (0 = строго в лоб, 1024 = строго в борт, 2048 = в корму)
    int32_t rel_angle = angle_diff(incoming_dir, target_yaw);
    if (rel_angle < 0) rel_angle = -rel_angle; // [0 .. 2048]

    uint16_t base_plate = armor->front_mm;

    // Определяем зону попадания (35% вероятность попадания в башню поверх корпуса)
    uint32_t roll = xorshift32(rng_state) % 100;
    if (roll < 35) {
        res.hit_zone = ZONE_TURRET;
    } else if (rel_angle <= deg_to_angle(45)) {
        res.hit_zone = ZONE_HULL_FRONT;
    } else if (rel_angle <= deg_to_angle(135)) {
        res.hit_zone = ZONE_HULL_SIDE;
    } else {
        res.hit_zone = ZONE_HULL_REAR;
    }

    int32_t impact_angle = rel_angle; // Угол отклонения от нормали к плите

    if (rel_angle <= deg_to_angle(45)) {
        // Попадание в лоб
        base_plate = armor->front_mm;
        impact_angle = rel_angle;
    } else if (rel_angle <= deg_to_angle(135)) {
        // Попадание в борт (нормаль к борту = 90 град = 1024)
        base_plate = armor->side_mm;
        impact_angle = rel_angle - ANGLE_RIGHT;
        if (impact_angle < 0) impact_angle = -impact_angle;
    } else {
        // Попадание в корму (нормаль к корме = 180 град = 2048)
        base_plate = armor->rear_mm;
        impact_angle = ANGLE_HALF - rel_angle;
    }

    // Проверка рикошета для бронебойных при угле встречи > 70 градусов
    if (shell->type == SHELL_AP && impact_angle > deg_to_angle(70)) {
        res.outcome = HIT_RICOCHET;
        return res;
    }

    // Приведенная броня: plate / cos(impact_angle) * quality
    int32_t cos_a = fixed_cos(impact_angle);
    if (cos_a < 150) cos_a = 150; // Защита от деления на ноль

    uint32_t eff_armor = ((uint32_t)base_plate * TRIG_SCALE) / (uint32_t)cos_a;
    eff_armor = (eff_armor * armor->quality_pct) / 100;
    res.effective_armor_mm = (uint16_t)eff_armor;

    // Расчет реального пробития на дистанции с небольшим разбросом (+/- 5%)
    uint32_t dist_km_scaled = distance_mm / 1000; // в метрах
    uint32_t loss = (shell->pen_loss_per_km * dist_km_scaled) / 1000;
    int32_t pen = (int32_t)shell->base_pen_mm - (int32_t)loss;
    if (pen < 1) pen = 1;

    // Детерминированный разброс +-5% через наш xorshift32
    int32_t jitter = (int32_t)(xorshift32(rng_state) % 11) - 5; // -5..+5
    pen = (pen * (100 + jitter)) / 100;
    res.actual_pen_mm = (uint16_t)(pen > 0 ? pen : 1);

    // Определение исхода
    if (res.actual_pen_mm >= res.effective_armor_mm) {
        res.outcome = HIT_PENETRATION;
        res.internal_damage = (shell->type == SHELL_AP) ? 55 : 80;
        res.concussion_power = (shell->explosive_g > 300) ? 70 : 35;

        // Точечное заброневое действие бронебойного снаряда по зонам
        if (shell->type == SHELL_AP) {
            uint32_t crit_roll = xorshift32(rng_state) % 100;
            bool high_overmatch = (res.actual_pen_mm >= (res.effective_armor_mm * 140) / 100);

            if ((res.hit_zone == ZONE_HULL_SIDE || res.hit_zone == ZONE_TURRET) &&
                high_overmatch && crit_roll < 30) {
                res.ammo_rack_detonated = true; // Точный удар в боеукладку -> фатально!
            } else if (res.hit_zone == ZONE_HULL_REAR) {
                res.engine_hit = true;
                if (crit_roll < 50) res.fuel_leak = true;
            } else if (res.hit_zone == ZONE_HULL_FRONT && crit_roll < 40) {
                res.engine_hit = true; // Повреждение трансмиссии спереди
            }
        }
    } else if (shell->type == SHELL_HE && shell->explosive_g >= 400) {
        res.outcome = HIT_HE_CONCUSSION;
        // Чем тоньше броня, тем сильнее контузия внутри танка
        uint32_t shock = (shell->explosive_g * 10) / (res.effective_armor_mm + 10);
        res.concussion_power = (shock > 90) ? 90 : (uint8_t)shock;
        res.internal_damage = 15; // Повреждение внешних триплексов/антенны
    } else {
        res.outcome = HIT_NON_PENETRATION;
        res.concussion_power = 10;
    }

    return res;
}

#endif // IRONCORE_BALLISTICS_H
