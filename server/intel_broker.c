#include <string.h>
#include <math.h>
#include "server_state.h"

static uint32_t calc_vision_range(const ServerWorld *world, const ServerPlayer *obs) {
    uint32_t range = obs->base_vision_mm;
    if (obs->state_flags & STATE_FLAG_COMMANDER_EXPOSED) {
        range = (range * 175) / 100;
    }
    bool thermal_active = (obs->tank_stats.has_thermal && (obs->state_flags & STATE_FLAG_THERMAL_ON));
    uint32_t env_mult = env_get_vision_multiplier_pct(&world->env, thermal_active);
    range = (range * env_mult) / 100;
    return range;
}

static bool has_radio_link(const ServerPlayer *a, const ServerPlayer *b) {
    if (a->team_id != b->team_id) return false;
    if (!(a->state_flags & STATE_FLAG_RADIO_ON) || !(b->state_flags & STATE_FLAG_RADIO_ON)) return false;
    uint32_t max_r = (a->radio_range_mm < b->radio_range_mm) ? a->radio_range_mm : b->radio_range_mm;
    return vec2i_dist_sq(a->pos, b->pos) <= (uint64_t)max_r * max_r;
}

static bool is_blocked_by_smoke(const ServerWorld *world, Vec2i from, Vec2i to) {
    for (int s = 0; s < MAX_SMOKE_CLOUDS; s++) {
        const ActiveSmokeCloud *sc = &world->smokes[s];
        if (!sc->active || sc->remaining_ms < 4000) continue;
        ObstacleBox sbox = {
            sc->pos.x - (int32_t)sc->radius_mm, sc->pos.y - (int32_t)sc->radius_mm,
            sc->pos.x + (int32_t)sc->radius_mm, sc->pos.y + (int32_t)sc->radius_mm
        };
        if (line_intersects_box(from, to, &sbox)) return true;
    }
    return false;
}

static uint32_t calc_audio_detect_range(const ServerWorld *world, const ServerPlayer *obs, const ServerPlayer *tgt) {
    // Слушатель с контуженным командиром слышит хуже
    uint32_t hearing_pct = obs->crew.posts[POST_COMMANDER].efficiency;
    if (hearing_pct < 30) hearing_pct = 30;

    uint32_t sound_radius_mm = 0;

    // 1. Работающий двигатель на холостом ходу (120 м)
    if (tgt->state_flags & STATE_FLAG_ENGINE_RUNNING) {
        sound_radius_mm = 120 * METER_MM;
    }

    // 2. Движение (лязг гусениц / шум колес — до 260 м на полной скорости)
    int32_t abs_spd = (tgt->speed_mm_s < 0) ? -tgt->speed_mm_s : tgt->speed_mm_s;
    if (abs_spd > 200) {
        uint32_t move_noise = (120 * METER_MM) + (uint32_t)((abs_spd * 10) / 1000) * METER_MM;
        if (move_noise > sound_radius_mm) sound_radius_mm = move_noise;
    }

    // 3. Грохот выстрела (слышен 3 секунды = 90 тиков на дистанции до 650 м!)
    if (tgt->last_fire_tick > 0 && (world->current_tick - tgt->last_fire_tick) <= (TICK_RATE * 3)) {
        sound_radius_mm = 650 * METER_MM;
    }

    if (sound_radius_mm == 0) return 0;

    // Если между танками глухая стена/здание — звук приглушается на 35%
    if (!map_has_line_of_sight(&world->world_map, obs->pos, tgt->pos)) {
        sound_radius_mm = (sound_radius_mm * 65) / 100;
    }

    return (sound_radius_mm * hearing_pct) / 100;
}

void intel_broadcast_updates(ServerWorld *world) {
    bool direct_spot[MAX_PLAYERS][MAX_PLAYERS] = {0};

    for (int i = 0; i < MAX_PLAYERS; i++) {
        ServerPlayer *obs = &world->players[i];
        if (!obs->is_connected || !obs->has_reported || !obs->in_battle) continue;

        int32_t fov = (obs->state_flags & STATE_FLAG_COMMANDER_EXPOSED)
                      ? deg_to_angle(60) : deg_to_angle(30);

        for (int j = 0; j < MAX_PLAYERS; j++) {
            ServerPlayer *tgt = &world->players[j];
            if (i == j || !tgt->is_connected || !tgt->has_reported || !tgt->in_battle) continue;

            if (obs->team_id == tgt->team_id) {
                direct_spot[i][j] = true;
                continue;
            }

            uint32_t range = calc_vision_range(world, obs);
            if (tgt->speed_mm_s == 0 && !(tgt->state_flags & STATE_FLAG_ENGINE_RUNNING)) {
                range = (range * 70) / 100;
            }
            if (tgt->speed_mm_s == 0 && (tgt->state_flags & STATE_FLAG_CAMO_NET_ACTIVE)) {
                range = (range * 50) / 100;
            }
            uint32_t cover_pct = map_get_cover_bonus(&world->world_map, tgt->pos);
            if (cover_pct > 0) {
                range = (range * (100 - cover_pct)) / 100;
            }

            if (vec2i_dist_sq(obs->pos, tgt->pos) > (uint64_t)range * range) continue;

            float rad = atan2f((float)(tgt->pos.y - obs->pos.y), (float)(tgt->pos.x - obs->pos.x));
            int32_t bearing = angle_norm((int32_t)(rad * ((float)ANGLE_FULL / (2.0f * 3.14159265f))));
            int32_t diff = angle_diff(bearing, obs->turret_yaw);
            if (diff < 0) diff = -diff;
            if (diff > fov) continue;

            if (!map_has_line_of_sight(&world->world_map, obs->pos, tgt->pos)) continue;
            if (is_blocked_by_smoke(world, obs->pos, tgt->pos)) continue;

            direct_spot[i][j] = true;
        }
    }

    for (int i = 0; i < MAX_PLAYERS; i++) {
        ServerPlayer *me = &world->players[i];
        if (!me->is_connected || !me->in_battle) continue;

        PacketIntelUpdate pkt = { .type = PACKET_INTEL_UPDATE, .server_tick = world->current_tick };

        for (int j = 0; j < MAX_PLAYERS; j++) {
            ServerPlayer *other = &world->players[j];
            if (i == j || !other->is_connected || !other->has_reported || !other->in_battle) continue;

            uint8_t source = 0;
            if (direct_spot[i][j]) {
                source = CONTACT_DIRECT_VISION;
            } else {
                for (int k = 0; k < MAX_PLAYERS; k++) {
                    if (k != i && world->players[k].is_connected && world->players[k].in_battle &&
                        direct_spot[k][j] && has_radio_link(me, &world->players[k])) {
                        source = CONTACT_RADIO_RELAY;
                        break;
                    }
                }
            }

             if (source == 0) {
                 uint32_t audio_r = calc_audio_detect_range(world, me, other);
                 if (audio_r > 0 && vec2i_dist_sq(me->pos, other->pos) <= (uint64_t)audio_r * audio_r) {
                     source = CONTACT_AUDIO_PING;
                 }
             }

             if (source > 0 && pkt.contact_count < MAX_PLAYERS) {
                 IntelContact *c = &pkt.contacts[pkt.contact_count++];
                 c->player_id = other->player_id;
                 c->team_id = other->team_id;
                 c->vehicle_class = other->vehicle_class;
                 c->source = source;
                 if (source == CONTACT_AUDIO_PING) {
                     int32_t jitter_x = (int32_t)((world->current_tick * 17 + other->player_id * 31) % 16000) - 8000;
                     int32_t jitter_y = (int32_t)((world->current_tick * 23 + other->player_id * 13) % 16000) - 8000;
                     c->pos = (Vec2i){ other->pos.x + jitter_x, other->pos.y + jitter_y };
                 } else {
                     c->pos = other->pos;
                 }
                 c->hull_yaw = other->hull_yaw;
                 c->turret_yaw = other->turret_yaw;
                 c->fuel_pct = (other->max_fuel_liters > 0)
                               ? (uint8_t)((other->fuel_liters * 100) / other->max_fuel_liters) : 0;
                 c->condition_pct = other->condition_pct;
             }

            if (pkt.contact_count > 0) {
                size_t sz = 6 + pkt.contact_count * sizeof(IntelContact);
                ENetPacket *enet_pkt = enet_packet_create(&pkt, sz, ENET_PACKET_FLAG_UNSEQUENCED);
                enet_peer_send(me->peer, 1, enet_pkt);
            }
        }
    }
}
