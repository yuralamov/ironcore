/**
 * @file client_state.h
 * @brief Полное состояние клиента IronCore: сеть, тактическая память, телеметрия, БК, заносы и конфиг.
 */

#ifndef IRONCORE_CLIENT_STATE_H
#define IRONCORE_CLIENT_STATE_H

#include <stdint.h>
#include <stdbool.h>
#include <enet/enet.h>
#include "../common/protocol.h"
#include "../common/fixed_math.h"
#include "../common/map_data.h"
#include "../common/ballistics.h"
#include "../common/crew_sim.h"
#include "../common/physics_collision.h"
#include "../common/environment.h"
#include "../common/catalog.h"
#include "config_loader.h"

#define SCREEN_W 1200
#define SCREEN_H 800
#define PIXELS_PER_METER 1.0f

typedef struct {
    bool active;
    uint8_t player_id;
    uint8_t team_id;
    uint8_t source;
    Vec2i pos;
    int32_t hull_yaw;
    int32_t turret_yaw;
    uint8_t fuel_pct;
    uint8_t condition_pct;
    uint32_t last_seen_ms;
    uint8_t vehicle_class;
} TrackedContact;

typedef struct {
    ENetHost *host;
    ENetPeer *peer;
    bool connected;
    uint8_t my_id;
    uint8_t my_team;
    uint32_t client_tick;
    uint32_t last_net_time;

    Vec2i pos;
    int32_t hull_yaw;
    int32_t drift_yaw;    // Вектор фактического сцепления/скольжения корпуса
    int32_t turret_yaw;
    int32_t gun_pitch;    // Угол возвышения/склонения ствола относительно корпуса (65536 = 360°)
    int32_t hull_pitch;   // Динамический тангаж подвески (клевок при торможении, задирание при разгоне)
    uint8_t tracer_count;
    TracerNet tracers[MAX_TRACERS];
    int32_t speed_mm_s;
    bool commander_exposed;
    bool engine_running;
    bool camo_net;
    uint32_t fuel_ml;
    uint32_t session_score;

    BattleMap map;
    Texture2D tactical_tex;
    bool has_tactical_tex;
    TrackedContact tracked[MAX_PLAYERS];

    uint8_t selected_shell;
    uint8_t prev_selected_shell;
    uint32_t last_shot_ms;
    uint8_t condition_pct;
    TankCrewState crew;
    bool is_destroyed;
    bool is_overturned;   // Опрокидывание на высокой скорости или крутом склоне
    bool engine_damaged;
    bool fuel_leaking;
    bool is_bogged_down;

    bool thermal_active;
    bool radio_active;

    bool has_impact_fx;
    Vec2i last_impact_pos;
    uint32_t last_impact_ms;
    char combat_status_msg[64];

    uint16_t req_chassis_id;
    uint16_t req_mods[MAX_EQUIPPED_MODS];

    int32_t max_speed_mm_s;
    uint32_t vision_range_mm;
    uint32_t radio_range_mm;
    uint16_t max_fuel_l;
    uint32_t vehicle_value;
    uint8_t warn_flags;
    uint32_t bank_score;
    uint8_t vehicle_class;
    uint8_t drive_type;
    uint16_t ammo_ap;
    uint16_t ammo_he;
    uint16_t ammo_smoke;
    uint16_t ammo_mg;
    uint8_t smoke_grenades;
    uint16_t battery_ah;
    float battery_charge_pct;

    uint8_t smoke_count;
    SmokeCloudNet smokes[MAX_SMOKE_CLOUDS];
    uint8_t wreck_count;
    WreckNet wrecks[MAX_WRECKS];

    char callsign[32];
    bool in_battle;
    uint32_t crew_xp;
    uint16_t active_chassis_id;
    uint16_t equipped_mods[MAX_EQUIPPED_MODS];
    uint8_t crew_med_status;
    char hangar_msg[64];

    WorldEnvironment env;
    ClientConfig cfg;
    uint8_t view_mode;   // RenderViewMode (0 = 2D планшет, 1 = 3D бой)
    uint8_t cam_3d_mode; // Camera3DMode (0 = 3-е лицо, 1 = Командир, 2 = Наводчик)
    
    char etc_dir[256];
	char dev_assets_dir[256];
	char cache_dir[256];
	char log_dir[256];
	char log_file[64];
	char cfg_server_host[64];
	uint16_t cfg_server_port;
	char cfg_cdn_url[256];

	char selected_scenario_id[32];
	uint8_t scenario_count;
	char scenario_ids[16][32];
	char scenario_names[16][64];
} ClientApp;

bool net_init(ClientApp *app, const char *server_ip);
void net_update(ClientApp *app, uint32_t now_ms);
void net_shutdown(ClientApp *app);

void render_tactical_board(ClientApp *app, uint32_t now_ms);
void render_hangar_screen(ClientApp *app);
void tank_update_physics(ClientApp *app, float dt, uint32_t now_ms);

void net_send_shoot(ClientApp *app, uint32_t now_ms);
void net_send_assist_repair(ClientApp *app, uint8_t ally_id);
void net_send_self_repair(ClientApp *app);
void net_send_hangar_action(ClientApp *app, uint8_t action, uint16_t param);
void net_send_winch_pull(ClientApp *app);
void net_send_smoke_launch(ClientApp *app);
void net_send_mg_burst(ClientApp *app);
void net_send_base_resupply(ClientApp *app);
void render_3d_battle(ClientApp *app, uint32_t now_ms);

#endif // IRONCORE_CLIENT_STATE_H

