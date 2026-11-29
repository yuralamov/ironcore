#ifndef IRONCORE_GAME_TYPES_H
#define IRONCORE_GAME_TYPES_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    VEHICLE_LIGHT_BASE = 1, // Базовая стартовая легкая машина
    VEHICLE_MEDIUM_BASE,
    VEHICLE_HEAVY_BASE
} VehicleClass;

typedef enum {
    MOD_NONE = 0,
    MOD_GUN,
    MOD_ENGINE,
    MOD_ARMOR,
    MOD_OPTICS
} ModuleSlot;

// Уровни/статус модулей на конкретной машине (0 - базовый/не установлен, 1..N - уровень)
typedef struct {
    uint8_t gun_level;
    uint8_t engine_level;
    uint8_t armor_level;
    uint8_t optics_level;
} VehicleModules;

// Единица бронетехники (может быть продана игроку или сдана в утиль)
typedef struct {
    uint32_t vehicle_id;
    uint8_t owner_id;       // Текущий владелец
    VehicleClass vclass;
    VehicleModules modules;
    uint32_t scrap_value;   // Награда за сдачу в утиль
    uint32_t market_price;  // Цена продажи другому игроку
    bool is_active;
} Vehicle;

// Постоянный профиль экипажа игрока (не зависит от числа членов экипажа и смены машин)
typedef struct {
    uint8_t player_id;
    uint32_t xp;            // Общий опыт (может уменьшаться при штрафах за тимкилл)
    uint8_t commander_lvl;  // Обзор, координация, бонус к опыту
    uint8_t gunner_lvl;     // Наведение и точность
    uint8_t driver_lvl;     // Подвижность, маневренность, ремонт/тяга
} CrewProfile;

#endif // IRONCORE_GAME_TYPES_H
