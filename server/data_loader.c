/**
 * @file data_loader.c
 * @brief Загрузка справочников техники и модулей из CSV-файлов без перекомпиляции сервера.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "server_state.h"

bool data_load_chassis(GameCatalog *cat, const char *csv_path) {
    FILE *f = fopen(csv_path, "r");
    if (!f) {
        fprintf(stderr, "[DATA] Failed to open %s\n", csv_path);
        return false;
    }

    char line[512];
    cat->chassis_count = 0;

    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
        if (cat->chassis_count >= MAX_CHASSIS_TYPES) break;

        ChassisSpec *c = &cat->chassis[cat->chassis_count];
        int parsed = sscanf(line,
            "%hu,%31[^,],%u,%u,%hu,%hu,%hu,%hu,%hu,%hu,%hu,%hhu,%u,%u,%hu,%u,%hhu,%hhu,%hu,%hu",
            &c->id, c->code_name, &c->base_mass_kg, &c->max_payload_kg,
            &c->engine_hp, &c->generator_w, &c->max_speed_kmh, &c->fuel_capacity_l,
            &c->armor.front_mm, &c->armor.side_mm, &c->armor.rear_mm, &c->armor.quality_pct,
            &c->base_vision_m, &c->base_radio_m, &c->repair_complexity, &c->base_cost,
            &c->vehicle_class, &c->drive_type, &c->ammo_capacity, &c->battery_ah
        );
        if (parsed == 20) {
            cat->chassis_count++;
        }
    }
    fclose(f);
    printf("[DATA] Loaded %u chassis specs from %s\n", cat->chassis_count, csv_path);
    return cat->chassis_count > 0;
}

bool data_load_modules(GameCatalog *cat, const char *csv_path) {
    FILE *f = fopen(csv_path, "r");
    if (!f) {
        fprintf(stderr, "[DATA] Failed to open %s\n", csv_path);
        return false;
    }

    char line[512];
    cat->module_count = 0;

    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
        if (cat->module_count >= MAX_MODULE_TYPES) break;

        ModuleSpec *m = &cat->modules[cat->module_count];
        int parsed = sscanf(line,
            "%hu,%hhu,%31[^,],%hu,%hd,%hd,%hu,%hu,%hu,%u,%u",
            &m->id, &m->category, m->code_name, &m->mass_kg,
            &m->power_delta_w, &m->engine_hp_delta, &m->armor_front_bonus,
            &m->vision_bonus_m, &m->radio_bonus_m, &m->payload_bonus_kg, &m->cost
        );
        if (parsed == 11) {
            cat->module_count++;
        }
    }
    fclose(f);
    printf("[DATA] Loaded %u module specs from %s\n", cat->module_count, csv_path);
    return cat->module_count > 0;
}
