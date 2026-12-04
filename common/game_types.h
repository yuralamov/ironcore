#ifndef IRONCORE_GAME_TYPES_H
#define IRONCORE_GAME_TYPES_H

#include <stdint.h>
#include <stdbool.h>

// Перечисления классов техники
typedef enum {
    VCLASS_LIGHT_TANK  = 1, // Легкий танк / бронеавтомобиль (ЛТ)
    VCLASS_MEDIUM_TANK = 2, // Средний танк (СТ)
    VCLASS_HEAVY_TANK  = 3, // Тяжелый танк (ТТ)
    VCLASS_SPG         = 4, // Самоходная артустановка / ПТ-САУ (САУ)
    VCLASS_SPAAG       = 5, // Зенитная самоходная установка (ЗСУ)
    VCLASS_TOWED_GUN   = 6  // Буксируемая пушка / гаубица на тягаче
} VehicleClass;

// 4 функциональных поста экипажа (Командир = сам игрок)
typedef enum {
    POST_COMMANDER = 0,
    POST_GUNNER,
    POST_LOADER,
    POST_DRIVER,
    POST_COUNT
} CrewPostType;

// Состояние одного поста в бою
typedef struct {
    uint8_t health;         // 0..100 (0 для командира = танк потерян)
    uint8_t efficiency;     // 0..100 (падает при контузии и совмещении постов)
    bool is_reassigned;     // true, если пост занят другим членом экипажа
} CrewPostState;

// Постоянный профиль экипажа игрока в ангаре
typedef struct {
    uint8_t player_id;
    uint32_t xp;
    uint8_t commander_lvl;
    uint8_t gunner_lvl;
    uint8_t loader_lvl;
    uint8_t driver_lvl;
    uint8_t medical_status; // 0..100% (процент восстановления здоровья в ангаре)
} CrewProfile;

// Установленные на машину модули
typedef struct {
    uint8_t gun_id;
    uint8_t engine_id;
    uint8_t suspension_id;
    uint8_t optics_id;
    uint8_t radio_id;
    uint8_t special_id;     // ДЗ, КАЗ, РЭБ, дрон, масксеть и т.д.
} VehicleModules;

// Единица бронетехники игрока
typedef struct {
    uint32_t vehicle_id;
    uint8_t owner_id;
    VehicleClass vclass;
    VehicleModules modules;
    uint16_t current_mass_kg;
    uint16_t max_payload_kg;
    uint16_t power_used_w;
    uint16_t power_supply_w;
    uint8_t condition;      // 0..100% технической исправности (для допуска из ангара)
    uint32_t scrap_value;
    uint32_t market_price;
} Vehicle;

#endif // IRONCORE_GAME_TYPES_H
