#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <signal.h>
#include "server_state.h"

static volatile bool is_running = true;

void handle_sigint(int sig) {
    (void)sig;
    is_running = false;
}

int main(void) {
    signal(SIGINT, handle_sigint);

    ServerWorld world = {0};
    world.battle_seed = 0x5A17C0DE;
    map_init_default(&world.world_map);
    
    data_load_chassis(&world.catalog, "server/data/chassis.csv");
    data_load_modules(&world.catalog, "server/data/modules.csv");

    if (enet_initialize() != 0) return EXIT_FAILURE;

    ENetAddress address = { .host = ENET_HOST_ANY, .port = SERVER_PORT };
    ENetHost *server = enet_host_create(&address, MAX_PLAYERS, 2, 0, 0);
    if (!server) {
        enet_deinitialize();
        return EXIT_FAILURE;
    }

    printf("[SERVER] IronCore Modular Server started on 0.0.0.0:%d (%d Hz)\n", SERVER_PORT, TICK_RATE);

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

                    uint8_t team = (id % 2 == 0) ? TEAM_ALPHA : TEAM_BRAVO;
                    ServerPlayer *p = &world.players[id];
                    memset(p, 0, sizeof(ServerPlayer));
                    p->is_connected = true;
                    p->peer = event.peer;
                    p->player_id = id;
                    p->team_id = team;
                    p->fuel_liters = 460;
                    p->max_fuel_liters = 460;
                    p->condition_pct = 100;
                    crew_init_healthy(&p->crew);
                    p->armor = (HullArmor){ .front_mm = 45, .side_mm = 45, .rear_mm = 40, .quality_pct = 95 };
                    p->base_vision_mm = 400 * METER_MM;
                    p->radio_range_mm = 800 * METER_MM;
                    
                    uint16_t default_mods[1] = {0};
                    p->tank_stats = catalog_assemble_vehicle(&world.catalog, 1, default_mods, 0);
                    p->armor = p->tank_stats.final_armor;
                    p->base_vision_mm = p->tank_stats.vision_range_mm;
                    p->radio_range_mm = p->tank_stats.radio_range_mm;

                    printf("[SERVER] Client %s:%u -> ID: %u, Team: %u\n", ip_str, event.peer->address.port, id, team);

                    PacketWelcome pkt = {
                        .type = PACKET_WELCOME,
                        .player_id = id,
                        .team_id = team,
                        .server_tick = world.current_tick,
                        .battle_seed = world.battle_seed
                    };
                    enet_peer_send(event.peer, 0, enet_packet_create(&pkt, sizeof(pkt), ENET_PACKET_FLAG_RELIABLE));
                    break;
                }
                case ENET_EVENT_TYPE_RECEIVE: {
                    uint8_t id = (uint8_t)event.peer->incomingPeerID;
                    if (event.packet->dataLength >= 1 && world.players[id].is_connected) {
                        uint8_t type = event.packet->data[0];
                        if (type == PACKET_STATE_REPORT && event.packet->dataLength == sizeof(PacketStateReport)) {
                            PacketStateReport *rep = (PacketStateReport *)event.packet->data;
                            world.players[id].has_reported = true;
                            world.players[id].pos = rep->pos;
                            world.players[id].hull_yaw = angle_norm(rep->hull_yaw);
                            world.players[id].turret_yaw = angle_norm(rep->turret_yaw);
                            world.players[id].speed_mm_s = rep->speed_mm_s;
                            world.players[id].state_flags = rep->state_flags;
                            world.players[id].fuel_liters = rep->fuel_liters;
                        } else if (type == PACKET_SHOOT && event.packet->dataLength == sizeof(PacketShoot)) {
                            PacketShoot *sh = (PacketShoot *)event.packet->data;
                            combat_spawn_projectile(&world, id, sh->shell_type, sh->aim_yaw);
                        }
                    }
                    enet_packet_destroy(event.packet);
                    break;
                }
                case ENET_EVENT_TYPE_DISCONNECT: {
                    uint8_t id = (uint8_t)event.peer->incomingPeerID;
                    printf("[SERVER] Client ID %u disconnected.\n", id);
                    memset(&world.players[id], 0, sizeof(ServerPlayer));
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
        }
    }

    printf("\n[SERVER] Shutting down...\n");
    enet_host_destroy(server);
    enet_deinitialize();
    return EXIT_SUCCESS;
}
