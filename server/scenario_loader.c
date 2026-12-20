/**
 * @file scenario_loader.c
 * @brief Парсер INI-конфигурации службы сервера (./etc/server.ini).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "scenario_loader.h"

static void trim_str(char *s) {
    char *p = s;
    int len = (int)strlen(p);
    while (len > 0 && isspace((unsigned char)p[len - 1])) p[--len] = 0;
    while (*p && isspace((unsigned char)*p)) ++p, --len;
    memmove(s, p, (size_t)len + 1);
}

void scenario_load_defaults(BattleScenario *sc) {
	snprintf(sc->scenarios_file, sizeof(sc->scenarios_file), "./etc/battle.ini");
    memset(sc, 0, sizeof(BattleScenario));
    snprintf(sc->etc_dir, sizeof(sc->etc_dir), "./etc");
    snprintf(sc->dev_assets_dir, sizeof(sc->dev_assets_dir), "../ironcore_data/ironcore_assets");
    snprintf(sc->cache_dir, sizeof(sc->cache_dir), "./var/cache/assets");
    snprintf(sc->log_dir, sizeof(sc->log_dir), "./var/log");
    snprintf(sc->log_file, sizeof(sc->log_file), "server.log");

    snprintf(sc->bind_host, sizeof(sc->bind_host), "0.0.0.0");
    sc->port = 7777;
    sc->cdn_url[0] = '\0';

    snprintf(sc->name, sizeof(sc->name), "Default_Endless_Battle");
    sc->mode = SCENARIO_MODE_ENDLESS;
    snprintf(sc->map_bundle, sizeof(sc->map_bundle), "maps/Edenbridge");
    sc->use_utc_time = true;
    sc->fixed_hour = 12;
    snprintf(sc->weather_mode, sizeof(sc->weather_mode), "DYNAMIC");
    sc->friendly_fire = true;

    snprintf(sc->db_driver, sizeof(sc->db_driver), "SQLITE");
    snprintf(sc->db_conn_str, sizeof(sc->db_conn_str), "./var/db/ironcore.db");

    snprintf(sc->log_min_level, sizeof(sc->log_min_level), "INFO");
    sc->log_max_file_size_mb = 5;
    sc->log_max_backup_files = 5;
}

bool scenario_load_from_ini(BattleScenario *sc, const char *ini_path) {
    scenario_load_defaults(sc);
    FILE *f = fopen(ini_path, "r");
    if (!f) return false;

    char line[384];
    while (fgets(line, sizeof(line), f)) {
        trim_str(line);
        if (line[0] == '#' || line[0] == '[' || line[0] == '\0') continue;
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        char *k = line;
        char *v = eq + 1;
        trim_str(k);
        trim_str(v);

        if (strcmp(k, "etc_dir") == 0)               snprintf(sc->etc_dir, sizeof(sc->etc_dir), "%s", v);
        else if (strcmp(k, "dev_assets_dir") == 0)   snprintf(sc->dev_assets_dir, sizeof(sc->dev_assets_dir), "%s", v);
        else if (strcmp(k, "cache_dir") == 0)        snprintf(sc->cache_dir, sizeof(sc->cache_dir), "%s", v);
        else if (strcmp(k, "log_dir") == 0)          snprintf(sc->log_dir, sizeof(sc->log_dir), "%s", v);
        else if (strcmp(k, "log_file") == 0)         snprintf(sc->log_file, sizeof(sc->log_file), "%s", v);
        else if (strcmp(k, "bind_host") == 0)        snprintf(sc->bind_host, sizeof(sc->bind_host), "%s", v);
        else if (strcmp(k, "port") == 0)             sc->port = (uint16_t)atoi(v);
        else if (strcmp(k, "cdn_url") == 0)          snprintf(sc->cdn_url, sizeof(sc->cdn_url), "%s", v);
        else if (strcmp(k, "name") == 0)             snprintf(sc->name, sizeof(sc->name), "%s", v);
        else if (strcmp(k, "map_bundle") == 0)       snprintf(sc->map_bundle, sizeof(sc->map_bundle), "%s", v);
        else if (strcmp(k, "mode") == 0) {
            if (strcmp(v, "CAPTURE") == 0)           sc->mode = SCENARIO_MODE_CAPTURE;
            else if (strcmp(v, "ASSAULT") == 0)      sc->mode = SCENARIO_MODE_ASSAULT;
            else if (strcmp(v, "ANNIHILATION") == 0) sc->mode = SCENARIO_MODE_ANNIHILATION;
            else                                     sc->mode = SCENARIO_MODE_ENDLESS;
        }
        else if (strcmp(k, "time_mode") == 0)        sc->use_utc_time = (strcmp(v, "UTC") == 0);
        else if (strcmp(k, "fixed_hour") == 0)       sc->fixed_hour = (uint8_t)(atoi(v) % 24);
        else if (strcmp(k, "weather_mode") == 0)     snprintf(sc->weather_mode, sizeof(sc->weather_mode), "%s", v);
        else if (strcmp(k, "time_limit_sec") == 0)   sc->time_limit_sec = (uint32_t)strtoul(v, NULL, 10);
        else if (strcmp(k, "score_limit") == 0)      sc->score_limit = (uint32_t)strtoul(v, NULL, 10);
        else if (strcmp(k, "victory_bonus_pts") == 0) sc->victory_bonus_pts = (uint32_t)strtoul(v, NULL, 10);
        else if (strcmp(k, "friendly_fire") == 0)    sc->friendly_fire = (atoi(v) != 0);
        else if (strcmp(k, "driver") == 0)           snprintf(sc->db_driver, sizeof(sc->db_driver), "%s", v);
        else if (strcmp(k, "conn_str") == 0)         snprintf(sc->db_conn_str, sizeof(sc->db_conn_str), "%s", v);
        else if (strcmp(k, "min_level") == 0)        snprintf(sc->log_min_level, sizeof(sc->log_min_level), "%s", v);
        else if (strcmp(k, "max_file_size_mb") == 0) sc->log_max_file_size_mb = (uint32_t)strtoul(v, NULL, 10);
        else if (strcmp(k, "max_backup_files") == 0) sc->log_max_backup_files = (uint32_t)strtoul(v, NULL, 10);
        else if (strcmp(k, "scenarios_file") == 0) snprintf(sc->scenarios_file, sizeof(sc->scenarios_file), "%s", v);
    }
    fclose(f);
    return true;
}

bool scenario_load_catalog(BattleScenario *sc, const char *battle_ini_path) {
    FILE *f = fopen(battle_ini_path, "r");
    if (!f) return false;

    sc->scenario_count = 0;
    ScenarioEntry *cur = NULL;
    char line[384];

    while (fgets(line, sizeof(line), f)) {
        trim_str(line);
        if (line[0] == '#' || line[0] == '\0') continue;
        if (line[0] == '[') {
            if (strncmp(line, "[SCENARIO:", 10) == 0 && sc->scenario_count < MAX_SCENARIOS) {
                char *end = strchr(line + 10, ']');
                if (end) *end = '\0';
                cur = &sc->scenarios[sc->scenario_count++];
                memset(cur, 0, sizeof(*cur));
                snprintf(cur->id, sizeof(cur->id), "%s", line + 10);
                cur->use_utc_time = true;
                cur->fixed_hour = 14;
                cur->friendly_fire = true;
            } else {
                cur = NULL;
            }
            continue;
        }
        if (!cur) continue;
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        char *k = line, *v = eq + 1;
        trim_str(k);
        trim_str(v);

        if (strcmp(k, "name") == 0)                  snprintf(cur->name, sizeof(cur->name), "%s", v);
        else if (strcmp(k, "map_bundle") == 0)       snprintf(cur->map_bundle, sizeof(cur->map_bundle), "%s", v);
        else if (strcmp(k, "time_mode") == 0)        cur->use_utc_time = (strcmp(v, "UTC") == 0);
        else if (strcmp(k, "fixed_hour") == 0)       cur->fixed_hour = (uint8_t)(atoi(v) % 24);
        else if (strcmp(k, "weather_mode") == 0)     snprintf(cur->weather_mode, sizeof(cur->weather_mode), "%s", v);
        else if (strcmp(k, "time_limit_sec") == 0)   cur->time_limit_sec = (uint32_t)strtoul(v, NULL, 10);
        else if (strcmp(k, "score_limit") == 0)      cur->score_limit = (uint32_t)strtoul(v, NULL, 10);
        else if (strcmp(k, "victory_bonus_pts") == 0) cur->victory_bonus_pts = (uint32_t)strtoul(v, NULL, 10);
        else if (strcmp(k, "friendly_fire") == 0)    cur->friendly_fire = (atoi(v) != 0);
        else if (strcmp(k, "mode") == 0) {
            if (strcmp(v, "CAPTURE") == 0)           cur->mode = SCENARIO_MODE_CAPTURE;
            else if (strcmp(v, "ASSAULT") == 0)      cur->mode = SCENARIO_MODE_ASSAULT;
            else if (strcmp(v, "ANNIHILATION") == 0) cur->mode = SCENARIO_MODE_ANNIHILATION;
            else                                     cur->mode = SCENARIO_MODE_ENDLESS;
        }
    }
    fclose(f);

    if (sc->scenario_count == 0) return false;
    const ScenarioEntry *def = &sc->scenarios[0];
    sc->active_scenario_idx = 0;
    snprintf(sc->name, sizeof(sc->name), "%s", def->name);
    snprintf(sc->map_bundle, sizeof(sc->map_bundle), "%s", def->map_bundle);
    sc->mode = def->mode;
    sc->use_utc_time = def->use_utc_time;
    sc->fixed_hour = def->fixed_hour;
    snprintf(sc->weather_mode, sizeof(sc->weather_mode), "%s", def->weather_mode);
    sc->time_limit_sec = def->time_limit_sec;
    sc->score_limit = def->score_limit;
    sc->victory_bonus_pts = def->victory_bonus_pts;
    sc->friendly_fire = def->friendly_fire;
    return true;
}
