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
#include "db_interface.h"
#include "../common/environment.h"

#define MAX_PROJECTILES 64
#define TANK_RADIUS_MM 3000

typedef struct {
    bool is_connected;
    bool has_reported;
    ENetPeer *peer;
    uint8_t player_id;
    uint8_t team_id;
    Vec2i pos;
    int32_t hull_yaw;
    int32_t turret_yaw;
    int32_t speed_mm_s;
    uint8_t state_flags;
    uint16_t fuel_liters;
    uint16_t max_fuel_liters;
    uint8_t condition_pct;
    TankCrewState crew;
    HullArmor armor;
    uint32_t base_vision_mm;
    uint32_t radio_range_mm;
    AssembledTankStats tank_stats;
    uint32_t session_score;
    PlayerDbRecord db_profile;
    bool in_battle;
    bool is_bogged_down;
    uint32_t last_report_ms;
    uint8_t vehicle_class;
    uint8_t drive_type;
    uint16_t ammo_ap;
    uint16_t ammo_he;
    uint16_t battery_ah;
    uint16_t ammo_smoke;       // Запас дымовых снарядов в БК
    uint8_t smoke_grenades;    // Остаток дымовых гранат в навесном модуле (пополнение только в ангаре!)
    uint32_t last_fire_tick; // Тик последнего выстрела (громкий звук слышен 3 секунды)
    uint16_t ammo_mg; // Запас пулеметных патронов (ленты)
} ServerPlayer;

typedef struct {
    bool active;
    uint8_t shooter_id;
    uint8_t shooter_team;
    ShellSpec spec;
    Vec2i start_pos;
    Vec2i pos;
    int32_t dir_yaw;
    uint32_t max_dist_mm;
} ActiveProjectile;

typedef struct {
    bool active;
    Vec2i pos;
    uint32_t radius_mm;
    uint32_t remaining_ms;
    uint32_t total_ms;
} ActiveSmokeCloud;

typedef struct {
    ServerPlayer players[MAX_PLAYERS];
    ActiveProjectile projectiles[MAX_PROJECTILES];
    BattleMap world_map;
    uint32_t battle_seed;
    uint32_t current_tick;
    GameCatalog catalog;
    WorldEnvironment env;
    ActiveSmokeCloud smokes[MAX_SMOKE_CLOUDS];
} ServerWorld;

// Модуль разведки и связи (intel_broker.c)
void intel_broadcast_updates(ServerWorld *world);

// Модуль баллистики и боя (combat_sim.c)
void combat_spawn_projectile(ServerWorld *world, uint8_t shooter_id, uint8_t shell_type, int32_t aim_yaw);
void combat_update_projectiles(ServerWorld *world);

// Объявления загрузчиков (../common/catalog.h)
bool data_load_chassis(GameCatalog *cat, const char *filepath);
bool data_load_modules(GameCatalog *cat, const char *filepath);

// Функция помощи союзнику
void combat_handle_assist_repair(ServerWorld *world, uint8_t helper_id, uint8_t ally_id);

// Функция самолечения
void combat_handle_self_repair(ServerWorld *world, uint8_t player_id);

// Функции ангара
void hangar_send_sync(ServerPlayer *p, const char *msg);
void hangar_handle_login(ServerWorld *world, ServerPlayer *p, const char *callsign);
void hangar_handle_action(ServerWorld *world, ServerPlayer *p, uint8_t action, uint16_t param);

// Функции валидатора
bool movement_validate_report(ServerWorld *world, ServerPlayer *p, const PacketStateReport *rep, uint32_t now_ms);
void movement_handle_winch_pull(ServerWorld *world, ServerPlayer *p);

// Функция запуска дымовой гранаты
void combat_launch_smoke_grenade(ServerWorld *world, uint8_t player_id);

#endif // IRONCORE_SERVER_STATE_H
