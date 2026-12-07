/**
 * @file map_data.h
 * @brief Топография поля боя: рельеф высот, типы грунтов, водные преграды,
 * лесные массивы, капитальные здания и зоны тыловых баз команд.
 */

#ifndef IRONCORE_MAP_DATA_H
#define IRONCORE_MAP_DATA_H

#include <stdint.h>
#include <stdbool.h>
#include "fixed_math.h"
#include "game_types.h"

#define MAX_OBSTACLES     32
#define MAX_COVER_ZONES   16
#define MAX_SURFACE_ZONES 24

/** @brief Классификация поверхности и водных преград */
typedef enum {
    SURFACE_PLOWED_FIELD = 1, // Пашня / целина (база: 70% скорости)
    SURFACE_ASPHALT      = 2, // Асфальтовое шоссе (100% скорости)
    SURFACE_DIRT_ROAD    = 3, // Грунтовая дорога (85% скорости)
    SURFACE_SWAMP        = 4, // Болото (25% скорости, риск увязнуть)
    SURFACE_SHALLOW_FORD = 5, // Мелководный брод (45% скорости, проходим)
    SURFACE_DEEP_WATER   = 6  // Глубокая вода (нужен модуль ОПВТ)
} SurfaceType;

/** @brief Прямоугольная зона грунта или водной преграды */
typedef struct {
    SurfaceType type;
    ObstacleBox area;
} SurfaceZone;

/** @brief Зона лесного массива (дает бонус маскировки) */
typedef struct {
    Vec2i center;
    uint32_t radius_mm;
    uint8_t concealment_pct;
} CoverZone;

/** @brief Полная структура боевой локации */
typedef struct {
    int32_t half_width_mm;
    int32_t half_height_mm;
    ObstacleBox base_alpha; // Тыловая база/ангар команды Alpha (Запад)
    ObstacleBox base_bravo; // Тыловая база/ангар команды Bravo (Восток)
    uint8_t obstacle_count;
    ObstacleBox obstacles[MAX_OBSTACLES];
    uint8_t cover_count;
    CoverZone covers[MAX_COVER_ZONES];
    uint8_t surface_count;
    SurfaceZone surfaces[MAX_SURFACE_ZONES];
} BattleMap;

/** @brief Проверка попадания точки внутрь прямоугольной области */
static inline bool box_contains_point(const ObstacleBox *b, Vec2i p) {
    return (p.x >= b->min_x && p.x <= b->max_x &&
            p.y >= b->min_y && p.y <= b->max_y);
}

/** @brief Проверка, находится ли машина на своей тыловой базе (для ремонта и пополнения БК) */
static inline bool map_is_in_friendly_base(const BattleMap *map, uint8_t team_id, Vec2i pos) {
    if (team_id == TEAM_ALPHA) return box_contains_point(&map->base_alpha, pos);
    if (team_id == TEAM_BRAVO) return box_contains_point(&map->base_bravo, pos);
    return false;
}

/** @brief Проверка пересечения отрезка [p1, p2] с прямоугольником box (метод Liang-Barsky) */
static inline bool line_intersects_box(Vec2i p1, Vec2i p2, const ObstacleBox *box) {
    int64_t t0 = 0, t1 = 1048576; // 1.0 в формате 20.20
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
            if (p[i] < 0) {
                if (r > t1) return false;
                if (r > t0) t0 = r;
            } else {
                if (r < t0) return false;
                if (r < t1) t1 = r;
            }
        }
    }
    return t0 <= t1;
}

/** @brief Проверка прямой видимости между двумя точками (не перекрыта ли зданиями) */
static inline bool map_has_line_of_sight(const BattleMap *map, Vec2i a, Vec2i b) {
    for (uint8_t i = 0; i < map->obstacle_count; i++) {
        if (line_intersects_box(a, b, &map->obstacles[i])) return false;
    }
    return true;
}

/** @brief Проверка столкновения круга (танка) со зданиями и границами карты */
static inline bool map_check_collision(const BattleMap *map, Vec2i pos, int32_t radius_mm) {
    if (pos.x - radius_mm < -map->half_width_mm || pos.x + radius_mm > map->half_width_mm ||
        pos.y - radius_mm < -map->half_height_mm || pos.y + radius_mm > map->half_height_mm) {
        return true;
    }
    for (uint8_t i = 0; i < map->obstacle_count; i++) {
        const ObstacleBox *b = &map->obstacles[i];
        int32_t cx = (pos.x < b->min_x) ? b->min_x : ((pos.x > b->max_x) ? b->max_x : pos.x);
        int32_t cy = (pos.y < b->min_y) ? b->min_y : ((pos.y > b->max_y) ? b->max_y : pos.y);
        int64_t dx = (int64_t)pos.x - cx;
        int64_t dy = (int64_t)pos.y - cy;
        if (dx * dx + dy * dy < (int64_t)radius_mm * radius_mm) return true;
    }
    return false;
}

/** @brief Бонус маскировки от лесных массивов (%) */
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

/** @brief Высота рельефа над уровнем моря в миллиметрах */
static inline int32_t map_get_elevation_mm(const BattleMap *map, Vec2i pos) {
    (void)map;
    // Полотно шоссе (y = -12..+12 м) идет по насыпи/мосту на ровной отметке +0.1 м
    if (pos.y >= -12 * METER_MM && pos.y <= 12 * METER_MM) {
        return 100;
    }

    int32_t h_mm = 0;

    // 1. Центральный тактический холм (смещен севернее дороги, чтобы не перекрывать шоссе)
    int64_t d_hill = vec2i_dist_sq(pos, (Vec2i){ 0, 140 * METER_MM });
    if (d_hill < (int64_t)(115 * METER_MM) * (115 * METER_MM)) {
        h_mm += 14000 - (int32_t)(isqrt64((uint64_t)d_hill) / 8);
    }

    // 2. Юго-западная гряда (высота до +10 м)
    int64_t d_ridge = vec2i_dist_sq(pos, (Vec2i){ -260 * METER_MM, -160 * METER_MM });
    if (d_ridge < (int64_t)(130 * METER_MM) * (130 * METER_MM)) {
        h_mm += 10000 - (int32_t)(isqrt64((uint64_t)d_ridge) / 13);
    }

    // 3. Русло реки на востоке (x = 220..260 м): глубокое (-1.8 м), брод (y = -40..+40 м) мелкий (-0.6 м)
    if (pos.x >= 220 * METER_MM && pos.x <= 260 * METER_MM) {
        int32_t depth = (pos.y >= -40 * METER_MM && pos.y <= 40 * METER_MM) ? -600 : -1800;
        h_mm += depth;
    }

    return h_mm;
}

/** @brief Тип грунта под точкой pos */
static inline SurfaceType map_get_surface_at(const BattleMap *map, Vec2i pos) {
    SurfaceType current = SURFACE_PLOWED_FIELD;
    for (uint8_t i = 0; i < map->surface_count; i++) {
        if (box_contains_point(&map->surfaces[i].area, pos)) {
            current = map->surfaces[i].type;
        }
    }
    return current;
}

/** @brief Итоговый коэффициент подвижности от грунта, леса и уклона (%) */
static inline int32_t map_get_mobility_factor_pct(const BattleMap *map, Vec2i pos, int32_t heading_yaw, int32_t speed_mm_s) {
    SurfaceType surf = map_get_surface_at(map, pos);
    int32_t factor = 70;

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

/** @brief Инициализация стандартной карты локации с тыловыми базами Alpha и Bravo */
static inline void map_init_default(BattleMap *map) {
    map->half_width_mm = 600 * METER_MM;
    map->half_height_mm = 400 * METER_MM;

    // Тыловые базы команд (ремонт, дозаправка и пополнение БК в бою)
    map->base_alpha = (ObstacleBox){ -580 * METER_MM, -60 * METER_MM, -500 * METER_MM, 60 * METER_MM };
    map->base_bravo = (ObstacleBox){  500 * METER_MM, -60 * METER_MM,  580 * METER_MM, 60 * METER_MM };

    map->obstacle_count = 4;
    map->obstacles[0] = (ObstacleBox){ -90 * METER_MM,  40 * METER_MM, -50 * METER_MM, 110 * METER_MM };
    map->obstacles[1] = (ObstacleBox){  60 * METER_MM, -100 * METER_MM, 110 * METER_MM, -40 * METER_MM };
    map->obstacles[2] = (ObstacleBox){ -30 * METER_MM, -200 * METER_MM,  20 * METER_MM, -150 * METER_MM };
    map->obstacles[3] = (ObstacleBox){ 130 * METER_MM,  130 * METER_MM, 180 * METER_MM, 190 * METER_MM };

    map->cover_count = 3;
    map->covers[0] = (CoverZone){ { -220 * METER_MM,  140 * METER_MM }, 75 * METER_MM, 45 };
    map->covers[1] = (CoverZone){ {   40 * METER_MM,  210 * METER_MM }, 85 * METER_MM, 50 };
    map->covers[2] = (CoverZone){ { -180 * METER_MM, -120 * METER_MM }, 65 * METER_MM, 40 };

    map->surface_count = 4;
    map->surfaces[0] = (SurfaceZone){ SURFACE_ASPHALT,      { -600 * METER_MM, -12 * METER_MM,  600 * METER_MM,  12 * METER_MM } };
    map->surfaces[1] = (SurfaceZone){ SURFACE_DEEP_WATER,   {  220 * METER_MM, -400 * METER_MM, 260 * METER_MM, 400 * METER_MM } };
    map->surfaces[2] = (SurfaceZone){ SURFACE_SHALLOW_FORD, {  215 * METER_MM, -40 * METER_MM,  265 * METER_MM,  40 * METER_MM } };
    map->surfaces[3] = (SurfaceZone){ SURFACE_SWAMP,        { -320 * METER_MM, -280 * METER_MM, -120 * METER_MM, -150 * METER_MM } };
}

#endif // IRONCORE_MAP_DATA_H
