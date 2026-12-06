/**
 * @file config_loader.c
 * @brief Парсер INI-конфигурации управления и файлов локализации интерфейса.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "config_loader.h"

static void trim_whitespace(char *s) {
    char *p = s;
    int l = (int)strlen(p);
    while (l > 0 && isspace((unsigned char)p[l - 1])) p[--l] = 0;
    while (*p && isspace((unsigned char)*p)) ++p, --l;
    memmove(s, p, l + 1);
}

static int parse_raylib_key(const char *val) {
    if (!val || val[0] == '\0') return KEY_NULL;
    if (strlen(val) == 1) {
        char c = (char)toupper((unsigned char)val[0]);
        if (c >= 'A' && c <= 'Z') return KEY_A + (c - 'A');
        if (c >= '0' && c <= '9') return KEY_ZERO + (c - '0');
    }
    if (strcmp(val, "SPACE") == 0) return KEY_SPACE;
    if (strcmp(val, "ENTER") == 0) return KEY_ENTER;
    if (strcmp(val, "LEFT") == 0)  return KEY_LEFT;
    if (strcmp(val, "RIGHT") == 0) return KEY_RIGHT;
    if (strcmp(val, "UP") == 0)    return KEY_UP;
    if (strcmp(val, "DOWN") == 0)  return KEY_DOWN;
    if (strcmp(val, "TAB") == 0)   return KEY_TAB;
    if (strcmp(val, "ESC") == 0)   return KEY_ESCAPE;
    return KEY_NULL;
}

void config_load_defaults(ClientConfig *cfg) {
    memset(cfg, 0, sizeof(ClientConfig));
    snprintf(cfg->language, sizeof(cfg->language), "en");

    cfg->keys[ACT_THROTTLE_UP]   = KEY_W;
    cfg->keys[ACT_THROTTLE_DOWN] = KEY_S;
    cfg->keys[ACT_STEER_LEFT]    = KEY_A;
    cfg->keys[ACT_STEER_RIGHT]   = KEY_D;
    cfg->keys[ACT_TURRET_LEFT]   = KEY_LEFT;
    cfg->keys[ACT_TURRET_RIGHT]  = KEY_RIGHT;
    cfg->keys[ACT_FIRE_MAIN]     = KEY_SPACE;
    cfg->keys[ACT_FIRE_MG]       = KEY_V;
    cfg->keys[ACT_SHELL_AP]      = KEY_ONE;
    cfg->keys[ACT_SHELL_HE]      = KEY_TWO;
    cfg->keys[ACT_SHELL_SMOKE]   = KEY_THREE;
    cfg->keys[ACT_SMOKE_GRENADE] = KEY_X;
    cfg->keys[ACT_TOGGLE_HATCH]  = KEY_E;
    cfg->keys[ACT_TOGGLE_CAMO]   = KEY_C;
    cfg->keys[ACT_TOGGLE_ENGINE] = KEY_R;
    cfg->keys[ACT_TOGGLE_THERMAL]= KEY_T;
    cfg->keys[ACT_TOGGLE_RADIO]  = KEY_U;
    cfg->keys[ACT_SELF_REPAIR]   = KEY_H;
    cfg->keys[ACT_ASSIST_ALLY]   = KEY_F;
    cfg->keys[ACT_WINCH_PULL]    = KEY_G;
    cfg->keys[ACT_BASE_RESUPPLY] = KEY_Y;
    cfg->keys[ACT_RETURN_HANGAR] = KEY_B;
    cfg->keys[ACT_GUN_UP]        = KEY_UP;
    cfg->keys[ACT_GUN_DOWN]      = KEY_DOWN;

    snprintf(cfg->str_hull, sizeof(cfg->str_hull), "Hull");
    snprintf(cfg->str_crew, sizeof(cfg->str_crew), "Crew");
    snprintf(cfg->str_bank, sizeof(cfg->str_bank), "Bank");
    snprintf(cfg->str_fuel, sizeof(cfg->str_fuel), "Fuel");
    snprintf(cfg->str_speed, sizeof(cfg->str_speed), "Speed");
    snprintf(cfg->str_surface, sizeof(cfg->str_surface), "Surface");
    snprintf(cfg->str_time, sizeof(cfg->str_time), "Time");
    snprintf(cfg->str_weather, sizeof(cfg->str_weather), "Weather");
    snprintf(cfg->str_battery, sizeof(cfg->str_battery), "Batt");
    snprintf(cfg->str_thermal, sizeof(cfg->str_thermal), "Therm");
    snprintf(cfg->str_radio, sizeof(cfg->str_radio), "Radio");
    snprintf(cfg->str_hangar_title, sizeof(cfg->str_hangar_title), "IRONCORE HANGAR");
    snprintf(cfg->str_deploy_btn, sizeof(cfg->str_deploy_btn), "PRESS [ENTER] TO DEPLOY INTO BATTLE");
}

static void load_language_file(ClientConfig *cfg, const char *lang_code) {
    char path[64];
    snprintf(path, sizeof(path), "client/lang/%s.ini", lang_code);
    FILE *f = fopen(path, "r");
    if (!f) return;

    char line[128];
    while (fgets(line, sizeof(line), f)) {
        trim_whitespace(line);
        if (line[0] == '#' || line[0] == '\0') continue;
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        char *k = line;
        char *v = eq + 1;
        trim_whitespace(k);
        trim_whitespace(v);

        if (strcmp(k, "HUD_HULL") == 0) snprintf(cfg->str_hull, sizeof(cfg->str_hull), "%s", v);
        else if (strcmp(k, "HUD_CREW") == 0) snprintf(cfg->str_crew, sizeof(cfg->str_crew), "%s", v);
        else if (strcmp(k, "HUD_BANK") == 0) snprintf(cfg->str_bank, sizeof(cfg->str_bank), "%s", v);
        else if (strcmp(k, "HUD_FUEL") == 0) snprintf(cfg->str_fuel, sizeof(cfg->str_fuel), "%s", v);
        else if (strcmp(k, "HUD_SPEED") == 0) snprintf(cfg->str_speed, sizeof(cfg->str_speed), "%s", v);
        else if (strcmp(k, "HUD_SURFACE") == 0) snprintf(cfg->str_surface, sizeof(cfg->str_surface), "%s", v);
        else if (strcmp(k, "HUD_TIME") == 0) snprintf(cfg->str_time, sizeof(cfg->str_time), "%s", v);
        else if (strcmp(k, "HUD_WEATHER") == 0) snprintf(cfg->str_weather, sizeof(cfg->str_weather), "%s", v);
        else if (strcmp(k, "HUD_BATTERY") == 0) snprintf(cfg->str_battery, sizeof(cfg->str_battery), "%s", v);
        else if (strcmp(k, "HUD_THERMAL") == 0) snprintf(cfg->str_thermal, sizeof(cfg->str_thermal), "%s", v);
        else if (strcmp(k, "HUD_RADIO") == 0) snprintf(cfg->str_radio, sizeof(cfg->str_radio), "%s", v);
        else if (strcmp(k, "HUD_HANGAR_TITLE") == 0) snprintf(cfg->str_hangar_title, sizeof(cfg->str_hangar_title), "%s", v);
        else if (strcmp(k, "HUD_DEPLOY_BTN") == 0) snprintf(cfg->str_deploy_btn, sizeof(cfg->str_deploy_btn), "%s", v);
    }
    fclose(f);
}

bool config_load_from_file(ClientConfig *cfg, const char *ini_path) {
    config_load_defaults(cfg);
    FILE *f = fopen(ini_path, "r");
    if (!f) return false;

    char line[128];
    while (fgets(line, sizeof(line), f)) {
        trim_whitespace(line);
        if (line[0] == '#' || line[0] == '\0') continue;
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        char *k = line;
        char *v = eq + 1;
        trim_whitespace(k);
        trim_whitespace(v);

        if (strcmp(k, "LANGUAGE") == 0) {
            snprintf(cfg->language, sizeof(cfg->language), "%s", v);
            load_language_file(cfg, cfg->language);
            continue;
        }

        int key_code = parse_raylib_key(v);
        if (key_code == KEY_NULL) continue;

        if (strcmp(k, "ACTION_THROTTLE_UP") == 0) cfg->keys[ACT_THROTTLE_UP] = key_code;
        else if (strcmp(k, "ACTION_THROTTLE_DOWN") == 0) cfg->keys[ACT_THROTTLE_DOWN] = key_code;
        else if (strcmp(k, "ACTION_STEER_LEFT") == 0) cfg->keys[ACT_STEER_LEFT] = key_code;
        else if (strcmp(k, "ACTION_STEER_RIGHT") == 0) cfg->keys[ACT_STEER_RIGHT] = key_code;
        else if (strcmp(k, "ACTION_TURRET_LEFT") == 0) cfg->keys[ACT_TURRET_LEFT] = key_code;
        else if (strcmp(k, "ACTION_TURRET_RIGHT") == 0) cfg->keys[ACT_TURRET_RIGHT] = key_code;
        else if (strcmp(k, "ACTION_FIRE_MAIN") == 0) cfg->keys[ACT_FIRE_MAIN] = key_code;
        else if (strcmp(k, "ACTION_FIRE_MG") == 0) cfg->keys[ACT_FIRE_MG] = key_code;
        else if (strcmp(k, "ACTION_SHELL_AP") == 0) cfg->keys[ACT_SHELL_AP] = key_code;
        else if (strcmp(k, "ACTION_SHELL_HE") == 0) cfg->keys[ACT_SHELL_HE] = key_code;
        else if (strcmp(k, "ACTION_SHELL_SMOKE") == 0) cfg->keys[ACT_SHELL_SMOKE] = key_code;
        else if (strcmp(k, "ACTION_SMOKE_GRENADE") == 0) cfg->keys[ACT_SMOKE_GRENADE] = key_code;
        else if (strcmp(k, "ACTION_TOGGLE_HATCH") == 0) cfg->keys[ACT_TOGGLE_HATCH] = key_code;
        else if (strcmp(k, "ACTION_TOGGLE_CAMO") == 0) cfg->keys[ACT_TOGGLE_CAMO] = key_code;
        else if (strcmp(k, "ACTION_TOGGLE_ENGINE") == 0) cfg->keys[ACT_TOGGLE_ENGINE] = key_code;
        else if (strcmp(k, "ACTION_TOGGLE_THERMAL") == 0) cfg->keys[ACT_TOGGLE_THERMAL] = key_code;
        else if (strcmp(k, "ACTION_TOGGLE_RADIO") == 0) cfg->keys[ACT_TOGGLE_RADIO] = key_code;
        else if (strcmp(k, "ACTION_SELF_REPAIR") == 0) cfg->keys[ACT_SELF_REPAIR] = key_code;
        else if (strcmp(k, "ACTION_ASSIST_ALLY") == 0) cfg->keys[ACT_ASSIST_ALLY] = key_code;
        else if (strcmp(k, "ACTION_WINCH_PULL") == 0) cfg->keys[ACT_WINCH_PULL] = key_code;
        else if (strcmp(k, "ACTION_BASE_RESUPPLY") == 0) cfg->keys[ACT_BASE_RESUPPLY] = key_code;
        else if (strcmp(k, "ACTION_RETURN_HANGAR") == 0) cfg->keys[ACT_RETURN_HANGAR] = key_code;
        else if (strcmp(k, "ACTION_GUN_UP") == 0) cfg->keys[ACT_GUN_UP] = key_code;
        else if (strcmp(k, "ACTION_GUN_DOWN") == 0) cfg->keys[ACT_GUN_DOWN] = key_code;
    }
    fclose(f);
    return true;
}

const char *config_key_name(int key_code) {
    static char buf[8][16];
    static int idx = 0;
    char *out = buf[idx];
    idx = (idx + 1) % 8;

    if (key_code >= KEY_A && key_code <= KEY_Z) {
        snprintf(out, 16, "%c", 'A' + (key_code - KEY_A));
        return out;
    }
    if (key_code >= KEY_ZERO && key_code <= KEY_NINE) {
        snprintf(out, 16, "%c", '0' + (key_code - KEY_ZERO));
        return out;
    }
    if (key_code == KEY_SPACE)  return "SPACE";
    if (key_code == KEY_ENTER)  return "ENTER";
    if (key_code == KEY_LEFT)   return "LEFT";
    if (key_code == KEY_RIGHT)  return "RIGHT";
    if (key_code == KEY_UP)     return "UP";
    if (key_code == KEY_DOWN)   return "DOWN";
    if (key_code == KEY_TAB)    return "TAB";
    if (key_code == KEY_ESCAPE) return "ESC";
    return "?";
}
