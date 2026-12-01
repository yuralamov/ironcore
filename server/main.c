#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <signal.h>
#include <enet/enet.h>
#include "../common/protocol.h"
#include "../common/fixed_math.h"
#include "../common/map_data.h"

static volatile bool is_running = true;

void handle_sigint(int sig) {
    (void)sig;
    is_running = false;
}

typedef struct {
    bool is_connected;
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
    uint32_t base_vision_mm;
    uint32_t radio_range_mm;
    bool has_reported;
} ServerPlayer;

static ServerPlayer players[MAX_PLAYERS];
static BattleMap world_map;

static uint32_t calc_vision_range(const ServerPlayer *obs, const ServerPlayer *target) {
    uint32_t range = obs->base_vision_mm;
    if (obs->state_flags & STATE_FLAG_COMMANDER_EXPOSED) {
        range = (range * 175) / 100;
    }

    // Масксеть
    if ((target->state_flags & STATE_FLAG_CAMO_NET_ACTIVE) &&
        !(target->state_flags & STATE_FLAG_ENGINE_RUNNING)) {
        range /= 2;
    } else if (target->state_flags & STATE_FLAG_CAMO_NET_ACTIVE) {
        range = (range * 75) / 100;
    }

    // Маскировка от лесных массивов и кустарников на карте
    uint8_t cover_bonus = map_get_cover_bonus(&world_map, target->pos);
    if (cover_bonus > 0 && cover_bonus < 95) {
        range = (range * (100 - cover_bonus)) / 100;
    }

    return range;
}

static bool has_radio_link(const ServerPlayer *a, const ServerPlayer *b) {
    if (a->team_id != b->team_id) return false;
    uint32_t r = (a->radio_range_mm < b->radio_range_mm) ? a->radio_range_mm : b->radio_range_mm;
    return vec2i_dist_sq(a->pos, b->pos) <= (uint64_t)r * (uint64_t)r;
}

static void broadcast_intel_updates(uint32_t current_tick) {
    bool direct_sight[MAX_PLAYERS][MAX_PLAYERS] = {0};

    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (!players[i].is_connected || !players[i].has_reported) continue;
        int32_t fov = (players[i].state_flags & STATE_FLAG_COMMANDER_EXPOSED)
                      ? deg_to_angle(60) : deg_to_angle(30);

        for (int j = 0; j < MAX_PLAYERS; j++) {
            if (i == j || !players[j].is_connected || !players[j].has_reported) continue;
            uint32_t eff_range = calc_vision_range(&players[i], &players[j]);
            if (is_in_vision_cone(players[i].pos, players[i].turret_yaw, fov, eff_range, players[j].pos) &&
                map_has_line_of_sight(&world_map, players[i].pos, players[j].pos)) {
                direct_sight[i][j] = true;
            }
        }
    }

    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (!players[i].is_connected) continue;

        PacketIntelUpdate pkt = {0};
        pkt.type = PACKET_INTEL_UPDATE;
        pkt.server_tick = current_tick;

        for (int j = 0; j < MAX_PLAYERS; j++) {
            if (i == j || !players[j].is_connected) continue;
            uint8_t source = 0;

            if (direct_sight[i][j]) {
                source = CONTACT_DIRECT_VISION;
            } else if (players[i].team_id == players[j].team_id && has_radio_link(&players[i], &players[j])) {
                source = CONTACT_RADIO_RELAY;
            } else {
                for (int ally = 0; ally < MAX_PLAYERS; ally++) {
                    if (ally == i || ally == j || !players[ally].is_connected) continue;
                    if (players[ally].team_id == players[i].team_id &&
                        direct_sight[ally][j] && has_radio_link(&players[i], &players[ally])) {
                        source = CONTACT_RADIO_RELAY;
                        break;
                    }
                }
            }

            if (source != 0) {
                IntelContact *c = &pkt.contacts[pkt.contact_count++];
                c->player_id = players[j].player_id;
                c->team_id = players[j].team_id;
                c->source = source;
                c->pos = players[j].pos;
                c->hull_yaw = players[j].hull_yaw;
                c->turret_yaw = players[j].turret_yaw;
                c->state_flags = players[j].state_flags;

                if (players[i].team_id == players[j].team_id && has_radio_link(&players[i], &players[j])) {
                    c->fuel_pct = (players[j].max_fuel_liters > 0)
                                  ? (uint8_t)((players[j].fuel_liters * 100) / players[j].max_fuel_liters) : 0;
                    c->condition_pct = players[j].condition_pct;
                }
            }
        }

        size_t sz = sizeof(PacketIntelUpdate) - sizeof(pkt.contacts) + (pkt.contact_count * sizeof(IntelContact));
        ENetPacket *packet = enet_packet_create(&pkt, sz, ENET_PACKET_FLAG_UNSEQUENCED);
        enet_peer_send(players[i].peer, 1, packet);
    }
}

int main(void) {
    signal(SIGINT, handle_sigint);
    memset(players, 0, sizeof(players));
    map_init_default(&world_map);

    if (enet_initialize() != 0) return EXIT_FAILURE;

    ENetAddress address = { .host = ENET_HOST_ANY, .port = SERVER_PORT };
    ENetHost *server = enet_host_create(&address, MAX_PLAYERS, 2, 0, 0);
    if (!server) {
        enet_deinitialize();
        return EXIT_FAILURE;
    }

    uint32_t battle_seed = 0x5A17C0DE;
    printf("[SERVER] Intel Broker started on 0.0.0.0:%d (%d Hz)\n", SERVER_PORT, TICK_RATE);

    uint32_t current_tick = 0;
    const uint32_t tick_ms = 1000 / TICK_RATE;
    uint32_t last_tick_time = enet_time_get();

    ENetEvent event;
    while (is_running) {
        while (enet_host_service(server, &event, 1) > 0) {
            switch (event.type) {
                case ENET_EVENT_TYPE_CONNECT: {
                    uint8_t id = (uint8_t)event.peer->incomingPeerID;
                    char ip_str[64] = "unknown";
                    enet_address_get_host_ip(&event.peer->address, ip_str, sizeof(ip_str));

                    uint8_t team = (id % 2 == 0) ? TEAM_ALPHA : TEAM_BRAVO;
                    ServerPlayer *p = &players[id];
                    memset(p, 0, sizeof(ServerPlayer));
                    p->is_connected = true;
                    p->peer = event.peer;
                    p->player_id = id;
                    p->team_id = team;
                    p->fuel_liters = 460;
                    p->max_fuel_liters = 460;
                    p->condition_pct = 100;
                    p->base_vision_mm = 400 * METER_MM;
                    p->radio_range_mm = 800 * METER_MM;

                    printf("[SERVER] Client %s:%u -> ID: %u, Team: %u\n", ip_str, event.peer->address.port, id, team);

                    PacketWelcome pkt = {
                        .type = PACKET_WELCOME,
                        .player_id = id,
                        .team_id = team,
                        .server_tick = current_tick,
                        .battle_seed = battle_seed
                    };
                    enet_peer_send(event.peer, 0, enet_packet_create(&pkt, sizeof(pkt), ENET_PACKET_FLAG_RELIABLE));
                    break;
                }
                case ENET_EVENT_TYPE_RECEIVE: {
                    uint8_t id = (uint8_t)event.peer->incomingPeerID;
                    if (event.packet->dataLength >= 1 && players[id].is_connected) {
                        uint8_t type = event.packet->data[0];;
                        if (type == PACKET_STATE_REPORT && event.packet->dataLength == sizeof(PacketStateReport)) {
                            PacketStateReport *rep = (PacketStateReport *)event.packet->data;
                            players[id].pos = rep->pos;
                            players[id].hull_yaw = angle_norm(rep->hull_yaw);
                            players[id].turret_yaw = angle_norm(rep->turret_yaw);
                            players[id].speed_mm_s = rep->speed_mm_s;
                            players[id].state_flags = rep->state_flags;
                            players[id].fuel_liters = rep->fuel_liters;
                            players[id].has_reported = true;
                        }
                    }
                    enet_packet_destroy(event.packet);
                    break;
                }
                case ENET_EVENT_TYPE_DISCONNECT: {
                    uint8_t id = (uint8_t)event.peer->incomingPeerID;
                    printf("[SERVER] Client ID %u disconnected.\n", id);
                    players[id].is_connected = false;
                    players[id].peer = NULL;
                    break;
                }
                default: break;
            }
        }

        uint32_t now = enet_time_get();
        if (now - last_tick_time >= tick_ms) {
            last_tick_time += tick_ms;
            current_tick++;
            broadcast_intel_updates(current_tick);
        }
    }

    printf("\n[SERVER] Shutting down...\n");
    enet_host_destroy(server);
    enet_deinitialize();
    return EXIT_SUCCESS;
}

