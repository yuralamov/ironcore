/**
 * @file main.c
 * @brief Точка входа авторитативного выделенного сервера IronCore (ENet + SQLite + 30 Hz тик).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include "server_state.h"
#include "logger.h"
#include "map_data.h"
#include "asset_store.h"

static volatile bool running = true;

static void handle_sigint(int sig) {
    (void)sig;
    running = false;
}

void apply_vehicle_config(ServerWorld *world, ServerPlayer *p, uint16_t chassis_id, const uint16_t *mods, uint8_t mod_count) {
    const ChassisSpec *ch = catalog_find_chassis(&world->catalog, chassis_id);
    if (!ch) return;

    p->tank_stats = catalog_assemble_vehicle(&world->catalog, chassis_id, mods, mod_count);
    p->base_vision_mm = p->tank_stats.vision_range_mm;
    p->radio_range_mm = p->tank_stats.radio_range_mm;
    p->max_fuel_liters = ch->fuel_capacity_l;
    p->fuel_liters = ch->fuel_capacity_l;
    p->armor = p->tank_stats.final_armor;
    p->vehicle_class = ch->vehicle_class;
    p->drive_type = ch->drive_type;
    p->battery_ah = ch->battery_ah;
    p->ammo_ap = p->cfg_ammo_ap;
    p->ammo_he = p->cfg_ammo_he;
    p->ammo_smoke = p->cfg_ammo_smoke;
    p->ammo_mg = 600;
    p->smoke_grenades = p->tank_stats.smoke_grenade_cap;
}

static void send_welcome_with_stats(ServerWorld *world, ServerPlayer *p) {
    uint8_t flags = 0;
    if (p->tank_stats.is_overweight) flags |= 1;
    if (p->tank_stats.net_power_w < 0) flags |= 2;

    PacketWelcome wpkt = {
        .type = PACKET_WELCOME,
        .player_id = p->player_id,
        .team_id = p->team_id,
        .server_tick = world->current_tick,
        .battle_seed = world->battle_seed,
        .max_speed_mm_s = p->tank_stats.max_speed_mm_s,
        .vision_range_mm = p->base_vision_mm,
        .radio_range_mm = p->radio_range_mm,
        .fuel_capacity_l = p->max_fuel_liters,
        .total_value = p->tank_stats.total_value,
        .warn_flags = flags,
        .bank_score = p->db_profile.score_balance,
        .condition_pct = p->condition_pct,
        .vehicle_class = p->vehicle_class,
        .drive_type = p->drive_type,
        .ammo_capacity = (uint16_t)(p->ammo_ap + p->ammo_he + p->ammo_smoke),
        .battery_ah = p->battery_ah
    };
    snprintf(wpkt.map_bundle, sizeof(wpkt.map_bundle), "%s", world->scenario.map_bundle);
    wpkt.scenario_count = world->scenario.scenario_count;
    for (uint8_t i = 0; i < world->scenario.scenario_count && i < 16; i++) {
        snprintf(wpkt.scenario_ids[i], sizeof(wpkt.scenario_ids[i]), "%s", world->scenario.scenarios[i].id);
        snprintf(wpkt.scenario_names[i], sizeof(wpkt.scenario_names[i]), "%s", world->scenario.scenarios[i].name);
    }
    enet_peer_send(p->peer, 0, enet_packet_create(&wpkt, sizeof(wpkt), ENET_PACKET_FLAG_RELIABLE));
}

int main(int argc, char **argv) {
    const char *scenario_path = (argc >= 2) ? argv[1] : "server/data/battle.ini";
    signal(SIGINT, handle_sigint);
    signal(SIGTERM, handle_sigint);

    logger_init("server/logs/ironcore.log");

    ServerWorld world = {0};
    world.battle_seed = 0x5A17C0DE;

    if (!scenario_load_from_ini(&world.scenario, scenario_path)) {
        logger_log(LOG_INFO, "Using default built-in scenario (no %s found)", scenario_path);
    }
    const char *scenario_path = (argc >= 2) ? argv[1] : "./etc/server.ini";
    signal(SIGINT, handle_sigint);
    signal(SIGTERM, handle_sigint);

    ServerWorld world = {0};
    world.battle_seed = 0x5A17C0DE;
    scenario_load_from_ini(&world.scenario, scenario_path);
    scenario_load_catalog(&world.scenario, world.scenario.scenarios_file);

    asset_store_configure(world.scenario.dev_assets_dir,
                          world.scenario.etc_dir,
                          world.scenario.cache_dir);

    char log_path[320];
    snprintf(log_path, sizeof(log_path), "%s/%s", world.scenario.log_dir, world.scenario.log_file);
    asset_mkdir_parents(log_path);
    logger_init(log_path);

    logger_log(LOG_INFO, "Scenario '%s' loaded | Map: %s", world.scenario.name, world.scenario.map_bundle);

    char map_dir[256] = {0};
    if (asset_ensure_map_bundle(world.scenario.map_bundle, world.scenario.cdn_url, map_dir, sizeof(map_dir))) {
        map_load_bundle(&world.world_map, map_dir);
    } else {
        map_load_bundle(&world.world_map, world.scenario.map_bundle);
    }

    env_init_default(&world.env);

    char chassis_path[300];
    char modules_path[300];
    snprintf(chassis_path, sizeof(chassis_path), "%s/chassis.csv", world.scenario.etc_dir);
    snprintf(modules_path, sizeof(modules_path), "%s/modules.csv", world.scenario.etc_dir);

    if (!data_load_chassis(&world.catalog, chassis_path) ||
        !data_load_modules(&world.catalog, modules_path)) {
        logger_log(LOG_ERROR, "Failed to load catalog CSV files from %s.", world.scenario.etc_dir);
        return 1;
    }

    DbDriverType drv = (strcmp(world.scenario.db_driver, "POSTGRES") == 0)
                        ? DB_DRIVER_POSTGRES : DB_DRIVER_SQLITE;
    if (!db_connect(drv, world.scenario.db_conn_str)) {
        logger_log(LOG_ERROR, "Failed to connect to database (%s).", world.scenario.db_driver);
        return 1;
    }

    if (enet_initialize() != 0) {
        logger_log(LOG_ERROR, "Failed to initialize ENet.");
        return 1;
    }

    ENetAddress address = { .host = ENET_HOST_ANY, .port = SERVER_PORT };
    ENetHost *server = enet_host_create(&address, MAX_PLAYERS, 2, 0, 0);
    if (!server) {
        logger_log(LOG_ERROR, "Failed to create ENet server host on port %d.", SERVER_PORT);
        enet_deinitialize();
        return 1;
    }

    logger_log(LOG_INFO, "IronCore Server started on 0.0.0.0:%d (30 Hz)", SERVER_PORT);

    uint32_t last_tick_time = enet_time_get();
    const uint32_t tick_ms = 1000 / TICK_RATE;

    while (running) {
        ENetEvent event;
        while (enet_host_service(server, &event, 1) > 0) {
            switch (event.type) {
                case ENET_EVENT_TYPE_CONNECT: {
                    uint8_t id = (uint8_t)event.peer->incomingPeerID;
                    if (id < MAX_PLAYERS) {
                        ServerPlayer *p = &world.players[id];
                        memset(p, 0, sizeof(ServerPlayer));
                        p->is_connected = true;
                        p->peer = event.peer;
                        p->player_id = id;
                        p->team_id = (id % 2 == 0) ? TEAM_ALPHA : TEAM_BRAVO;
                        p->condition_pct = 100;
                        crew_init_healthy(&p->crew);

                        char ip_str[64];
                        enet_address_get_host_ip(&event.peer->address, ip_str, sizeof(ip_str));
                        logger_log(LOG_INFO, "Client %s:%u connected -> Slot:%u, Team:%u",
                                   ip_str, event.peer->address.port, id, p->team_id);
                    }
                    break;
                }

                case ENET_EVENT_TYPE_RECEIVE: {
                    uint8_t id = (uint8_t)event.peer->incomingPeerID;
                    if (event.packet->dataLength >= 1 && world.players[id].is_connected) {
                        uint8_t type = event.packet->data[0];
                        if (type == PACKET_LOGIN && event.packet->dataLength == sizeof(PacketLogin)) {
                            PacketLogin *lg = (PacketLogin *)event.packet->data;
                            hangar_handle_login(&world, &world.players[id], lg->callsign);
                            send_welcome_with_stats(&world, &world.players[id]);
                        } else if (type == PACKET_HANGAR_ACTION && event.packet->dataLength == sizeof(PacketHangarAction)) {
                            PacketHangarAction *ha = (PacketHangarAction *)event.packet->data;
                            hangar_handle_action(&world, &world.players[id], ha->action, ha->param);
                            send_welcome_with_stats(&world, &world.players[id]);
                        } else if (type == PACKET_STATE_REPORT && event.packet->dataLength == sizeof(PacketStateReport)) {
                            PacketStateReport *rep = (PacketStateReport *)event.packet->data;
                            movement_validate_report(&world, &world.players[id], rep, enet_time_get());
                        } else if (type == PACKET_SHOOT && event.packet->dataLength == sizeof(PacketShoot)) {
                            PacketShoot *sh = (PacketShoot *)event.packet->data;
                            combat_spawn_projectile(&world, id, sh->shell_type, sh->aim_yaw, sh->aim_pitch);
                        } else if (type == PACKET_ASSIST_REPAIR && event.packet->dataLength == sizeof(PacketAssistRepair)) {
                            PacketAssistRepair *ar = (PacketAssistRepair *)event.packet->data;
                            combat_handle_assist_repair(&world, id, ar->ally_id);
                        } else if (type == PACKET_SELF_REPAIR && event.packet->dataLength == sizeof(PacketSelfRepair)) {
                            combat_handle_self_repair(&world, id);
                        } else if (type == PACKET_WINCH_PULL && event.packet->dataLength == sizeof(PacketWinchPull)) {
                            movement_handle_winch_pull(&world, &world.players[id]);
                        } else if (type == PACKET_SMOKE_LAUNCH && event.packet->dataLength == sizeof(PacketSmokeLaunch)) {
                            combat_launch_smoke_grenade(&world, id);
                        } else if (type == PACKET_BASE_RESUPPLY && event.packet->dataLength == sizeof(PacketBaseResupply)) {
                            hangar_handle_base_resupply(&world, &world.players[id]);
                        }
                    }
                    enet_packet_destroy(event.packet);
                    break;
                }

                case ENET_EVENT_TYPE_DISCONNECT: {
                    uint8_t id = (uint8_t)event.peer->incomingPeerID;
                    if (id < MAX_PLAYERS && world.players[id].is_connected) {
                        ServerPlayer *p = &world.players[id];
                        p->db_profile.score_balance += p->session_score;
                        p->db_profile.crew_xp += p->session_score / 2;
                        p->db_profile.vehicle_condition = p->condition_pct;
                        db_save_player_progress(&p->db_profile);
                        logger_log(LOG_INFO, "Client '%s' (ID:%u) disconnected. Saved Bank:%u, Cond:%u%%",
                                   p->db_profile.callsign, id, p->db_profile.score_balance, p->condition_pct);
                        p->is_connected = false;
                        p->has_reported = false;
                        p->in_battle = false;
                    }
                    break;
                }

                default:
                    break;
            }
        }

        uint32_t now = enet_time_get();
        if (now - last_tick_time >= tick_ms) {
            last_tick_time = now;
            world.current_tick++;

            env_update_server(&world.env, tick_ms, &world.battle_seed);

            for (int i = 0; i < MAX_PLAYERS; i++) {
                if (world.players[i].is_connected && world.players[i].in_battle) {
                    crew_tick_recovery(&world.players[i].crew, tick_ms);
                }
            }

            combat_update_projectiles(&world);

            if (world.current_tick % 3 == 0) {
                intel_broadcast_updates(&world);
            }

            if (world.current_tick % TICK_RATE == 0) {
                PacketEnvSync epkt = {
                    .type = PACKET_ENV_SYNC,
                    .world_time_sec = world.env.world_time_sec,
                    .time_of_day = world.env.time_of_day,
                    .weather = world.env.weather,
                    .wind_dir_yaw = world.env.wind_dir_yaw,
                    .wind_speed_mm_s = world.env.wind_speed_mm_s,
                    .ground_wetness_pct = world.env.ground_wetness_pct
                };
                for (int i = 0; i < MAX_PLAYERS; i++) {
                    if (world.players[i].is_connected && world.players[i].peer) {
                        enet_peer_send(world.players[i].peer, 1,
                                       enet_packet_create(&epkt, sizeof(epkt), ENET_PACKET_FLAG_UNSEQUENCED));
                    }
                }
            }
        }
    }

    enet_host_destroy(server);
    enet_deinitialize();
    db_disconnect();
    logger_close();
    return 0;
}
