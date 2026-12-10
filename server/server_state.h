/**
 * @file server_state.h
 * @brief Структуры оперативного состояния мира, игроков, снарядов, дымов и остовов на сервере.
 */

#ifndef IRONCORE_SERVER_STATE_H
#define IRONCORE_SERVER_STATE_H

#include <stdint.h>
#include <stdbool.h>
#include <enet/enet.h>
#include "../common/protocol.h"
#include "../common/fixed_math.h"
#include "../common/map_data.h"
#include "../common/ballistics.h"
#include "../common/crew_sim.h"
#include "../common/catalog.h"
#include "../common/environment.h"
#include "db_interface.h"
#include "scenario_loader.h"

#define MAX_PROJECTILES 128

/** @brief Состояние подключенного игрока на сервере */
typedef struct {
    bool is_connected;
    bool has_reported;
    bool in_battle;
    ENetPeer *peer;
    uint8_t player_id;
    uint8_t team_id;

    Vec2i pos;
    int32_t hull_yaw;
    int32_t turret_yaw;
    int32_t speed_mm_s;
    uint8_t state_flags;
    uint16_t fuel_liters;
    uint8_t condition_pct;
    uint32_t session_score;
    uint32_t last_fire_tick;

    // Античит и физика грунтов
    uint32_t last_report_ms;
    bool is_bogged_down;

    // Расчетные ТТХ и паспорта
    uint32_t base_vision_mm;
    uint32_t radio_range_mm;
    uint16_t max_fuel_liters;
    uint8_t vehicle_class;
    uint8_t drive_type;
    uint16_t battery_ah;
    ArmorProfile armor;
    TankCrewState crew;

    // Текущий боекомплект в бою и сохраненная раскладка в Ангаре
    uint16_t ammo_ap;
    uint16_t ammo_he;
    uint16_t ammo_smoke;
    uint16_t ammo_mg;
    uint8_t smoke_grenades;
    uint16_t cfg_ammo_ap;
    uint16_t cfg_ammo_he;
    uint16_t cfg_ammo_smoke;
    PlayerDbRecord db_profile;
    AssembledTankStats tank_stats;
} ServerPlayer;

/** @brief Активный снаряд или пуля в полете */
typedef struct {
    bool active;
    uint8_t shooter_id;
    uint8_t shooter_team;
    ShellSpec spec;
    Vec2i start_pos;
    Vec2i pos;
    int32_t z_mm;       // Текущая высота снаряда над уровнем моря (мм)
    int32_t vz_mm_s;    // Вертикальная составляющая скорости (мм/с)
    int32_t dir_yaw;
    uint32_t max_dist_mm;
} ActiveProjectile;

/** @brief Активная дымовая завеса на карте */
typedef struct {
    bool active;
    Vec2i pos;
    uint32_t radius_mm;
    uint32_t remaining_ms;
    uint32_t total_ms;
} ActiveSmokeCloud;

/** @brief Дымящийся остов уничтоженной машины (физическое укрытие на 3 минуты) */
typedef struct {
    bool active;
    Vec2i pos;
    int32_t hull_yaw;
    uint8_t vehicle_class;
    uint32_t remaining_ms;
} ActiveWreck;

/** @brief Полный контекст игрового мира сервера */
typedef struct {
    uint32_t current_tick;
    uint32_t battle_seed;
    BattleMap world_map;
    GameCatalog catalog;
    WorldEnvironment env;
    ServerPlayer players[MAX_PLAYERS];
    ActiveProjectile projectiles[MAX_PROJECTILES];
    ActiveSmokeCloud smokes[MAX_SMOKE_CLOUDS];
    ActiveWreck wrecks[MAX_WRECKS];
    BattleScenario scenario;
} ServerWorld;

// Прототипы подсистем сервера
void intel_broadcast_updates(ServerWorld *world);
void combat_spawn_projectile(ServerWorld *world, uint8_t shooter_id, uint8_t shell_type, int32_t aim_yaw, int32_t aim_pitch);
void combat_update_projectiles(ServerWorld *world);
void combat_handle_assist_repair(ServerWorld *world, uint8_t helper_id, uint8_t ally_id);
void combat_handle_self_repair(ServerWorld *world, uint8_t player_id);
void combat_launch_smoke_grenade(ServerWorld *world, uint8_t player_id);
void combat_spawn_wreck(ServerWorld *world, Vec2i pos, int32_t hull_yaw, uint8_t vehicle_class);
bool data_load_chassis(GameCatalog *cat, const char *csv_path);
bool data_load_modules(GameCatalog *cat, const char *csv_path);
void apply_vehicle_config(ServerWorld *world, ServerPlayer *p, uint16_t chassis_id, const uint16_t *mods, uint8_t mod_count);
void hangar_send_sync(ServerPlayer *p, const char *msg);
void hangar_handle_login(ServerWorld *world, ServerPlayer *p, const char *callsign);
void hangar_handle_action(ServerWorld *world, ServerPlayer *p, uint8_t action, uint16_t param);
void hangar_handle_base_resupply(ServerWorld *world, ServerPlayer *p);
void movement_validate_report(ServerWorld *world, ServerPlayer *p, const PacketStateReport *rep, uint32_t now_ms);
void movement_handle_winch_pull(ServerWorld *world, ServerPlayer *p);
void notify_combat_event(ServerWorld *world, const PacketCombatEvent *ev);
void field_ops_spawn_smoke(ServerWorld *world, Vec2i pos, uint32_t radius_mm, uint32_t duration_ms);
void field_ops_update_world(ServerWorld *world);

#endif // IRONCORE_SERVER_STATE_H
