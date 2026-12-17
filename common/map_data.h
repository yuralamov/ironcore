/**
 * @file map_data.h
 * @brief Топография поля боя: сетка высот HEIGHTMAP, бинарная маска грунтов ICSM,
 * ориентированные препятствия, леса, тактические зоны и загрузчик бандлов .icmap.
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

#define MAX_OBSTACLES     1024
#define MAX_COVER_ZONES   64
#define MAX_SURFACE_ZONES 32
#define MAX_HEIGHT_NODES  16384 // До 128x128 узлов высот
#define MAX_MASK_CELLS    262144 // До 512x512 ячеек маски грунтов (400x400 = 160000)

typedef enum {
    SURFACE_PLOWED_FIELD = 1,
    SURFACE_ASPHALT      = 2,
    SURFACE_DIRT_ROAD    = 3,
    SURFACE_SWAMP        = 4,
    SURFACE_SHALLOW_FORD = 5,
    SURFACE_DEEP_WATER   = 6,
    SURFACE_CONCRETE     = 7,
    SURFACE_GRAVEL       = 8,
    SURFACE_TYPE_COUNT   = 9
} SurfaceType;

typedef enum {
    SOUND_SOFT      = 0,
    SOUND_ASPHALT   = 1,
    SOUND_DIRT      = 2,
    SOUND_MUD       = 3,
    SOUND_WATER     = 4,
    SOUND_SUBMERGED = 5,
    SOUND_HARD      = 6, // Гулко по бетону
    SOUND_CRUNCH    = 7  // Хруст щебня
} SurfaceSoundType;

typedef struct {
    int32_t speed_pct;       // Коэффициент скорости (100 = 1.00)
    int32_t grip_pct;        // Коэффициент сцепления с дорогой
    uint8_t dust_pct;        // Интенсивность пыли (0..100)
    uint8_t audio_radius_pct;// Множитель слышимости хода (100 = 1.00)
    SurfaceSoundType sound;  // Тембр звука ходовой части
} SurfacePhysicsSpec;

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
        [SURFACE_GRAVEL]       = {  65,  70, 90, 120, SOUND_CRUNCH }
    };
    if (surf < 1 || surf >= SURFACE_TYPE_COUNT) return table[SURFACE_PLOWED_FIELD];
    return table[surf];
}


typedef struct {
    SurfaceType type;
    ObstacleBox area;
} SurfaceZone;

typedef struct {
    Vec2i center;
    uint32_t radius_mm;
    uint8_t concealment_pct;
} CoverZone;

typedef struct {
    char name[64];
    int32_t half_width_mm;
    int32_t half_height_mm;
    ObstacleBox base_alpha;
    ObstacleBox base_bravo;
    Vec2i spawn_alpha;
    int32_t spawn_alpha_yaw;
    Vec2i spawn_bravo;
    int32_t spawn_bravo_yaw;
    Vec2i capture_pos;
    uint32_t capture_radius_mm;

    uint16_t obstacle_count;
    ObstacleBox obstacles[MAX_OBSTACLES];
    uint8_t cover_count;
    CoverZone covers[MAX_COVER_ZONES];
    uint8_t surface_count;
    SurfaceZone surfaces[MAX_SURFACE_ZONES];

    // Сетка высот из [HEIGHTMAP]
    uint16_t hm_cols;
    uint16_t hm_rows;
    int32_t hm_step_mm;
    int32_t hm_data[MAX_HEIGHT_NODES];

    // Бинарная маска грунтов из surface_mask.bin (ICSM)
    uint16_t mask_cols;
    uint16_t mask_rows;
    uint8_t mask_data[MAX_MASK_CELLS];
} BattleMap;

static inline bool box_contains_point(const ObstacleBox *b, Vec2i p) {
    return (p.x >= b->min_x && p.x <= b->max_x &&
            p.y >= b->min_y && p.y <= b->max_y);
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
        if (p[i] == 0) {
            if (q[i] < 0) return false;
        } else {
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
    for (uint16_t i = 0; i < map->obstacle_count; i++) {
        const ObstacleBox *ob = &map->obstacles[i];
        if (ob->max_x < min_x || ob->min_x > max_x || ob->max_y < min_y || ob->min_y > max_y) continue;
        if (line_intersects_box(a, b, ob)) return false;
    }
    return true;
}

static inline bool map_check_collision(const BattleMap *map, Vec2i pos, int32_t radius_mm) {
    if (pos.x - radius_mm < -map->half_width_mm || pos.x + radius_mm > map->half_width_mm ||
        pos.y - radius_mm < -map->half_height_mm || pos.y + radius_mm > map->half_height_mm) {
        return true;
    }
    for (uint16_t i = 0; i < map->obstacle_count; i++) {
        const ObstacleBox *b = &map->obstacles[i];
        if (b->max_x < pos.x - radius_mm || b->min_x > pos.x + radius_mm ||
            b->max_y < pos.y - radius_mm || b->min_y > pos.y + radius_mm) continue;
        int32_t cx = (pos.x < b->min_x) ? b->min_x : ((pos.x > b->max_x) ? b->max_x : pos.x);
        int32_t cy = (pos.y < b->min_y) ? b->min_y : ((pos.y > b->max_y) ? b->max_y : pos.y);
        int64_t dx = (int64_t)pos.x - cx, dy = (int64_t)pos.y - cy;
        if (dx * dx + dy * dy < (int64_t)radius_mm * radius_mm) return true;
    }
    return false;
}

static inline uint8_t map_get_cover_bonus(const BattleMap *map, Vec2i pos) {
    uint8_t best = 0;
    for (uint8_t i = 0; i < map->cover_count; i++) {
        uint64_t r = map->covers[i].radius_mm;
        if (vec2i_dist_sq(pos, map->covers[i].center) <= r * r) {
            if (map->covers[i].concealment_pct > best) best = map->covers[i].concealment_pct;
        }
    }
    return best;
}

static inline int32_t map_get_elevation_mm(const BattleMap *map, Vec2i pos) {
    if (map->hm_cols >= 2 && map->hm_rows >= 2 && map->hm_step_mm > 0) {
        int64_t rel_x = (int64_t)pos.x + map->half_width_mm;
        int64_t rel_y = (int64_t)map->half_height_mm - pos.y; // Строка 0 = Север (+Y)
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
        if (val >= SURFACE_PLOWED_FIELD && val <= SURFACE_GRAVEL) return (SurfaceType)val;
    }

    int32_t elev = map_get_elevation_mm(map, pos);
    if (elev < -1200) return SURFACE_DEEP_WATER;
    if (elev < 0)     return SURFACE_SHALLOW_FORD;
    return SURFACE_PLOWED_FIELD;
}

static inline int32_t map_get_mobility_factor_pct(const BattleMap *map, Vec2i pos, int32_t heading_yaw, int32_t speed_mm_s) {
    SurfaceType surf = map_get_surface_at(map, pos);
    int32_t factor = map_get_surface_physics(surf).speed_pct;

    if (surf == SURFACE_ASPHALT)           factor = 100;
    else if (surf == SURFACE_DIRT_ROAD)    factor = 85;
    else if (surf == SURFACE_SHALLOW_FORD) factor = 45;
    else if (surf == SURFACE_SWAMP)        factor = 25;
    else if (surf == SURFACE_DEEP_WATER)   factor = 35;

    if (map_get_cover_bonus(map, pos) > 0) factor -= 20;

    if (speed_mm_s != 0) {
        int32_t dir = (speed_mm_s > 0) ? heading_yaw : angle_norm(heading_yaw + ANGLE_HALF);
        Vec2i ahead = {
            .x = pos.x + ((5000 * fixed_cos(dir)) >> TRIG_SHIFT),
            .y = pos.y + ((5000 * fixed_sin(dir)) >> TRIG_SHIFT)
        };
        int32_t dz = map_get_elevation_mm(map, ahead) - map_get_elevation_mm(map, pos);
        factor -= ((dz * 100) / 5000) * 2;
    }

    if (factor < 20) factor = 20;
    if (factor > 125) factor = 125;
    return factor;
}

static inline void map_init_default(BattleMap *map) {
    memset(map, 0, sizeof(BattleMap));
    snprintf(map->name, sizeof(map->name), "Default_Training_Ground");
    map->half_width_mm = 600 * METER_MM;
    map->half_height_mm = 400 * METER_MM;
    map->base_alpha = (ObstacleBox){ -580 * METER_MM, -60 * METER_MM, -500 * METER_MM, 60 * METER_MM };
    map->base_bravo = (ObstacleBox){  500 * METER_MM, -60 * METER_MM,  580 * METER_MM, 60 * METER_MM };
    map->spawn_alpha = (Vec2i){ -480 * METER_MM, 0 };
    map->spawn_bravo = (Vec2i){  480 * METER_MM, 0 };
    map->spawn_bravo_yaw = ANGLE_HALF;
    map->capture_radius_mm = 50 * METER_MM;
}

/** @brief Однопроходный загрузчик бандла карты из ironcore_editor (map.icmap + surface_mask.bin) */
static inline bool map_load_bundle(BattleMap *map, const char *dir_path) {
    map_init_default(map);

    char icmap_path[256];
    snprintf(icmap_path, sizeof(icmap_path), "%s/map.icmap", dir_path);
    FILE *f = fopen(icmap_path, "r");
    if (!f) {
        fprintf(stderr, "[MAP] Warning: Cannot open %s, using fallback map.\n", icmap_path);
        return false;
    }

    char line[4096];
    int section = 0; // 1=META, 2=TACTICAL, 3=OBSTACLES, 4=VEGETATION, 5=HEIGHTMAP
    uint32_t hm_idx = 0;

    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
        if (line[0] == '[') {
            if (strncmp(line, "[META]", 6) == 0)            section = 1;
            else if (strncmp(line, "[TACTICAL]", 10) == 0)   section = 2;
            else if (strncmp(line, "[OBSTACLES]", 11) == 0)  section = 3;
            else if (strncmp(line, "[VEGETATION]", 12) == 0) section = 4;
            else if (strncmp(line, "[HEIGHTMAP]", 11) == 0)  section = 5;
            else section = 0;
            continue;
        }

        if (section == 1) {
            sscanf(line, "name=%63s", map->name);
            sscanf(line, "half_width_mm=%d", &map->half_width_mm);
            sscanf(line, "half_height_mm=%d", &map->half_height_mm);
        } else if (section == 2) {
            int id_tmp = 0;
            sscanf(line, "BASE_ALPHA=%d,%d,%d,%d", &map->base_alpha.min_x, &map->base_alpha.min_y, &map->base_alpha.max_x, &map->base_alpha.max_y);
            sscanf(line, "BASE_BRAVO=%d,%d,%d,%d", &map->base_bravo.min_x, &map->base_bravo.min_y, &map->base_bravo.max_x, &map->base_bravo.max_y);
            sscanf(line, "SPAWN_ALPHA=%d,%d,%d", &map->spawn_alpha.x, &map->spawn_alpha.y, &map->spawn_alpha_yaw);
            sscanf(line, "SPAWN_BRAVO=%d,%d,%d", &map->spawn_bravo.x, &map->spawn_bravo.y, &map->spawn_bravo_yaw);
            sscanf(line, "CAPTURE_POINT=%d,%d,%d,%u", &id_tmp, &map->capture_pos.x, &map->capture_pos.y, &map->capture_radius_mm);
        } else if (section == 3 && map->obstacle_count < MAX_OBSTACLES) {
            int sec_id = 0, cx = 0, cy = 0, w = 0, l = 0, h = 0, yaw = 0, arm = 0, dest = 0;
            char asset[32] = {0};
            if (sscanf(line, "%d,%31[^,],%d,%d,%d,%d,%d,%d,%d,%d", &sec_id, asset, &cx, &cy, &w, &l, &h, &yaw, &arm, &dest) >= 8) {
                map->obstacles[map->obstacle_count++] = (ObstacleBox){
                    cx - w / 2, cy - l / 2, cx + w / 2, cy + l / 2
                };
            }
        } else if (section == 4 && map->cover_count < MAX_COVER_ZONES) {
            char asset[32] = {0};
            int cx = 0, cy = 0, conc = 50, dens = 80;
            uint32_t rad = 0;
            if (sscanf(line, "%31[^,],%d,%d,%u,%d,%d", asset, &cx, &cy, &rad, &conc, &dens) >= 5) {
                map->covers[map->cover_count++] = (CoverZone){ {cx, cy}, rad, (uint8_t)conc };
            }
        } else if (section == 5) {
            if (strncmp(line, "step_mm=", 8) == 0)      sscanf(line, "step_mm=%d", &map->hm_step_mm);
            else if (strncmp(line, "cols=", 5) == 0)    sscanf(line, "cols=%hu", &map->hm_cols);
            else if (strncmp(line, "rows=", 5) == 0)    sscanf(line, "rows=%hu", &map->hm_rows);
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

    // Чтение бинарной маски грунтов surface_mask.bin (формат ICSM: 4b magic + 4b cols + 4b rows)
    char mask_path[256];
    snprintf(mask_path, sizeof(mask_path), "%s/surface_mask.bin", dir_path);
    FILE *mf = fopen(mask_path, "rb");
    if (mf) {
        char magic[4] = {0};
        uint32_t cols = 0, rows = 0;
        if (fread(magic, 1, 4, mf) == 4 && memcmp(magic, "ICSM", 4) == 0 &&
            fread(&cols, 4, 1, mf) == 1 && fread(&rows, 4, 1, mf) == 1) {
            uint32_t total = cols * rows;
            if (total <= MAX_MASK_CELLS && fread(map->mask_data, 1, total, mf) == total) {
                map->mask_cols = (uint16_t)cols;
                map->mask_rows = (uint16_t)rows;
            }
        }
        fclose(mf);
    }

    printf("[MAP] Loaded '%s' (%dx%d km | Obstacles:%u | Forests:%u | HM:%ux%u | Mask:%ux%u)\n",
           map->name, (map->half_width_mm * 2) / METER_MM, (map->half_height_mm * 2) / METER_MM,
           map->obstacle_count, map->cover_count, map->hm_cols, map->hm_rows, map->mask_cols, map->mask_rows);
    return true;
}

/** @brief Выбор случайной безопасной точки выезда внутри тыловой базы команды (без домов и деревьев) */
static inline Vec2i map_pick_base_spawn(const BattleMap *map, uint8_t team_id, uint32_t *rng_seed) {
    const ObstacleBox *base = (team_id == TEAM_ALPHA) ? &map->base_alpha : &map->base_bravo;
    int32_t margin = 5000; // Отступ 5 м от границ базы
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

#endif // IRONCORE_MAP_DATA_H
