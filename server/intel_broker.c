#include "server_state.h"

static uint32_t calc_vision_range(const ServerWorld *world, const ServerPlayer *obs, const ServerPlayer *target) {
    uint32_t range = obs->base_vision_mm;
    if (obs->state_flags & STATE_FLAG_COMMANDER_EXPOSED) {
        range = (range * 175) / 100;
    }

    bool thermal_active = (obs->tank_stats.has_thermal && (obs->state_flags & STATE_FLAG_THERMAL_ON));
    uint32_t env_mult = env_get_vision_multiplier_pct(&world->env, thermal_active);
    range = (range * env_mult) / 100;

    if ((target->state_flags & STATE_FLAG_CAMO_NET_ACTIVE) &&
        !(target->state_flags & STATE_FLAG_ENGINE_RUNNING)) {
        range /= 2;
    } else if (target->state_flags & STATE_FLAG_CAMO_NET_ACTIVE) {
        range = (range * 75) / 100;
    }

    uint8_t cover = map_get_cover_bonus(&world->world_map, target->pos);
    if (cover > 0 && cover < 95) {
        range = (range * (100 - cover)) / 100;
    }
    return range;
}

static bool has_radio_link(const ServerPlayer *a, const ServerPlayer *b) {
    if (a->team_id != b->team_id) return false;
    // Если хотя бы один из абонентов ушел в радиомолчание (выключил рацию) — связи нет
    if (!(a->state_flags & STATE_FLAG_RADIO_ON) || !(b->state_flags & STATE_FLAG_RADIO_ON)) return false;
    uint32_t r = (a->radio_range_mm < b->radio_range_mm) ? a->radio_range_mm : b->radio_range_mm;
    return vec2i_dist_sq(a->pos, b->pos) <= (uint64_t)r * (uint64_t)r;
}

void intel_broadcast_updates(ServerWorld *world) {
    bool direct_sight[MAX_PLAYERS][MAX_PLAYERS] = {0};

    // 1. Матрица прямого визуального обнаружения с учетом препятствий
    for (int i = 0; i < MAX_PLAYERS; i++) {
        ServerPlayer *obs = &world->players[i];
        if (!obs->is_connected || !obs->has_reported || !obs->in_battle) continue;

        int32_t fov = (obs->state_flags & STATE_FLAG_COMMANDER_EXPOSED)
                      ? deg_to_angle(60) : deg_to_angle(30);

        for (int j = 0; j < MAX_PLAYERS; j++) {
            ServerPlayer *tgt = &world->players[j];
            if (i == j || !tgt->is_connected || !tgt->has_reported || !tgt->in_battle) continue;

            uint32_t eff_range = calc_vision_range(world, obs, tgt);
            if (is_in_vision_cone(obs->pos, obs->turret_yaw, fov, eff_range, tgt->pos) &&
                map_has_line_of_sight(&world->world_map, obs->pos, tgt->pos)) {
                direct_sight[i][j] = true;
            }
        }
    }

    // 2. Формирование персональных пакетов разведки для каждого игрока
    for (int i = 0; i < MAX_PLAYERS; i++) {
        ServerPlayer *me = &world->players[i];
        if (!me->is_connected || !me->in_battle) continue;

        PacketIntelUpdate pkt = {
            .type = PACKET_INTEL_UPDATE,
            .server_tick = world->current_tick
        };

        for (int j = 0; j < MAX_PLAYERS; j++) {
            ServerPlayer *other = &world->players[j];
            if (i == j || !other->is_connected || !other->has_reported || !other->in_battle) continue;

            uint8_t source = 0;
            if (direct_sight[i][j]) {
                source = CONTACT_DIRECT_VISION;
            } else if (me->team_id == other->team_id && has_radio_link(me, other)) {
                source = CONTACT_RADIO_RELAY;
            } else {
                for (int ally = 0; ally < MAX_PLAYERS; ally++) {
                    ServerPlayer *al = &world->players[ally];
                    if (ally == i || ally == j || !al->is_connected || !al->has_reported) continue;
                    if (al->team_id == me->team_id && direct_sight[ally][j] && has_radio_link(me, al)) {
                        source = CONTACT_RADIO_RELAY;
                        break;
                    }
                }
            }

            if (source != 0) {
                IntelContact *c = &pkt.contacts[pkt.contact_count++];
                c->player_id = other->player_id;
                c->team_id = other->team_id;
                c->source = source;
                c->pos = other->pos;
                c->hull_yaw = other->hull_yaw;
                c->turret_yaw = other->turret_yaw;
                c->state_flags = other->state_flags;
                c->vehicle_class = other->vehicle_class;

                if (me->team_id == other->team_id && has_radio_link(me, other)) {
                    c->fuel_pct = (other->max_fuel_liters > 0)
                                  ? (uint8_t)((other->fuel_liters * 100) / other->max_fuel_liters) : 0;
                    c->condition_pct = other->condition_pct;
                }
            }
        }

        size_t sz = sizeof(PacketIntelUpdate) - sizeof(pkt.contacts) + (pkt.contact_count * sizeof(IntelContact));
        enet_peer_send(me->peer, 1, enet_packet_create(&pkt, sz, ENET_PACKET_FLAG_UNSEQUENCED));
    }
}
