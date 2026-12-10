/**
 * @file scenario_loader.c
 * @brief Парсер INI-файла сценария сражения для выделенного сервера.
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
    memmove(s, p, len + 1);
}

void scenario_load_defaults(BattleScenario *sc) {
    memset(sc, 0, sizeof(BattleScenario));
    snprintf(sc->name, sizeof(sc->name), "Default_Endless_Battle");
    sc->mode = SCENARIO_MODE_ENDLESS;
    snprintf(sc->map_bundle, sizeof(sc->map_bundle), "assets/maps/River_Salient4");
    sc->use_utc_time = true;
    sc->fixed_hour = 12;
    snprintf(sc->weather_mode, sizeof(sc->weather_mode), "DYNAMIC");
    sc->friendly_fire = true;
    snprintf(sc->db_driver, sizeof(sc->db_driver), "SQLITE");
    snprintf(sc->db_conn_str, sizeof(sc->db_conn_str), "server/data/ironcore.db");
}

bool scenario_load_from_ini(BattleScenario *sc, const char *ini_path) {
    scenario_load_defaults(sc);
    FILE *f = fopen(ini_path, "r");
    if (!f) return false;

    char line[256];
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

        if (strcmp(k, "name") == 0) snprintf(sc->name, sizeof(sc->name), "%s", v);
        else if (strcmp(k, "map_bundle") == 0) snprintf(sc->map_bundle, sizeof(sc->map_bundle), "%s", v);
        else if (strcmp(k, "mode") == 0) {
            if (strcmp(v, "CAPTURE") == 0) sc->mode = SCENARIO_MODE_CAPTURE;
            else if (strcmp(v, "ASSAULT") == 0) sc->mode = SCENARIO_MODE_ASSAULT;
            else if (strcmp(v, "ANNIHILATION") == 0) sc->mode = SCENARIO_MODE_ANNIHILATION;
            else sc->mode = SCENARIO_MODE_ENDLESS;
        } else if (strcmp(k, "time_mode") == 0) {
            sc->use_utc_time = (strcmp(v, "UTC") == 0);
        } else if (strcmp(k, "fixed_hour") == 0) {
            sc->fixed_hour = (uint8_t)(atoi(v) % 24);
        } else if (strcmp(k, "weather_mode") == 0) {
            snprintf(sc->weather_mode, sizeof(sc->weather_mode), "%s", v);
        } else if (strcmp(k, "time_limit_sec") == 0) {
            sc->time_limit_sec = (uint32_t)strtoul(v, NULL, 10);
        } else if (strcmp(k, "score_limit") == 0) {
            sc->score_limit = (uint32_t)strtoul(v, NULL, 10);
        } else if (strcmp(k, "victory_bonus_pts") == 0) {
            sc->victory_bonus_pts = (uint32_t)strtoul(v, NULL, 10);
        } else if (strcmp(k, "friendly_fire") == 0) {
            sc->friendly_fire = (atoi(v) != 0);
        } else if (strcmp(k, "driver") == 0) {
          snprintf(sc->db_driver, sizeof(sc->db_driver), "%s", v);
        } else if (strcmp(k, "conn_str") == 0) {
          snprintf(sc->db_conn_str, sizeof(sc->db_conn_str), "%s", v);
        }
    }
    fclose(f);
    return true;
}
