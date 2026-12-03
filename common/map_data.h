#ifndef IRONCORE_MAP_DATA_H
#define IRONCORE_MAP_DATA_H

#include <stdint.h>
#include <stdbool.h>
#include "fixed_math.h"

#define MAX_OBSTACLES 32
#define MAX_COVER_ZONES 16

// Жесткое непроходимое укрытие (здание, скала), перекрывающее обзор
typedef struct {
    int32_t min_x;
    int32_t min_y;
    int32_t max_x;
    int32_t max_y;
} ObstacleBox;

// Зона маскировки (лес, кустарник) - проходима, снижает дальность обнаружения
typedef struct {
    Vec2i center;
    uint32_t radius_mm;
    uint8_t camo_bonus_pct; // На сколько % снижается дальность обнаружения (например, 40%)
} CoverZone;

typedef struct {
    int32_t half_width_mm;
    int32_t half_height_mm;
    uint8_t obstacle_count;
    ObstacleBox obstacles[MAX_OBSTACLES];
    uint8_t cover_count;
    CoverZone covers[MAX_COVER_ZONES];
    uint8_t surface_count;
    SurfaceZone surfaces[MAX_SURFACE_ZONES];
} BattleMap;

// Векторное произведение (ориентация трех точек) для проверки пересечения отрезков
static inline int64_t cross_product(Vec2i a, Vec2i b, Vec2i c) {
    return ((int64_t)b.x - a.x) * ((int64_t)c.y - a.y) -
           ((int64_t)b.y - a.y) * ((int64_t)c.x - a.x);
}

// Проверка, лежат ли точки на одной прямой в пределах отрезка
static inline bool on_segment(Vec2i p, Vec2i q, Vec2i r) {
    int32_t min_x = (p.x < r.x) ? p.x : r.x;
    int32_t max_x = (p.x > r.x) ? p.x : r.x;
    int32_t min_y = (p.y < r.y) ? p.y : r.y;
    int32_t max_y = (p.y > r.y) ? p.y : r.y;
    return (q.x >= min_x && q.x <= max_x && q.y >= min_y && q.y <= max_y);
}

// Детерминированная проверка пересечения двух отрезков p1-q1 и p2-q2
static inline bool segments_intersect(Vec2i p1, Vec2i q1, Vec2i p2, Vec2i q2) {
    int64_t o1 = cross_product(p1, q1, p2);
    int64_t o2 = cross_product(p1, q1, q2);
    int64_t o3 = cross_product(p2, q2, p1);
    int64_t o4 = cross_product(p2, q2, q1);

    if (((o1 > 0 && o2 < 0) || (o1 < 0 && o2 > 0)) &&
        ((o3 > 0 && o4 < 0) || (o3 < 0 && o4 > 0))) {
        return true;
    }
    if (o1 == 0 && on_segment(p1, p2, q1)) return true;
    if (o2 == 0 && on_segment(p1, q2, q1)) return true;
    if (o3 == 0 && on_segment(p2, p1, q2)) return true;
    if (o4 == 0 && on_segment(p2, q1, q2)) return true;
    return false;
}

// Проверка: перекрывает ли прямоугольник box луч взгляда от a до b
static inline bool line_intersects_box(Vec2i a, Vec2i b, const ObstacleBox *box) {
    // Быстрая проверка AABB (если оба конца по одну сторону от коробки - пересечения нет)
    if ((a.x < box->min_x && b.x < box->min_x) || (a.x > box->max_x && b.x > box->max_x) ||
        (a.y < box->min_y && b.y < box->min_y) || (a.y > box->max_y && b.y > box->max_y)) {
        return false;
    }

    Vec2i c1 = { box->min_x, box->min_y };
    Vec2i c2 = { box->max_x, box->min_y };
    Vec2i c3 = { box->max_x, box->max_y };
    Vec2i c4 = { box->min_x, box->max_y };

    if (segments_intersect(a, b, c1, c2)) return true;
    if (segments_intersect(a, b, c2, c3)) return true;
    if (segments_intersect(a, b, c3, c4)) return true;
    if (segments_intersect(a, b, c4, c1)) return true;
    return false;
}

// Проверка прямой видимости между точками a и b с учетом всех зданий на карте
static inline bool map_has_line_of_sight(const BattleMap *map, Vec2i a, Vec2i b) {
    for (uint8_t i = 0; i < map->obstacle_count; i++) {
        if (line_intersects_box(a, b, &map->obstacles[i])) {
            return false;
        }
    }
    return true;
}

// Проверка столкновения танка (с радиусом корпусa radius_mm) с препятствиями и границами карты
static inline bool map_check_collision(const BattleMap *map, Vec2i pos, int32_t radius_mm) {
    if (pos.x - radius_mm < -map->half_width_mm || pos.x + radius_mm > map->half_width_mm ||
        pos.y - radius_mm < -map->half_height_mm || pos.y + radius_mm > map->half_height_mm) {
        return true;
    }
    for (uint8_t i = 0; i < map->obstacle_count; i++) {
        const ObstacleBox *b = &map->obstacles[i];
        if (pos.x + radius_mm > b->min_x && pos.x - radius_mm < b->max_x &&
            pos.y + radius_mm > b->min_y && pos.y - radius_mm < b->max_y) {
            return true;
        }
    }
    return false;
}

// Получение бонуса маскировки (в %) от лесных зон в текущей позиции танка
static inline uint8_t map_get_cover_bonus(const BattleMap *map, Vec2i pos) {
    uint8_t best_bonus = 0;
    for (uint8_t i = 0; i < map->cover_count; i++) {
        uint64_t r = map->covers[i].radius_mm;
        if (vec2i_dist_sq(pos, map->covers[i].center) <= r * r) {
            if (map->covers[i].camo_bonus_pct > best_bonus) {
                best_bonus = map->covers[i].camo_bonus_pct;
            }
        }
    }
    return best_bonus;
}

// Инициализация тестовой тактической карты (деревня в центре + лесные массивы)
static inline void map_init_default(BattleMap *map) {
    map->half_width_mm = 600 * METER_MM;
    map->half_height_mm = 400 * METER_MM;

    // 3 здания в центре (перекрывают обзор и блокируют проезд)
    map->obstacle_count = 3;
    map->obstacles[0] = (ObstacleBox){ -40 * METER_MM, -30 * METER_MM,  40 * METER_MM,  30 * METER_MM }; // Центральный ангар
    map->obstacles[1] = (ObstacleBox){ -180 * METER_MM, 90 * METER_MM, -110 * METER_MM, 150 * METER_MM }; // Северный склад
    map->obstacles[2] = (ObstacleBox){  110 * METER_MM,-150 * METER_MM, 180 * METER_MM, -90 * METER_MM }; // Южный дот

    // 2 лесных массива (снижают заметность на 40%)
    map->cover_count = 2;
    map->covers[0] = (CoverZone){ .center = { -160 * METER_MM, -110 * METER_MM }, .radius_mm = 85 * METER_MM, .camo_bonus_pct = 40 };
    map->covers[1] = (CoverZone){ .center = {  160 * METER_MM,  110 * METER_MM }, .radius_mm = 85 * METER_MM, .camo_bonus_pct = 40 };
    
    // Разметка грунтов и водных преград
    map->surface_count = 4;
    // 0: Главная асфальтовая трасса с запада на восток (ширина 24 м)
    map->surfaces[0] = (SurfaceZone){ SURFACE_ASPHALT, { -600 * METER_MM, -12 * METER_MM, 600 * METER_MM, 12 * METER_MM } };
    // 1: Река с севера на юг в восточной части карты (x = 220..260 м)
    map->surfaces[1] = (SurfaceZone){ SURFACE_DEEP_WATER, { 220 * METER_MM, -400 * METER_MM, 260 * METER_MM, 400 * METER_MM } };
    // 2: Мелководный брод через реку (y = -40..+40 м поверх реки)
    map->surfaces[2] = (SurfaceZone){ SURFACE_SHALLOW_FORD, { 215 * METER_MM, -40 * METER_MM, 265 * METER_MM, 40 * METER_MM } };
    // 3: Болото на юго-западе карты
    map->surfaces[3] = (SurfaceZone){ SURFACE_SWAMP, { -320 * METER_MM, -280 * METER_MM, -120 * METER_MM, -150 * METER_MM } };
}

// Получить высоту точки (Z в мм) над уровнем моря на основе рельефа карты
// В центре карты (0, 0) - господствующая высота (+25 метров), к краям плавный спуск
static inline int32_t map_get_elevation_mm(const BattleMap *map, Vec2i pos) {
    (void)map;
    uint32_t dist_m = vec2i_dist((Vec2i){0, 0}, pos) / METER_MM;
    if (dist_m >= 350) return 0;
    // Плавный холм высотой 25 000 мм (25 м) радиусом 350 м
    return (int32_t)(((350 - dist_m) * 25000) / 350);
}

// Получить тип грунта в текущей позиции танка (приоритет у более специфических зон сверху вниз)
static inline SurfaceType map_get_surface_at(const BattleMap *map, Vec2i pos) {
    SurfaceType current = SURFACE_PLOWED_FIELD;
    for (uint8_t i = 0; i < map->surface_count; i++) {
        const ObstacleBox *b = &map->surfaces[i].area;
        if (pos.x >= b->min_x && pos.x <= b->max_x &&
            pos.y >= b->min_y && pos.y <= b->max_y) {
            current = map->surfaces[i].type;
        }
    }
    return current;
}

// Коэффициент скорости от грунта, леса и уклона (в процентах: 25..125)
static inline int32_t map_get_mobility_factor_pct(const BattleMap *map, Vec2i pos, int32_t heading_yaw, int32_t speed_mm_s) {
    SurfaceType surf = map_get_surface_at(map, pos);
    int32_t factor = 70; // Пашня по умолчанию

    if (surf == SURFACE_ASPHALT)           factor = 100;
    else if (surf == SURFACE_DIRT_ROAD)    factor = 85;
    else if (surf == SURFACE_SHALLOW_FORD) factor = 45;
    else if (surf == SURFACE_SWAMP)        factor = 25;
    else if (surf == SURFACE_DEEP_WATER)   factor = 35; // Под водой с ОПВТ

    // Влияние лесного массива
    if (map_get_cover_bonus(map, pos) > 0) {
        factor -= 20;
    }

    // Влияние уклона местности
    if (speed_mm_s != 0) {
        int32_t dir = (speed_mm_s > 0) ? heading_yaw : angle_norm(heading_yaw + ANGLE_HALF);
        Vec2i ahead = {
            .x = pos.x + ((5000 * fixed_cos(dir)) >> TRIG_SHIFT),
            .y = pos.y + ((5000 * fixed_sin(dir)) >> TRIG_SHIFT)
        };
        int32_t dz = map_get_elevation_mm(map, ahead) - map_get_elevation_mm(map, pos);
        int32_t slope_penalty = (dz * 100) / 5000;
        factor -= slope_penalty * 2;
    }

    if (factor < 20) factor = 20;
    if (factor > 125) factor = 125;
    return factor;
}

#define MAX_SURFACE_ZONES 24

typedef enum {
    SURFACE_PLOWED_FIELD = 1, // Пашня / целина (база: 70% скорости)
    SURFACE_ASPHALT      = 2, // Асфальт / шоссе (100% скорости)
    SURFACE_DIRT_ROAD    = 3, // Грунтовая дорога (85% скорости)
    SURFACE_SWAMP        = 4, // Болото (25% скорости, риск увязнуть)
    SURFACE_SHALLOW_FORD = 5, // Брод / мелководье (45% скорости, проходим)
    SURFACE_DEEP_WATER   = 6  // Глубокая вода (нужен ОПВТ / амфибия)
} SurfaceType;

typedef struct {
    SurfaceType type;
    ObstacleBox area; // Прямоугольник зоны грунта/воды на карте
} SurfaceZone;

#endif // IRONCORE_MAP_DATA_H
