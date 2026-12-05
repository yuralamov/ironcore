/**
 * @file catalog.h
 * @brief Каталог шасси и навесных модулей, расчет итоговых ТТХ машины (масса, энергия, броня, обзор).
 */

#ifndef IRONCORE_CATALOG_H
#define IRONCORE_CATALOG_H

#include <stdint.h>
#include <stdbool.h>
#include "ballistics.h"
#include "game_types.h"

#define MAX_CHASSIS_TYPES 32
#define MAX_MODULE_TYPES  64

/** @brief Тип движителя машины (определяет физику поворота и проходимость) */
typedef enum {
    DRIVE_TRACKED   = 1, // Гусеничный ход (разворот на месте, потеря части тяги при торможении борта)
    DRIVE_WHEELED   = 2, // Колесный ход (поворот управляемыми колесами только при движении)
    DRIVE_HALFTRACK = 3  // Полугусеничный ход (передние управляемые колеса + задний гусеничный движитель)
} DriveType;

/** @brief Паспортные характеристики базового шасси (загружаются из chassis.csv) */
typedef struct {
    uint16_t id;
    char code_name[32];
    uint32_t base_mass_kg;
    uint32_t max_payload_kg;
    uint16_t engine_hp;
    uint16_t generator_w;
    uint16_t max_speed_kmh;
    uint16_t fuel_capacity_l;
    ArmorProfile armor;
    uint32_t base_vision_m;
    uint32_t base_radio_m;
    uint16_t repair_complexity;
    uint32_t base_cost;
    uint8_t vehicle_class;
    uint8_t drive_type;
    uint16_t ammo_capacity;
    uint16_t battery_ah;
} ChassisSpec;

/** @brief Характеристики навесного модуля или агрегата (загружаются из modules.csv) */
typedef struct {
    uint16_t id;
    uint8_t category;
    char code_name[32];
    uint16_t mass_kg;
    int16_t power_delta_w;
    int16_t engine_hp_delta;
    uint16_t armor_front_bonus;
    uint16_t vision_bonus_m;
    uint16_t radio_bonus_m;
    uint32_t payload_bonus_kg;
    uint32_t cost;
} ModuleSpec;

/** @brief Справочник всей техники и модулей в памяти сервера */
typedef struct {
    uint16_t chassis_count;
    ChassisSpec chassis[MAX_CHASSIS_TYPES];
    uint16_t module_count;
    ModuleSpec modules[MAX_MODULE_TYPES];
} GameCatalog;

/** @brief Итоговые расчетные ТТХ собранной машины */
typedef struct {
    uint32_t total_mass_kg;
    uint32_t max_allowed_mass_kg;
    int32_t net_power_w;
    int32_t max_speed_mm_s;
    uint32_t vision_range_mm;
    uint32_t radio_range_mm;
    uint32_t total_value;
    ArmorProfile final_armor;
    bool is_overweight;
    bool has_thermal;
    bool has_snorkel;
    bool has_winch;
    bool has_smoke_launcher;
    uint8_t smoke_grenade_cap;
    int16_t smoke_mount_deg;
} AssembledTankStats;

static inline const ChassisSpec *catalog_find_chassis(const GameCatalog *cat, uint16_t id) {
    for (uint16_t i = 0; i < cat->chassis_count; i++) {
        if (cat->chassis[i].id == id) return &cat->chassis[i];
    }
    return NULL;
}

static inline const ModuleSpec *catalog_find_module(const GameCatalog *cat, uint16_t id) {
    for (uint16_t i = 0; i < cat->module_count; i++) {
        if (cat->modules[i].id == id) return &cat->modules[i];
    }
    return NULL;
}

/** @brief Расчет реальных ТТХ машины с учетом установленных модулей, массы и энергобаланса */
static inline AssembledTankStats catalog_assemble_vehicle(
    const GameCatalog *cat, uint16_t chassis_id, const uint16_t *mod_ids, uint8_t mod_count
) {
    AssembledTankStats out = {0};
    const ChassisSpec *ch = catalog_find_chassis(cat, chassis_id);
    if (!ch) return out;

    out.total_mass_kg = ch->base_mass_kg;
    out.max_allowed_mass_kg = ch->base_mass_kg + ch->max_payload_kg;
    out.net_power_w = (int32_t)ch->generator_w;
    out.final_armor = ch->armor;
    out.total_value = ch->base_cost;

    int32_t total_hp = (int32_t)ch->engine_hp;
    uint32_t vis_m = ch->base_vision_m;
    uint32_t rad_m = ch->base_radio_m;

    for (uint8_t i = 0; i < mod_count; i++) {
        if (mod_ids[i] == 0) continue;
        const ModuleSpec *m = catalog_find_module(cat, mod_ids[i]);
        if (!m) continue;

        out.total_mass_kg += m->mass_kg;
        out.max_allowed_mass_kg += m->payload_bonus_kg;
        out.net_power_w += m->power_delta_w;
        total_hp += m->engine_hp_delta;
        out.final_armor.front_mm += m->armor_front_bonus;
        vis_m += m->vision_bonus_m;
        rad_m += m->radio_bonus_m;
        out.total_value += m->cost;

        if (m->id == 4) out.has_thermal = true;
        if (m->id == 7) out.has_snorkel = true;
        if (m->id == 8) out.has_winch = true;
        if (m->id == 9) {
            out.has_smoke_launcher = true;
            out.smoke_grenade_cap = 6;
            out.smoke_mount_deg = 135;
        }
    }

    // При дефиците мощности генератора энергоемкие приборы отключаются
    if (out.net_power_w < 0) {
        out.has_thermal = false;
        vis_m = ch->base_vision_m;
        rad_m = ch->base_radio_m;
    }

    if (out.total_mass_kg > out.max_allowed_mass_kg) {
        out.is_overweight = true;
    }

    int32_t base_speed_mm_s = ((int32_t)ch->max_speed_kmh * 10000) / 36;
    if (total_hp < 50) total_hp = 50;
    int64_t spd = ((int64_t)base_speed_mm_s * total_hp * ch->base_mass_kg) /
                  ((int64_t)ch->engine_hp * out.total_mass_kg);
    if (out.is_overweight) spd = (spd * 75) / 100;

    out.max_speed_mm_s = (int32_t)spd;
    out.vision_range_mm = vis_m * METER_MM;
    out.radio_range_mm = rad_m * METER_MM;
    return out;
}

#endif // IRONCORE_CATALOG_H
