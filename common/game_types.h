/**
 * @file game_types.h
 * @brief Базовые типы данных, идентификаторы команд и классификация бронетехники IronCore.
 */

#ifndef IRONCORE_GAME_TYPES_H
#define IRONCORE_GAME_TYPES_H

#include <stdint.h>

/** @brief Стороны конфликта в игровой сессии */
typedef enum {
    TEAM_NONE  = 0,
    TEAM_ALPHA = 1, // Западная группировка (база на западе карты)
    TEAM_BRAVO = 2  // Восточная группировка (база на востоке карты)
} TeamId;

/** @brief Тактическая классификация техники (определяет условный знак на планшете) */
typedef enum {
    VCLASS_LIGHT_TANK  = 1, // Легкий танк / бронеавтомобиль (ЛТ)
    VCLASS_MEDIUM_TANK = 2, // Средний танк (СТ)
    VCLASS_HEAVY_TANK  = 3, // Тяжелый танк (ТТ)
    VCLASS_SPG         = 4, // Самоходная артустановка / ПТ-САУ (САУ)
    VCLASS_SPAAG       = 5, // Зенитная самоходная установка (ЗСУ)
    VCLASS_TOWED_GUN   = 6  // Буксируемое орудие / гаубица на тягаче (ПТО)
} VehicleClass;

#endif // IRONCORE_GAME_TYPES_H
