//
// @file config_loader.h
// @brief Загрузчик пользовательских привязок клавиш (controls.ini) и словарей локализации (lang/*.ini).
//

#ifndef IRONCORE_CONFIG_LOADER_H
#define IRONCORE_CONFIG_LOADER_H

#include <raylib.h>

typedef enum {
    ACT_THROTTLE_UP = 0,
    ACT_THROTTLE_DOWN,
    ACT_STEER_LEFT,
    ACT_STEER_RIGHT,
    ACT_TURRET_LEFT,
    ACT_TURRET_RIGHT,
    ACT_FIRE_MAIN,
    ACT_FIRE_MG,
    ACT_SHELL_AP,
    ACT_SHELL_HE,
    ACT_SHELL_SMOKE,
    ACT_SMOKE_GRENADE,
    ACT_TOGGLE_HATCH,
    ACT_TOGGLE_CAMO,
    ACT_TOGGLE_ENGINE,
    ACT_TOGGLE_THERMAL,
    ACT_TOGGLE_RADIO,
    ACT_SELF_REPAIR,
    ACT_ASSIST_ALLY,
    ACT_WINCH_PULL,
    ACT_BASE_RESUPPLY,
    ACT_RETURN_HANGAR,
    ACT_GUN_UP,
    ACT_GUN_DOWN,
    ACT_COUNT
} GameAction;

typedef struct {
    int keys[ACT_COUNT];
    char language[8];
    char str_hull[32];
    char str_crew[32];
    char str_bank[32];
    char str_fuel[32];
    char str_speed[32];
    char str_surface[32];
    char str_time[32];
    char str_weather[32];
    char str_battery[32];
    char str_thermal[32];
    char str_radio[32];
    char str_hangar_title[48];
    char str_deploy_btn[64];
} ClientConfig;

void config_load_defaults(ClientConfig *cfg);
bool config_load_from_file(ClientConfig *cfg, const char *ini_path);

const char *config_key_name(int key_code);

#endif // IRONCORE_CONFIG_LOADER_H
