#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <signal.h>
#include <enet/enet.h>
#include "../common/protocol.h"
#include "../common/fixed_math.h"
#include "../common/map_data.h"
#include "../common/ballistics.h"

#define MAX_PROJECTILES 64
#define TANK_RADIUS_MM 3000

static volatile bool is_running = true;

void handle_sigint(int sig) {
    (void)sig;
    is_running = false;
}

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
    uint8_t commander_hp;
    HullArmor armor;
    uint32_t base_vision_mm;
    uint32_t radio_range_mm;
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

static ServerPlayer players[MAX_PLAYERS];
static ActiveProjectile projectiles[MAX_PROJECTILES];
static BattleMap world_map;
static uint32_t battle_seed = 0x5A17C0DE;

static uint32_t calc_vision_range(const ServerPlayer *obs, const ServerPlayer *target) {
    uint32_t range = obs->base_vision_mm;
    if (obs->state_flags & STATE_FLAG_COMMANDER_EXPOSED) range = (range * 175) / 100;
    if ((target->state_flags & STATE_FLAG_CAMO_NET_ACTIVE) &&
        !(target->state_flags & STATE_FLAG_ENGINE_RUNNING)) {
        range /= 2;
    } else if (target->state_flags & STATE_FLAG_CAMO_NET_ACTIVE) {
        range = (range * 75) / 100;
    }
    uint8_t cover = map_get_cover_bonus(&world_map, target->pos);
    if (cover > 0 && cover < 95) range = (range * (100 - cover)) / 100;
    return range;
}

static bool has_radio_link(const ServerPlayer *a, const ServerPlayer *b) {
    if (a->team_id != b->team_id) return false;
    uint32_t r = (a->radio_range_mm < b->radio_range_mm) ? a->radio_range_mm : b->radio_range_mm;
    return vec2i_dist_sq(a->pos, b->pos) <= (uint64_t)r * (uint64_t)r;
}

static void notify_combat_event(const PacketCombatEvent *ev) {
    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (!players[i].is_connected) continue;
        // Событие получают: стрелок, цель, либо тот, кто видит точку попадания / на связи
        bool relevant = (i == ev->shooter_id || i == ev->target_id ||
                         vec2i_dist_sq(players[i].pos, ev->impact_pos) <= (uint64_t)(800 * METER_MM) * (800 * METER_MM));
        if (relevant) {
            ENetPacket *p = enet_packet_create(ev, sizeof(*ev), ENET_PACKET_FLAG_RELIABLE);
            enet_peer_send(players[i].peer, 0, p);
        }
    }
}

static void update_projectiles(void) {
    for (int i = 0; i < MAX_PROJECTILES; i++) {
        ActiveProjectile *pr = &projectiles[i];
        if (!pr->active) continue;

        int32_t step_mm = (int32_t)(pr->spec.muzzle_vel_mm_s / TICK_RATE);
        Vec2i next_pos = {
            .x = pr->pos.x + ((step_mm * fixed_cos(pr->dir_yaw)) >> TRIG_SHIFT),
            .y = pr->pos.y + ((step_mm * fixed_sin(pr->dir_yaw)) >> TRIG_SHIFT)
        };

        // 1. Проверка столкновения со стенами/зданиями
        if (!map_has_line_of_sight(&world_map, pr->pos, next_pos)) {
            PacketCombatEvent ev = {
                .type = PACKET_COMBAT_EVENT,
                .shooter_id = pr->shooter_id,
                .target_id = 255,
                .shell_type = (uint8_t)pr->spec.type,
                .outcome = HIT_NON_PENETRATION,
                .impact_pos = next_pos
            };
            notify_combat_event(&ev);
            pr->active = false;
            continue;
        }

        // 2. Проверка попадания в танки (проверка отрезка полета за тик)
        bool hit_tank = false;
        for (int t = 0; t < MAX_PLAYERS; t++) {
            if (t == pr->shooter_id || !players[t].is_connected || !players[t].has_reported) continue;
            if (players[t].commander_hp == 0) continue; // Уже уничтожен

            // Проверка попадания в хитбокс танка (упрощенный квадрат вокруг центра танка)
            ObstacleBox tank_box = {
                players[t].pos.x - TANK_RADIUS_MM, players[t].pos.y - TANK_RADIUS_MM,
                players[t].pos.x + TANK_RADIUS_MM, players[t].pos.y + TANK_RADIUS_MM
            };
            if (line_intersects_box(pr->pos, next_pos, &tank_box)) {
                uint32_t dist = vec2i_dist(pr->start_pos, players[t].pos);
                HitResult hr = ballistics_resolve_hit(&pr->spec, &players[t].armor,
                                                      pr->dir_yaw, players[t].hull_yaw, dist, &battle_seed);

                if (hr.internal_damage > 0) {
                    players[t].condition_pct = (players[t].condition_pct > hr.internal_damage)
                                               ? (players[t].condition_pct - hr.internal_damage) : 0;
                    if (hr.outcome == HIT_PENETRATION) {
                        uint8_t cmd_dmg = hr.internal_damage / 2;
                        players[t].commander_hp = (players[t].commander_hp > cmd_dmg)
                                                  ? (players[t].commander_hp - cmd_dmg) : 0;
                    }
                }

                bool destroyed = (players[t].commander_hp == 0 || players[t].condition_pct == 0);
                printf("[COMBAT] P%u hit P%u (%s) | Pen: %umm vs Armor: %umm | Outcome: %u | Destroyed: %d\n",
                       pr->shooter_id, t, (pr->spec.type == SHELL_AP) ? "AP" : "HE",
                       hr.actual_pen_mm, hr.effective_armor_mm, hr.outcome, destroyed);

                PacketCombatEvent ev = {
                    .type = PACKET_COMBAT_EVENT,
                    .shooter_id = pr->shooter_id,
                    .target_id = (uint8_t)t,
                    .shell_type = (uint8_t)pr->spec.type,
                    .outcome = (uint8_t)hr.outcome,
                    .impact_pos = players[t].pos,
                    .concussion_power = hr.concussion_power,
                    .internal_damage = hr.internal_damage,
                    .target_destroyed = destroyed
                };
                notify_combat_event(&ev);
                pr->active = false;
                hit_tank = true;
                break;
            }
        }
        if (hit_tank) continue;

        pr->pos = next_pos;
        if (vec2i_dist(pr->start_pos, pr->pos) >= pr->max_dist_mm) {
            pr->active = false;
        }
    }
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
        PacketIntelUpdate pkt = { .type = PACKET_INTEL_UPDATE, .server_tick = current_tick };

        for (int j = 0; j < MAX_PLAYERS; j++) {
            if (i == j || !players[j].is_connected || !players[j].has_reported) continue;
            uint8_t source = 0;

            if (direct_sight[i][j]) {
                source = CONTACT_DIRECT_VISION;
            } else if (players[i].team_id == players[j].team_id && has_radio_link(&players[i], &players[j])) {
                source = CONTACT_RADIO_RELAY;
            } else {
                for (int ally = 0; ally < MAX_PLAYERS; ally++) {
                    if (ally == i || ally == j || !players[ally].is_connected || !players[ally].has_reported) continue;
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
        enet_peer_send(players[i].peer, 1, enet_packet_create(&pkt, sz, ENET_PACKET_FLAG_UNSEQUENCED));
    }
}

int main(void) {
    signal(SIGINT, handle_sigint);
    memset(players, 0, sizeof(players));
    memset(projectiles, 0, sizeof(projectiles));
    map_init_default(&world_map);

    if (enet_initialize() != 0) return EXIT_FAILURE;

    ENetAddress address = { .host = ENET_HOST_ANY, .port = SERVER_PORT };
    ENetHost *server = enet_host_create(&address, MAX_PLAYERS, 2, 0, 0);
    if (!server) {
        enet_deinitialize();
        return EXIT_FAILURE;
    }

    printf("[SERVER] IronCore Combat & Intel Server started on 0.0.0.0:%d (%d Hz)\n", SERVER_PORT, TICK_RATE);

    uint32_t current_tick = 0;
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
                    ServerPlayer *p = &players[id];
                    memset(p, 0, sizeof(ServerPlayer));
                    p->is_connected = true;
                    p->peer = event.peer;
                    p->player_id = id;
                    p->team_id = team;
                    p->fuel_liters = 460;
                    p->max_fuel_liters = 460;
                    p->condition_pct = 100;
                    p->commander_hp = 100;
                    p->armor = (HullArmor){ .front_mm = 45, .side_mm = 45, .rear_mm = 40, .quality_pct = 95 };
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
                        uint8_t type = event.packet->data[0];
                        if (type == PACKET_STATE_REPORT && event.packet->dataLength == sizeof(PacketStateReport)) {
                            PacketStateReport *rep = (PacketStateReport *)event.packet->data;
                            players[id].has_reported = true;
                            players[id].pos = rep->pos;
                            players[id].hull_yaw = angle_norm(rep->hull_yaw);
                            players[id].turret_yaw = angle_norm(rep->turret_yaw);
                            players[id].speed_mm_s = rep->speed_mm_s;
                            players[id].state_flags = rep->state_flags;
                            players[id].fuel_liters = rep->fuel_liters;
                        } else if (type == PACKET_SHOOT && event.packet->dataLength == sizeof(PacketShoot)) {
                            PacketShoot *sh = (PacketShoot *)event.packet->data;
                            if (players[id].has_reported && players[id].commander_hp > 0) {
                                for (int k = 0; k < MAX_PROJECTILES; k++) {
                                    if (!projectiles[k].active) {
                                        projectiles[k].active = true;
                                        projectiles[k].shooter_id = id;
                                        projectiles[k].shooter_team = players[id].team_id;
                                        projectiles[k].spec = ballistics_get_default_shell((ShellType)sh->shell_type);
                                        projectiles[k].dir_yaw = angle_norm(sh->aim_yaw);
                                        projectiles[k].start_pos = (Vec2i){
                                            players[id].pos.x + ((3500 * fixed_cos(sh->aim_yaw)) >> TRIG_SHIFT),
                                            players[id].pos.y + ((3500 * fixed_sin(sh->aim_yaw)) >> TRIG_SHIFT)
                                        };
                                        projectiles[k].pos = projectiles[k].start_pos;
                                        projectiles[k].max_dist_mm = 1500 * METER_MM;
                                        break;
                                    }
                                }
                            }
                        }
                    }
                    enet_packet_destroy(event.packet);
                    break;
                }
                case ENET_EVENT_TYPE_DISCONNECT: {
                    uint8_t id = (uint8_t)event.peer->incomingPeerID;
                    printf("[SERVER] Client ID %u disconnected.\n", id);
                    players[id].is_connected = false;
                    players[id].has_reported = false;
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
            update_projectiles();
            broadcast_intel_updates(current_tick);
        }
    }

    printf("\n[SERVER] Shutting down...\n");
    enet_host_destroy(server);
    enet_deinitialize();
    return EXIT_SUCCESS;
}
