/**
 * @file scenario_loader.h
 * @brief Загрузчик конфигурации сценария сражения (server/data/battle.ini).
 */

#ifndef IRONCORE_SCENARIO_LOADER_H
#define IRONCORE_SCENARIO_LOADER_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    SCENARIO_MODE_ENDLESS      = 0, // Вечный бой без ограничений
    SCENARIO_MODE_CAPTURE      = 1, // Захват контрольной точки (на будущее)
    SCENARIO_MODE_ASSAULT      = 2, // Штурм базы противника (на будущее)
    SCENARIO_MODE_ANNIHILATION = 3  // Уничтожение заданного числа техники (на будущее)
} ScenarioMode;

typedef struct {
    char name[64];
    ScenarioMode mode;
    char map_bundle[256];

    bool use_utc_time;
    uint8_t fixed_hour;
    char weather_mode[16];

    uint32_t time_limit_sec;
    uint32_t score_limit;
    uint32_t victory_bonus_pts;
    bool friendly_fire;
    
    char db_driver[16];
    char db_conn_str[256];
} BattleScenario;

void scenario_load_defaults(BattleScenario *sc);
bool scenario_load_from_ini(BattleScenario *sc, const char *ini_path);

#endif // IRONCORE_SCENARIO_LOADER_H
