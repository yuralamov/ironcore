/**
 * @file map_data.h
 * @brief Топография поля боя v2.0: сетка высот HEIGHTMAP, 16-байтная маска грунтов ICSM (1..9),
 * секторные препятствия (8x8), гибридный лес по seed, тактические знаки и паспорта env_objects.json.
 */

#ifndef IRONCORE_MAP_DATA_H
#define IRONCORE_MAP_DATA_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include "fixed_math.h"
#include "game_types.h"
#include "env_objects.h"

#define MAX_OBSTACLES     1024
#define MAX_COVER_ZONES   64
#define MAX_GEN_TREES     2048
#define MAX_TAC_SYMBOLS   256
#define MAX_SURFACE_ZONES 32
#define MAX_HEIGHT_NODES  16384  // До 128x128 узлов высот
#define MAX_MASK_CELLS    262144 // До 512x512 ячеек маски грунтов
#define MAP_SECTOR_GRID   8
#define MAP_SECTOR_TOTAL  (MAP_SECTOR_GRID * MAP_SECTOR_GRID)

typedef enum {
    SURFACE_PLOWED_FIELD = 1,
    SURFACE_ASPHALT      = 2,
    SURFACE_DIRT_ROAD    = 3,
    SURFACE_SWAMP        = 4,
    SURFACE_SHALLOW_FORD = 5,
    SURFACE_DEEP_WATER   = 6,
    SURFACE_CONCRETE     = 7,
    SURFACE_GRAVEL       = 8,
    SURFACE_ICE          = 9,
    SURFACE_TYPE_COUNT   = 10
} SurfaceType;

typedef enum {
    SOUND_SOFT      = 0,
    SOUND_ASPHALT   = 1,
    SOUND_DIRT      = 2,
    SOUND_MUD       = 3,
    SOUND_WATER     = 4,
    SOUND_SUBMERGED = 5,
    SOUND_HARD      = 6,
    SOUND_CRUNCH    = 7,
    SOUND_ICE       = 8
} SurfaceSoundType;

typedef struct {
    int32_t speed_pct;
    int32_t grip_pct;
    uint8_t dust_pct;
    uint8_t audio_radius_pct;
    SurfaceSoundType sound;
} SurfacePhysicsSpec;

typedef struct {
    SurfaceType type;
    ObstacleBox area;
} SurfaceZone;

typedef struct {
    uint8_t sector_id;
    char asset_id[48];
    Vec2i center;
    int32_t width_mm;
    int32_t length_mm;
    int32_t height_mm;
    int32_t yaw_u16;
    int32_t wall_armor_mm;
    bool destructible;
    uint8_t state;      // 0=intact, 1=damaged, 2=destroyed
    uint8_t health_pct; // 0..100
    uint8_t ruins_spawn_delay_sec;
    int32_t hp_remaining;
    ObstacleBox box;    // Кэшированный AABB для быстрых запросов
} MapObstacle;

typedef struct {
    char asset_id[48];
    Vec2i center;
    uint32_t radius_mm;
    uint8_t density_pct;
    uint32_t seed;
} CoverZone;

typedef struct {
    uint8_t zone_idx;
    uint16_t tree_idx;
    char asset_id[48];
    Vec2i pos;
    int32_t yaw_u16;
    bool fallen;
} GeneratedTree;

typedef struct {
    uint8_t sector_id;
    char symbol_id[48];
    Vec2i center;
    uint32_t radius_mm;
    int32_t yaw_u16;
    uint8_t team_id;
} TacticalSymbol;

typedef struct {
    uint8_t format_version;
    char name[64];
    int32_t half_width_mm;
    int32_t half_height_mm;
    char season[16];
    char default_weather[16];
    char time_of_day[16];
    char sky_asset[64];
    int32_t ambient_temp_c;
    int32_t ice_thickness_mm;
    int32_t wind_speed_mm_s;
    int32_t wind_direction_u16;
    uint8_t ground_wetness_pct;
    uint8_t fog_density_pct;
    uint8_t slope_max_drivable_deg;
    uint8_t slope_rollover_deg;
    uint8_t slope_slip_deg;
    uint8_t sector_grid;

    ObstacleBox base_alpha;
    ObstacleBox base_bravo;
    Vec2i spawn_alpha;
    int32_t spawn_alpha_yaw;
    Vec2i spawn_bravo;
    int32_t spawn_bravo_yaw;
    Vec2i capture_pos;
    uint32_t capture_radius_mm;

    uint16_t obstacle_count;
    MapObstacle obstacles[MAX_OBSTACLES];
    uint16_t sector_offset[MAP_SECTOR_TOTAL];
    uint16_t sector_count[MAP_SECTOR_TOTAL];

    uint8_t cover_count;
    CoverZone covers[MAX_COVER_ZONES];
    uint16_t gen_tree_count;
    GeneratedTree gen_trees[MAX_GEN_TREES];

    uint16_t symbol_count;
    TacticalSymbol symbols[MAX_TAC_SYMBOLS];

    uint8_t surface_count;
    SurfaceZone surfaces[MAX_SURFACE_ZONES];

    uint16_t hm_cols;
    uint16_t hm_rows;
    int32_t hm_step_mm;
    int32_t hm_data[MAX_HEIGHT_NODES];

    uint16_t mask_cols;
    uint16_t mask_rows;
    int32_t mask_step_mm;
    uint8_t mask_data[MAX_MASK_CELLS];

    EnvObjectCatalog env_catalog;
} BattleMap;

static inline SurfacePhysicsSpec map_get_surface_physics(SurfaceType surf) {
    static const SurfacePhysicsSpec table[SURFACE_TYPE_COUNT] = {
        [0]                    = {  70,  75, 15,  85, SOUND_SOFT },
        [SURFACE_PLOWED_FIELD] = {  70,  75, 15,  85, SOUND_SOFT },
        [SURFACE_ASPHALT]      = { 100, 100,  0, 100, SOUND_ASPHALT },
        [SURFACE_DIRT_ROAD]    = {  85,  80, 55,  95, SOUND_DIRT },
        [SURFACE_SWAMP]        = {  25,  35,  0,  75, SOUND_MUD },
        [SURFACE_SHALLOW_FORD] = {  45,  50,  0, 110, SOUND_WATER },
        [SURFACE_DEEP_WATER]   = {  35,  40,  0,  50, SOUND_SUBMERGED },
        [SURFACE_CONCRETE]     = { 100,  95,  0, 125, SOUND_HARD },
        [SURFACE_GRAVEL]       = {  65,  70, 90, 120, SOUND_CRUNCH },
        [SURFACE_ICE]          = {  80,  35,  0, 105, SOUND_ICE }
    };
    if (surf < 1 || surf >= SURFACE_TYPE_COUNT) return table[SURFACE_PLOWED_FIELD];
    return table[surf];
}

static inline uint8_t map_coords_to_sector(const BattleMap *map, Vec2i p) {
    if (map->half_width_mm <= 0 || map->half_height_mm <= 0) return 0;
    int64_t rx = (int64_t)p.x + map->half_width_mm;
    int64_t ry = (int64_t)p.y + map->half_height_mm;
    int32_t sx = (int32_t)((rx * MAP_SECTOR_GRID) / (map->half_width_mm * 2));
    int32_t sy = (int32_t)((ry * MAP_SECTOR_GRID) / (map->half_height_mm * 2));
    if (sx < 0) sx = 0;
    if (sx >= MAP_SECTOR_GRID) sx = MAP_SECTOR_GRID - 1;
    if (sy < 0) sy = 0;
    if (sy >= MAP_SECTOR_GRID) sy = MAP_SECTOR_GRID - 1;
    return (uint8_t)(sy * MAP_SECTOR_GRID + sx);
}

static inline bool box_contains_point(const ObstacleBox *b, Vec2i p) {
    return (p.x >= b->min_x && p.x <= b->max_x && p.y >= b->min_y && p.y <= b->max_y);
}

static inline bool map_is_in_friendly_base(const BattleMap *map, uint8_t team_id, Vec2i pos) {
    if (team_id == TEAM_ALPHA) return box_contains_point(&map->base_alpha, pos);
    if (team_id == TEAM_BRAVO) return box_contains_point(&map->base_bravo, pos);
    return false;
}

static inline bool line_intersects_box(Vec2i p1, Vec2i p2, const ObstacleBox *box) {
    int64_t t0 = 0, t1 = 1048576;
    int64_t dx = (int64_t)p2.x - p1.x;
    int64_t dy = (int64_t)p2.y - p1.y;
    int64_t p[4] = { -dx, dx, -dy, dy };
    int64_t q[4] = {
        (int64_t)p1.x - box->min_x, (int64_t)box->max_x - p1.x,
        (int64_t)p1.y - box->min_y, (int64_t)box->max_y - p1.y
    };
    for (int i = 0; i < 4; i++) {
        if (p[i] == 0) { if (q[i] < 0) return false; }
        else {
            int64_t r = (q[i] << 20) / p[i];
            if (p[i] < 0) { if (r > t1) return false; if (r > t0) t0 = r; }
            else          { if (r < t0) return false; if (r < t1) t1 = r; }
        }
    }
    return t0 <= t1;
}

static inline bool map_has_line_of_sight(const BattleMap *map, Vec2i a, Vec2i b) {
    int32_t min_x = (a.x < b.x ? a.x : b.x), max_x = (a.x > b.x ? a.x : b.x);
    int32_t min_y = (a.y < b.y ? a.y : b.y), max_y = (a.y > b.y ? a.y : b.y);
    uint8_t s0 = map_coords_to_sector(map, (Vec2i){ min_x, min_y });
    uint8_t s1 = map_coords_to_sector(map, (Vec2i){ max_x, max_y });
    int sx0 = s0 % MAP_SECTOR_GRID, sy0 = s0 / MAP_SECTOR_GRID;
    int sx1 = s1 % MAP_SECTOR_GRID, sy1 = s1 / MAP_SECTOR_GRID;

    for (int sy = sy0; sy <= sy1; sy++) {
        for (int sx = sx0; sx <= sx1; sx++) {
            uint8_t sid = (uint8_t)(sy * MAP_SECTOR_GRID + sx);
            uint16_t off = map->sector_offset[sid];
            uint16_t cnt = map->sector_count[sid];
            for (uint16_t k = 0; k < cnt; k++) {
                const MapObstacle *ob = &map->obstacles[off + k];
                if (ob->state == 2) continue; // Разрушенное здание не перекрывает обзор
                if (ob->box.max_x < min_x || ob->box.min_x > max_x ||
                    ob->box.max_y < min_y || ob->box.min_y > max_y) continue;
                if (line_intersects_box(a, b, &ob->box)) return false;
            }
        }
    }
    return true;
}

static inline bool map_check_collision(const BattleMap *map, Vec2i pos, int32_t radius_mm) {
    if (pos.x - radius_mm < -map->half_width_mm || pos.x + radius_mm > map->half_width_mm ||
        pos.y - radius_mm < -map->half_height_mm || pos.y + radius_mm > map->half_height_mm) {
        return true;
    }
    uint8_t s0 = map_coords_to_sector(map, (Vec2i){ pos.x - radius_mm, pos.y - radius_mm });
    uint8_t s1 = map_coords_to_sector(map, (Vec2i){ pos.x + radius_mm, pos.y + radius_mm });
    int sx0 = s0 % MAP_SECTOR_GRID, sy0 = s0 / MAP_SECTOR_GRID;
    int sx1 = s1 % MAP_SECTOR_GRID, sy1 = s1 / MAP_SECTOR_GRID;

    for (int sy = sy0; sy <= sy1; sy++) {
        for (int sx = sx0; sx <= sx1; sx++) {
            uint8_t sid = (uint8_t)(sy * MAP_SECTOR_GRID + sx);
            uint16_t off = map->sector_offset[sid];
            uint16_t cnt = map->sector_count[sid];
            for (uint16_t k = 0; k < cnt; k++) {
                const MapObstacle *ob = &map->obstacles[off + k];
                if (ob->state == 2) continue;
                const ObstacleBox *b = &ob->box;
                if (b->max_x < pos.x - radius_mm || b->min_x > pos.x + radius_mm ||
                    b->max_y < pos.y - radius_mm || b->min_y > pos.y + radius_mm) continue;
                int32_t cx = (pos.x < b->min_x) ? b->min_x : ((pos.x > b->max_x) ? b->max_x : pos.x);
                int32_t cy = (pos.y < b->min_y) ? b->min_y : ((pos.y > b->max_y) ? b->max_y : pos.y);
                int64_t dx = (int64_t)pos.x - cx, dy = (int64_t)pos.y - cy;
                if (dx * dx + dy * dy < (int64_t)radius_mm * radius_mm) return true;
            }
        }
    }
    return false;
}

static inline uint8_t map_get_cover_bonus(const BattleMap *map, Vec2i pos) {
    uint8_t best = 0;
    bool is_winter = (strcmp(map->season, "WINTER") == 0);
    for (uint8_t i = 0; i < map->cover_count; i++) {
        uint64_t r = map->covers[i].radius_mm;
        if (vec2i_dist_sq(pos, map->covers[i].center) <= r * r) {
            const EnvObjectSpec *spec = env_catalog_find(&map->env_catalog, map->covers[i].asset_id);
            uint8_t base_c = spec ? (is_winter ? spec->concealment_winter_pct : spec->concealment_summer_pct) : 50;
            uint8_t eff = (uint8_t)(((uint32_t)base_c * map->covers[i].density_pct) / 100);
            if (eff > best) best = eff;
        }
    }
    return best;
}

static inline int32_t map_get_elevation_mm(const BattleMap *map, Vec2i pos) {
    if (map->hm_cols >= 2 && map->hm_rows >= 2 && map->hm_step_mm > 0) {
        int64_t rel_x = (int64_t)pos.x + map->half_width_mm;
        int64_t rel_y = (int64_t)map->half_height_mm - pos.y;
        if (rel_x < 0) rel_x = 0;
        if (rel_y < 0) rel_y = 0;
        int32_t gx = (int32_t)(rel_x / map->hm_step_mm);
        int32_t gy = (int32_t)(rel_y / map->hm_step_mm);
        if (gx >= map->hm_cols - 1) gx = map->hm_cols - 2;
        if (gy >= map->hm_rows - 1) gy = map->hm_rows - 2;
        int64_t fx = rel_x - (int64_t)gx * map->hm_step_mm;
        int64_t fy = rel_y - (int64_t)gy * map->hm_step_mm;
        int32_t h00 = map->hm_data[gy * map->hm_cols + gx];
        int32_t h10 = map->hm_data[gy * map->hm_cols + (gx + 1)];
        int32_t h01 = map->hm_data[(gy + 1) * map->hm_cols + gx];
        int32_t h11 = map->hm_data[(gy + 1) * map->hm_cols + (gx + 1)];
        int64_t top = h00 + ((int64_t)(h10 - h00) * fx) / map->hm_step_mm;
        int64_t bot = h01 + ((int64_t)(h11 - h01) * fx) / map->hm_step_mm;
        return (int32_t)(top + ((bot - top) * fy) / map->hm_step_mm);
    }
    return 0;
}

static inline SurfaceType map_get_surface_at(const BattleMap *map, Vec2i pos) {
    if (map->mask_cols > 0 && map->mask_rows > 0 && map->half_width_mm > 0 && map->half_height_mm > 0) {
        int64_t rel_x = (int64_t)pos.x + map->half_width_mm;
        int64_t rel_y = (int64_t)map->half_height_mm - pos.y;
        int32_t cx = (int32_t)((rel_x * map->mask_cols) / (map->half_width_mm * 2));
        int32_t cy = (int32_t)((rel_y * map->mask_rows) / (map->half_height_mm * 2));
        if (cx < 0) cx = 0;
        if (cx >= map->mask_cols) cx = map->mask_cols - 1;
        if (cy < 0) cy = 0;
        if (cy >= map->mask_rows) cy = map->mask_rows - 1;
        uint8_t val = map->mask_data[cy * map->mask_cols + cx];
        if (val >= SURFACE_PLOWED_FIELD && val < SURFACE_TYPE_COUNT) return (SurfaceType)val;
    }
    int32_t elev = map_get_elevation_mm(map, pos);
    if (elev < -1200) return SURFACE_DEEP_WATER;
    if (elev < 0)     return SURFACE_SHALLOW_FORD;
    return SURFACE_PLOWED_FIELD;
}

static inline int32_t map_get_ice_max_mass_kg(int32_t ice_thickness_mm) {
    if (ice_thickness_mm < 50) return 0;
    return (ice_thickness_mm * ice_thickness_mm) / 3;
}

static inline int32_t map_calc_object_damage(bool is_he_or_heat, int32_t actual_pen_mm, int32_t explosive_g, int32_t wall_armor_mm) {
    int32_t shell_power = is_he_or_heat ? (actual_pen_mm + (explosive_g / 10)) : actual_pen_mm;
    if (shell_power < wall_armor_mm) return 0;
    return ((shell_power - wall_armor_mm) * 75) / 100;
}

static inline int32_t map_get_mobility_factor_pct(const BattleMap *map, Vec2i pos, int32_t heading_yaw, int32_t speed_mm_s) {
    SurfaceType surf = map_get_surface_at(map, pos);
    int32_t factor = map_get_surface_physics(surf).speed_pct;

    if (map_get_cover_bonus(map, pos) > 0) factor -= 20;

    if (speed_mm_s != 0) {
        int32_t dir = (speed_mm_s > 0) ? heading_yaw : angle_norm(heading_yaw + ANGLE_HALF);
        Vec2i ahead = {
            .x = pos.x + ((5000 * fixed_cos(dir)) >> TRIG_SHIFT),
            .y = pos.y + ((5000 * fixed_sin(dir)) >> TRIG_SHIFT)
        };
        int32_t dz = map_get_elevation_mm(map, ahead) - map_get_elevation_mm(map, pos);
        int32_t max_climb_dz = (5000 * (int32_t)map->slope_max_drivable_deg) / 57;
        if (dz > max_climb_dz && max_climb_dz > 0) return 0; // Превышен предельный угол подъёма горной гряды
        factor -= ((dz * 100) / 5000) * 2;
    }

    if (factor < 20) factor = 20;
    if (factor > 125) factor = 125;
    return factor;
}

static inline Vec2i map_pick_base_spawn(const BattleMap *map, uint8_t team_id, uint32_t *rng_seed) {
    const ObstacleBox *base = (team_id == TEAM_ALPHA) ? &map->base_alpha : &map->base_bravo;
    int32_t margin = 5000;
    int32_t span_x = (base->max_x - base->min_x) - margin * 2;
    int32_t span_y = (base->max_y - base->min_y) - margin * 2;

    if (span_x > 1000 && span_y > 1000) {
        for (int attempt = 0; attempt < 32; attempt++) {
            Vec2i cand = {
                .x = base->min_x + margin + (int32_t)(xorshift32(rng_seed) % (uint32_t)span_x),
                .y = base->min_y + margin + (int32_t)(xorshift32(rng_seed) % (uint32_t)span_y)
            };
            if (!map_check_collision(map, cand, 3500) && map_get_cover_bonus(map, cand) == 0) {
                return cand;
            }
        }
    }
    return (team_id == TEAM_ALPHA) ? map->spawn_alpha : map->spawn_bravo;
}

static inline void map_init_default(BattleMap *map) {
    memset(map, 0, sizeof(BattleMap));
    map->format_version = 2;
    snprintf(map->name, sizeof(map->name), "Default_Training_Ground");
    snprintf(map->season, sizeof(map->season), "SUMMER");
    snprintf(map->default_weather, sizeof(map->default_weather), "CLEAR");
    snprintf(map->time_of_day, sizeof(map->time_of_day), "NOON");
    map->half_width_mm = 600 * METER_MM;
    map->half_height_mm = 400 * METER_MM;
    map->ambient_temp_c = 18;
    map->slope_max_drivable_deg = 30;
    map->slope_rollover_deg = 45;
    map->slope_slip_deg = 20;
    map->sector_grid = MAP_SECTOR_GRID;
    map->base_alpha = (ObstacleBox){ -580 * METER_MM, -60 * METER_MM, -500 * METER_MM, 60 * METER_MM };
    map->base_bravo = (ObstacleBox){  500 * METER_MM, -60 * METER_MM,  580 * METER_MM, 60 * METER_MM };
    map->spawn_alpha = (Vec2i){ -480 * METER_MM, 0 };
    map->spawn_bravo = (Vec2i){  480 * METER_MM, 0 };
    map->spawn_bravo_yaw = ANGLE_HALF;
    map->capture_radius_mm = 50 * METER_MM;
    env_catalog_load_file(&map->env_catalog, "assets/specs/env_objects.json", false);
}

static inline void map_expand_vegetation_trees(BattleMap *map) {
    map->gen_tree_count = 0;
    for (uint8_t z = 0; z < map->cover_count; z++) {
        CoverZone *cz = &map->covers[z];
        uint32_t rng = (cz->seed != 0) ? cz->seed : (uint32_t)(cz->center.x ^ (cz->center.y * 2654435761U));
        uint32_t target = ((cz->radius_mm / METER_MM) * cz->density_pct) / 250;
        if (target < 4) target = 4;
        if (target > 96) target = 96;

        for (uint32_t t = 0; t < target && map->gen_tree_count < MAX_GEN_TREES; t++) {
            uint32_t r_dist = xorshift32(&rng) % (cz->radius_mm > 1000 ? cz->radius_mm : 1000);
            int32_t yaw = (int32_t)(xorshift32(&rng) & (ANGLE_FULL - 1));
            GeneratedTree *gt = &map->gen_trees[map->gen_tree_count++];
            gt->zone_idx = z;
            gt->tree_idx = (uint16_t)t;
            snprintf(gt->asset_id, sizeof(gt->asset_id), "%s", cz->asset_id);
            gt->pos.x = cz->center.x + (int32_t)(((int64_t)r_dist * fixed_cos(yaw)) >> TRIG_SHIFT);
            gt->pos.y = cz->center.y + (int32_t)(((int64_t)r_dist * fixed_sin(yaw)) >> TRIG_SHIFT);
            gt->yaw_u16 = (int32_t)(xorshift32(&rng) & (ANGLE_FULL - 1));
            gt->fallen = false;
        }
    }
}

static inline void map_rebuild_sector_index(BattleMap *map) {
    memset(map->sector_offset, 0, sizeof(map->sector_offset));
    memset(map->sector_count, 0, sizeof(map->sector_count));
    for (uint16_t i = 0; i < map->obstacle_count; i++) {
        uint8_t sid = map->obstacles[i].sector_id;
        if (sid >= MAP_SECTOR_TOTAL) sid = map_coords_to_sector(map, map->obstacles[i].center);
        if (map->sector_count[sid] == 0) map->sector_offset[sid] = i;
        map->sector_count[sid]++;
    }
}

/** @brief Строгий однопроходный загрузчик бандла карты v2.0 */
static inline bool map_load_bundle(BattleMap *map, const char *dir_path) {
    map_init_default(map);

    char local_spec[256];
    snprintf(local_spec, sizeof(local_spec), "%s/env_objects.json", dir_path);
    env_catalog_load_file(&map->env_catalog, local_spec, true);

    char icmap_path[256];
    snprintf(icmap_path, sizeof(icmap_path), "%s/map.icmap", dir_path);
    FILE *f = fopen(icmap_path, "r");
    if (!f) {
        fprintf(stderr, "[MAP] Error: Cannot open %s\n", icmap_path);
        return false;
    }

    char line[4096];
    int section = 0, fmt_ver = 0;
    uint32_t hm_idx = 0;

    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
        if (line[0] == '[') {
            if (strncmp(line, "[META]", 6) == 0)                  section = 1;
            else if (strncmp(line, "[TACTICAL]", 10) == 0)         section = 2;
            else if (strncmp(line, "[OBSTACLES]", 11) == 0)        section = 3;
            else if (strncmp(line, "[VEGETATION]", 12) == 0)       section = 4;
            else if (strncmp(line, "[TACTICAL_SYMBOLS]", 18) == 0) section = 5;
            else if (strncmp(line, "[HEIGHTMAP]", 11) == 0)        section = 6;
            else section = 0;
            continue;
        }

        if (section == 1) {
            int tmp_i = 0;
            if (sscanf(line, "format_version=%d", &fmt_ver) == 1) map->format_version = (uint8_t)fmt_ver;
            sscanf(line, "name=%63s", map->name);
            sscanf(line, "half_width_mm=%d", &map->half_width_mm);
            sscanf(line, "half_height_mm=%d", &map->half_height_mm);
            sscanf(line, "season=%15s", map->season);
            sscanf(line, "default_weather=%15s", map->default_weather);
            sscanf(line, "time_of_day=%15s", map->time_of_day);
            sscanf(line, "sky_asset=%63s", map->sky_asset);
            sscanf(line, "ambient_temp_c=%d", &map->ambient_temp_c);
            sscanf(line, "ice_thickness_mm=%d", &map->ice_thickness_mm);
            sscanf(line, "wind_speed_mm_s=%d", &map->wind_speed_mm_s);
            sscanf(line, "wind_direction_u16=%d", &map->wind_direction_u16);
            if (sscanf(line, "ground_wetness_pct=%d", &tmp_i) == 1)     map->ground_wetness_pct = (uint8_t)tmp_i;
            if (sscanf(line, "fog_density_pct=%d", &tmp_i) == 1)        map->fog_density_pct = (uint8_t)tmp_i;
            if (sscanf(line, "slope_max_drivable_deg=%d", &tmp_i) == 1) map->slope_max_drivable_deg = (uint8_t)tmp_i;
            if (sscanf(line, "slope_rollover_deg=%d", &tmp_i) == 1)     map->slope_rollover_deg = (uint8_t)tmp_i;
            if (sscanf(line, "slope_slip_deg=%d", &tmp_i) == 1)         map->slope_slip_deg = (uint8_t)tmp_i;
        } else if (section == 2) {
            int id_tmp = 0;
            sscanf(line, "BASE_ALPHA=%d,%d,%d,%d", &map->base_alpha.min_x, &map->base_alpha.min_y, &map->base_alpha.max_x, &map->base_alpha.max_y);
            sscanf(line, "BASE_BRAVO=%d,%d,%d,%d", &map->base_bravo.min_x, &map->base_bravo.min_y, &map->base_bravo.max_x, &map->base_bravo.max_y);
            sscanf(line, "SPAWN_ALPHA=%d,%d,%d", &map->spawn_alpha.x, &map->spawn_alpha.y, &map->spawn_alpha_yaw);
            sscanf(line, "SPAWN_BRAVO=%d,%d,%d", &map->spawn_bravo.x, &map->spawn_bravo.y, &map->spawn_bravo_yaw);
            sscanf(line, "CAPTURE_POINT=%d,%d,%d,%u", &id_tmp, &map->capture_pos.x, &map->capture_pos.y, &map->capture_radius_mm);
        } else if (section == 3 && map->obstacle_count < MAX_OBSTACLES) {
            int sec = 0, cx = 0, cy = 0, w = 0, l = 0, h = 0, yaw = 0, arm = 0, dest = 1, st = 0, hp_pct = 100, delay = 2;
            char asset[48] = {0};
            if (sscanf(line, "%d,%47[^,],%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d",
                       &sec, asset, &cx, &cy, &w, &l, &h, &yaw, &arm, &dest, &st, &hp_pct, &delay) >= 10) {
                const EnvObjectSpec *spec = env_catalog_find(&map->env_catalog, asset);
                if (w <= 0 && spec) w = spec->footprint_width_mm;
                if (l <= 0 && spec) l = spec->footprint_length_mm;
                MapObstacle *ob = &map->obstacles[map->obstacle_count++];
                ob->sector_id = (uint8_t)sec;
                snprintf(ob->asset_id, sizeof(ob->asset_id), "%s", asset);
                ob->center = (Vec2i){ cx, cy };
                ob->width_mm = w; ob->length_mm = l; ob->height_mm = h; ob->yaw_u16 = yaw;
                ob->wall_armor_mm = arm; ob->destructible = (dest != 0);
                ob->state = (uint8_t)st; ob->health_pct = (uint8_t)hp_pct;
                ob->ruins_spawn_delay_sec = (uint8_t)delay;
                int32_t base_hp = spec ? spec->structural_hp : 450;
                ob->hp_remaining = (base_hp * ob->health_pct) / 100;
                ob->box = (ObstacleBox){ cx - w / 2, cy - l / 2, cx + w / 2, cy + l / 2 };
            }
        } else if (section == 4 && map->cover_count < MAX_COVER_ZONES) {
            char asset[48] = {0};
            int cx = 0, cy = 0, dens = 80;
            uint32_t rad = 0, seed = 0;
            if (sscanf(line, "%47[^,],%d,%d,%u,%d,%u", asset, &cx, &cy, &rad, &dens, &seed) >= 5) {
                CoverZone *cz = &map->covers[map->cover_count++];
                snprintf(cz->asset_id, sizeof(cz->asset_id), "%s", asset);
                cz->center = (Vec2i){ cx, cy };
                cz->radius_mm = rad; cz->density_pct = (uint8_t)dens; cz->seed = seed;
            }
        } else if (section == 5 && map->symbol_count < MAX_TAC_SYMBOLS) {
            int sec = 0, cx = 0, cy = 0, yaw = 0, tm = 0;
            uint32_t rad = 0;
            char sym[48] = {0};
            if (sscanf(line, "%d,%47[^,],%d,%d,%u,%d,%d", &sec, sym, &cx, &cy, &rad, &yaw, &tm) >= 6) {
                TacticalSymbol *ts = &map->symbols[map->symbol_count++];
                ts->sector_id = (uint8_t)sec;
                snprintf(ts->symbol_id, sizeof(ts->symbol_id), "%s", sym);
                ts->center = (Vec2i){ cx, cy };
                ts->radius_mm = rad; ts->yaw_u16 = yaw; ts->team_id = (uint8_t)tm;
            }
        } else if (section == 6) {
            if (strncmp(line, "step_mm=", 8) == 0)   sscanf(line, "step_mm=%d", &map->hm_step_mm);
            else if (strncmp(line, "cols=", 5) == 0) sscanf(line, "cols=%hu", &map->hm_cols);
            else if (strncmp(line, "rows=", 5) == 0) sscanf(line, "rows=%hu", &map->hm_rows);
            else {
                char *ptr = line;
                while (*ptr && hm_idx < MAX_HEIGHT_NODES) {
                    char *endp = NULL;
                    long val = strtol(ptr, &endp, 10);
                    if (endp == ptr) break;
                    map->hm_data[hm_idx++] = (int32_t)val;
                    ptr = endp;
                }
            }
        }
    }
    fclose(f);

    if (fmt_ver != 2) {
        fprintf(stderr, "[MAP] Error: %s has unsupported format_version=%d, expected 2\n", icmap_path, fmt_ver);
        return false;
    }

    char mask_path[256];
    snprintf(mask_path, sizeof(mask_path), "%s/surface_mask.bin", dir_path);
    FILE *mf = fopen(mask_path, "rb");
    if (mf) {
        char magic[4] = {0};
        uint32_t cols = 0, rows = 0, step = 0;
        if (fread(magic, 1, 4, mf) == 4 && memcmp(magic, "ICSM", 4) == 0 &&
            fread(&cols, 4, 1, mf) == 1 && fread(&rows, 4, 1, mf) == 1 && fread(&step, 4, 1, mf) == 1) {
            uint32_t total = cols * rows;
            if (total <= MAX_MASK_CELLS && fread(map->mask_data, 1, total, mf) == total) {
                map->mask_cols = (uint16_t)cols;
                map->mask_rows = (uint16_t)rows;
                map->mask_step_mm = (int32_t)step;
            }
        }
        fclose(mf);
    }

    map_rebuild_sector_index(map);
    map_expand_vegetation_trees(map);

    printf("[MAP] Loaded v2 '%s' (%dx%d m | Obstacles:%u | Trees:%u | Symbols:%u | HM:%ux%u | Mask:%ux%u | Specs:%u)\n",
           map->name, (map->half_width_mm * 2) / METER_MM, (map->half_height_mm * 2) / METER_MM,
           map->obstacle_count, map->gen_tree_count, map->symbol_count,
           map->hm_cols, map->hm_rows, map->mask_cols, map->mask_rows, map->env_catalog.count);
    return true;
}

#endif // IRONCORE_MAP_DATA_H
