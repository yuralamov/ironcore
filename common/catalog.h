#ifndef IRONCORE_CATALOG_H
#define IRONCORE_CATALOG_H

#include <stdint.h>
#include <stdbool.h>
#include "ballistics.h"
#include "game_types.h"

#define MAX_CHASSIS_TYPES 32
#define MAX_MODULE_TYPES  64

typedef enum {
    MOD_CAT_GUN = 1,
    MOD_CAT_ENGINE,
    MOD_CAT_SUSPENSION,
    MOD_CAT_OPTICS,
    MOD_CAT_RADIO,
    MOD_CAT_ARMOR_ERA, // Динамическая защита / экраны
    MOD_CAT_SPECIAL    // РЭБ, дрон-разведчик, ВСУ
} ModuleCategory;

// Типов движителя

typedef enum {
    DRIVE_TRACKED   = 1, // Гусеничный ход (поворот подтормаживанием/реверсом гусеницы)
    DRIVE_WHEELED   = 2, // Колесный ход (поворот передними колесами, радиус разворота)
    DRIVE_HALFTRACK = 3  // Полугусеничный (передние управляемые колеса + задние гусеницы)
} DriveType;

// Паспорт шасси (из chassis.csv)
typedef struct {
    uint16_t id;
    char code_name[32];         // Например: "T-34-76_1941", "T-34-85", "PzKpfw_VI_Tiger"
    uint32_t base_mass_kg;      // Масса базовой машины
    uint32_t max_payload_kg;    // Максимальный доп. вес, который выдержит штатная подвеска
    uint16_t engine_hp;         // Мощность штатного двигателя (л.с.)
    uint16_t generator_w;       // Мощность штатного генератора (Вт)
    uint16_t max_speed_kmh;     // Максимальная скорость по шоссе
    uint16_t fuel_capacity_l;   // Емкость баков (литры)
    HullArmor armor;            // Броня лоб/борт/корма и качество стали
    uint32_t base_vision_m;     // Базовый обзор через триплексы (метры)
    uint32_t base_radio_m;      // Базовая дальность рации (метры)
    uint16_t repair_complexity; // Трудоемкость ремонта в % (100 = стандарт Т-34, 320 = Тигр)
    uint32_t base_cost;         // Базовая стоимость в очках достижений
    uint8_t vehicle_class;      // VehicleClass (1..6)
    uint8_t drive_type;         // DriveType (1..3)
    uint16_t ammo_capacity;     // Полный боекомплект снарядов (шт.)
    uint16_t battery_ah;        // Емкость аккумуляторных батарей (А·ч)
} ChassisSpec;

// Паспорт модуля (из modules.csv)
typedef struct {
    uint16_t id;
    uint8_t category;           // ModuleCategory
    char name[32];
    int32_t mass_delta_kg;      // Прибавка к массе (кг)
    int32_t power_delta_w;      // Потребление энергии (+Вт) или выработка ВСУ (-Вт)
    int32_t payload_bonus_kg;   // Усиление подвески (+кг грузоподъемности)
    int32_t engine_hp_bonus;    // Прибавка мощности двигателя (+л.с.)
    int32_t armor_front_bonus;  // Прибавка приведенной защиты лба (+мм)
    int32_t vision_bonus_m;     // Прибавка к дальности обзора (+м)
    int32_t radio_bonus_m;      // Прибавка к дальности связи (+м)
    uint32_t cost;              // Стоимость модуля в очках достижений
} ModuleSpec;

// Итоговые рассчитанные ТТХ собранного танка в бою
typedef struct {
    uint32_t total_mass_kg;
    uint32_t allowed_mass_kg;
    bool is_overweight;         // Превышен лимит подвески!
    int32_t net_power_w;        // Баланс энергии (если < 0 — электроника отключается!)
    uint16_t effective_hp;
    int32_t max_speed_mm_s;
    uint32_t vision_range_mm;
    uint32_t radio_range_mm;
    HullArmor final_armor;
    uint32_t total_value;       // Полная стоимость машины (для справедливой награды врагу!)
    bool has_snorkel;           // Установлено ОПВТ (труба для глубокой воды)
    bool has_winch;             // Установлена лебедка для самовытягивания и буксировки
    bool has_thermal;
    bool has_smoke_launcher;    // Установлен ли модуль дымовых гранат
    uint8_t smoke_grenade_cap;  // Запас гранат в модуле (6 шт., пополнение в ангаре)
    int16_t smoke_mount_deg;    // Угол установки относительно башни (например, 135° вправо-назад)
} AssembledTankStats;

typedef struct {
    uint16_t chassis_count;
    ChassisSpec chassis[MAX_CHASSIS_TYPES];
    uint16_t module_count;
    ModuleSpec modules[MAX_MODULE_TYPES];
} GameCatalog;

static inline const ChassisSpec* catalog_find_chassis(const GameCatalog *cat, uint16_t id) {
    for (uint16_t i = 0; i < cat->chassis_count; i++) {
        if (cat->chassis[i].id == id) return &cat->chassis[i];
    }
    return NULL;
}

static inline const ModuleSpec* catalog_find_module(const GameCatalog *cat, uint16_t id) {
    for (uint16_t i = 0; i < cat->module_count; i++) {
        if (cat->modules[i].id == id) return &cat->modules[i];
    }
    return NULL;
}

// Сборка танка: расчет итоговых ТТХ, проверки перегруза, энергобаланса и полной стоимости
static inline AssembledTankStats catalog_assemble_vehicle(
    const GameCatalog *cat,
    uint16_t chassis_id,
    const uint16_t *installed_mod_ids,
    uint8_t mod_count
) {
    AssembledTankStats out = {0};
    const ChassisSpec *ch = catalog_find_chassis(cat, chassis_id);
    if (!ch) return out;

    out.total_mass_kg = ch->base_mass_kg;
    out.allowed_mass_kg = ch->base_mass_kg + ch->max_payload_kg;
    out.net_power_w = (int32_t)ch->generator_w;
    int32_t total_hp = (int32_t)ch->engine_hp;
    out.final_armor = ch->armor;
    int32_t vis_m = (int32_t)ch->base_vision_m;
    int32_t rad_m = (int32_t)ch->base_radio_m;
    out.total_value = ch->base_cost;

    for (uint8_t i = 0; i < mod_count; i++) {
        if (installed_mod_ids[i] == 0) continue;
        const ModuleSpec *m = catalog_find_module(cat, installed_mod_ids[i]);
        if (!m) continue;
        if (m->id == 4) out.has_thermal = true; // Модуль ID 4 = Thermal_Imager_Gen2
        if (m->id == 7) out.has_snorkel = true;
        if (m->id == 8) out.has_winch = true;
        if (m->id == 9) {
            out.has_smoke_launcher = true;
            out.smoke_grenade_cap = 6;
            out.smoke_mount_deg = 135; // Отстрел вправо-назад для прикрытия отхода
        }

        out.total_mass_kg = (uint32_t)((int32_t)out.total_mass_kg + m->mass_delta_kg);
        out.allowed_mass_kg = (uint32_t)((int32_t)out.allowed_mass_kg + m->payload_bonus_kg);
        out.net_power_w -= m->power_delta_w;
        total_hp += m->engine_hp_bonus;
        out.final_armor.front_mm = (uint16_t)(out.final_armor.front_mm + m->armor_front_bonus);
        vis_m += m->vision_bonus_m;
        rad_m += m->radio_bonus_m;
        out.total_value += m->cost;
    }

    out.is_overweight = (out.total_mass_kg > out.allowed_mass_kg);
    out.effective_hp = (total_hp > 50) ? (uint16_t)total_hp : 50;

    // Расчет реальной максимальной скорости от удельной мощности (л.с./т)
    // Базовая удельная мощность = base_hp / base_mass; новая = effective_hp / total_mass
    uint64_t new_pwr_weight = ((uint64_t)out.effective_hp * 10000) / out.total_mass_kg;
    uint64_t base_pwr_weight = ((uint64_t)ch->engine_hp * 10000) / ch->base_mass_kg;
    uint32_t speed_kmh = (uint32_t)((ch->max_speed_kmh * new_pwr_weight) / base_pwr_weight);

    // Если подвеска перегружена — скорость режется на 40%
    if (out.is_overweight) {
        speed_kmh = (speed_kmh * 60) / 100;
    }
    out.max_speed_mm_s = (int32_t)((speed_kmh * 1000) / 36) * 10; // км/ч -> мм/с

    // Если не хватает мощности генератора (net_power_w < 0), современная электроника голодает
    if (out.net_power_w < 0) {
        vis_m = (int32_t)ch->base_vision_m;
        rad_m = (int32_t)ch->base_radio_m;
        out.has_thermal = false;
    }

    out.vision_range_mm = (uint32_t)(vis_m > 50 ? vis_m : 50) * METER_MM;
    out.radio_range_mm = (uint32_t)(rad_m > 100 ? rad_m : 100) * METER_MM;
    return out;
}

#endif // IRONCORE_CATALOG_H
