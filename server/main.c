#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <signal.h>
#include "server_state.h"
#include "logger.h"

static volatile bool is_running = true;

void handle_sigint(int sig) {
    (void)sig;
    is_running = false;
}

static void send_welcome_with_stats(ServerWorld *world, ServerPlayer *p) {
    uint8_t warn = 0;
    if (p->tank_stats.is_overweight)  warn |= (1 << 0);
    if (p->tank_stats.net_power_w < 0) warn |= (1 << 1);

    PacketWelcome pkt = {
        .type = PACKET_WELCOME,
        .player_id = p->player_id,
        .team_id = p->team_id,
        .server_tick = world->current_tick,
        .battle_seed = world->battle_seed,
        .max_speed_mm_s = p->tank_stats.max_speed_mm_s,
        .vision_range_mm = p->tank_stats.vision_range_mm,
        .radio_range_mm = p->tank_stats.radio_range_mm,
        .fuel_capacity_l = p->max_fuel_liters,
        .total_value = p->tank_stats.total_value,
        .warn_flags = warn,
        .bank_score = p->db_profile.score_balance,
        .condition_pct = p->condition_pct,
        .vehicle_class = p->vehicle_class,
        .drive_type = p->drive_type,
        .ammo_capacity = (uint16_t)(p->ammo_ap + p->ammo_he),
        .battery_ah = p->battery_ah
    };
    enet_peer_send(p->peer, 0, enet_packet_create(&pkt, sizeof(pkt), ENET_PACKET_FLAG_RELIABLE));
}

static void apply_vehicle_config(ServerWorld *world, ServerPlayer *p, uint16_t chassis_id, const uint16_t *mods, uint8_t mod_cnt) {
    const ChassisSpec *ch = catalog_find_chassis(&world->catalog, chassis_id);
    if (!ch) ch = catalog_find_chassis(&world->catalog, 1);
    if (!ch) return;

    p->tank_stats = catalog_assemble_vehicle(&world->catalog, ch->id, mods, mod_cnt);
    p->armor = p->tank_stats.final_armor;
    p->base_vision_mm = p->tank_stats.vision_range_mm;
    p->radio_range_mm = p->tank_stats.radio_range_mm;
    p->max_fuel_liters = ch->fuel_capacity_l;
    p->fuel_liters = ch->fuel_capacity_l;
    p->vehicle_class = ch->vehicle_class;
    p->drive_type = ch->drive_type;
    p->battery_ah = ch->battery_ah;
    // Делим боекомплект
    p->ammo_smoke = ch->ammo_capacity / 5;
    uint16_t combat_shells = ch->ammo_capacity - p->ammo_smoke;
    p->ammo_ap = combat_shells / 2;
    p->ammo_he = combat_shells - p->ammo_ap;
    p->smoke_grenades = p->tank_stats.smoke_grenade_cap;
    p->ammo_mg = 600;
}

int main(void) {
    signal(SIGINT, handle_sigint);
    logger_init("server/logs/ironcore.log");

    ServerWorld world = {0};
    world.battle_seed = 0x5A17C0DE;
    map_init_default(&world.world_map);
    env_init_default(&world.env);
    data_load_chassis(&world.catalog, "server/data/chassis.csv");
    data_load_modules(&world.catalog, "server/data/modules.csv");

    if (!db_connect(DB_DRIVER_SQLITE, "server/data/ironcore.db")) {
        logger_close();
        return EXIT_FAILURE;
    }

    if (enet_initialize() != 0) {
        db_disconnect();
        logger_close();
        return EXIT_FAILURE;
    }

    ENetAddress address = { .host = ENET_HOST_ANY, .port = SERVER_PORT };
    ENetHost *server = enet_host_create(&address, MAX_PLAYERS, 2, 0, 0);
    if (!server) {
        enet_deinitialize();
        db_disconnect();
        logger_close();
        return EXIT_FAILURE;
    }

    logger_log(LOG_INFO, "IronCore Server started on 0.0.0.0:%d (%d Hz)", SERVER_PORT, TICK_RATE);

    const uint32_t tick_ms = 1000 / TICK_RATE;
    uint32_t last_tick_time = enet_time_get();

    ENetEvent event;
    while (is_running) {
        while (enet_host_service(server, &event, 1) > 0) {
            switch (event.type) {
                case ENET_EVENT_TYPE_CONNECT: {
                    uint8_t id = (uint8_t)event.peer->incomingPeerID;
                    char ip_str[32] = "unknown";
                    enet_address_get_host_ip(&event.peer->address, ip_str, sizeof(ip_str));

                    int alpha_cnt = 0, bravo_cnt = 0;
                    for (int i = 0; i < MAX_PLAYERS; i++) {
                        if (world.players[i].is_connected) {
                            if (world.players[i].team_id == TEAM_ALPHA) alpha_cnt++;
                            else if (world.players[i].team_id == TEAM_BRAVO) bravo_cnt++;
                        }
                    }
                    uint8_t team = (alpha_cnt <= bravo_cnt) ? TEAM_ALPHA : TEAM_BRAVO;

                    ServerPlayer *p = &world.players[id];
                    memset(p, 0, sizeof(ServerPlayer));
                    p->is_connected = true;
                    p->peer = event.peer;
                    p->player_id = id;
                    p->team_id = team;
                    crew_init_healthy(&p->crew);

                    char callsign[32];
                    snprintf(callsign, sizeof(callsign), "Guest_%u", id);
                    db_load_or_create_player(callsign, &p->db_profile);
                    p->condition_pct = p->db_profile.vehicle_condition;

                    apply_vehicle_config(&world, p, p->db_profile.active_chassis_id,
                                         p->db_profile.equipped_mods, MAX_EQUIPPED_MODS);
                    logger_log(LOG_INFO, "Client %s:%u connected -> Slot:%u, Team:%u",
                               ip_str, event.peer->address.port, id, team);
                    send_welcome_with_stats(&world, p);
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
                            combat_spawn_projectile(&world, id, sh->shell_type, sh->aim_yaw);
                        } else if (type == PACKET_ASSIST_REPAIR && event.packet->dataLength == sizeof(PacketAssistRepair)) {
                            PacketAssistRepair *ar = (PacketAssistRepair *)event.packet->data;
                            combat_handle_assist_repair(&world, id, ar->ally_id);
                        } else if (type == PACKET_SELF_REPAIR && event.packet->dataLength == sizeof(PacketSelfRepair)) {
                            combat_handle_self_repair(&world, id);
                        } else if (type == PACKET_WINCH_PULL && event.packet->dataLength == sizeof(PacketWinchPull)) {
                            movement_handle_winch_pull(&world, &world.players[id]);
                        } else if (type == PACKET_SMOKE_LAUNCH && event.packet->dataLength == sizeof(PacketSmokeLaunch)) {
                            combat_launch_smoke_grenade(&world, id);
                        }
                    }
                    enet_packet_destroy(event.packet);
                    break;
                }
                case ENET_EVENT_TYPE_DISCONNECT: {
                    uint8_t id = (uint8_t)event.peer->incomingPeerID;
                    ServerPlayer *p = &world.players[id];
                    if (p->is_connected) {
                        p->db_profile.score_balance += p->session_score;
                        p->db_profile.crew_xp += p->session_score / 2;
                        p->db_profile.vehicle_condition = p->condition_pct;
                        db_save_player_progress(&p->db_profile);
                        logger_log(LOG_INFO, "Client '%s' (ID:%u) disconnected. Saved Bank:%u, Cond:%u%%",
                                   p->db_profile.callsign, id, p->db_profile.score_balance, p->db_profile.vehicle_condition);
                    }
                    memset(p, 0, sizeof(ServerPlayer));
                    break;
                }
                default: break;
            }
        }

        uint32_t now = enet_time_get();
        if (now - last_tick_time >= tick_ms) {
            last_tick_time += tick_ms;
            world.current_tick++;
            combat_update_projectiles(&world);
            intel_broadcast_updates(&world);
            env_update_server(&world.env, tick_ms, &world.battle_seed);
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
    return EXIT_SUCCESS;
}
