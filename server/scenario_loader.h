/**
 * @file scenario_loader.h
 * @brief Загрузчик конфигурации службы сервера (./etc/server.ini) и каталога сценариев (./etc/battle.ini).
 */

#ifndef IRONCORE_SCENARIO_LOADER_H
#define IRONCORE_SCENARIO_LOADER_H

#include <stdint.h>
#include <stdbool.h>

#define MAX_SCENARIOS 16

typedef enum {
    SCENARIO_MODE_ENDLESS      = 0,
    SCENARIO_MODE_CAPTURE      = 1,
    SCENARIO_MODE_ASSAULT      = 2,
    SCENARIO_MODE_ANNIHILATION = 3
} ScenarioMode;

typedef struct {
    char id[32];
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
} ScenarioEntry;

typedef struct {
    char etc_dir[256];
    char scenarios_file[256];
    char dev_assets_dir[256];
    char cache_dir[256];
    char log_dir[256];
    char log_file[64];

    char bind_host[64];
    uint16_t port;
    char cdn_url[256];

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

    char log_min_level[16];
    uint32_t log_max_file_size_mb;
    uint32_t log_max_backup_files;

    uint8_t scenario_count;
    uint8_t active_scenario_idx;
    ScenarioEntry scenarios[MAX_SCENARIOS];
} BattleScenario;

void scenario_load_defaults(BattleScenario *sc);
bool scenario_load_from_ini(BattleScenario *sc, const char *ini_path);
bool scenario_load_catalog(BattleScenario *sc, const char *battle_ini_path);

#endif // IRONCORE_SCENARIO_LOADER_H
