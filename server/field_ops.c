/**
 * @file field_ops.c
 * @brief Полевые операции сервера: тараны, дымовые завесы, остовы подбитой техники и ремонт.
 */

#include <stdio.h>
#include "server_state.h"
#include "logger.h"
#include "../common/physics_collision.h"

void notify_combat_event(ServerWorld *world, const PacketCombatEvent *ev) {
    for (int i = 0; i < MAX_PLAYERS; i++) {
        ServerPlayer *p = &world->players[i];
        if (!p->is_connected) continue;

        bool relevant = (i == ev->shooter_id || i == ev->target_id ||
                         vec2i_dist_sq(p->pos, ev->impact_pos) <= (uint64_t)(800 * METER_MM) * (800 * METER_MM));
        if (relevant) {
            ENetPacket *pkt = enet_packet_create(ev, sizeof(*ev), ENET_PACKET_FLAG_RELIABLE);
            enet_peer_send(p->peer, 0, pkt);
        }
    }
}

void combat_spawn_wreck(ServerWorld *world, Vec2i pos, int32_t hull_yaw, uint8_t vehicle_class) {
    int slot = 0;
    uint32_t min_rem = 0xFFFFFFFF;
    for (int i = 0; i < MAX_WRECKS; i++) {
        if (!world->wrecks[i].active) { slot = i; break; }
        if (world->wrecks[i].remaining_ms < min_rem) {
            min_rem = world->wrecks[i].remaining_ms;
            slot = i;
        }
    }
    world->wrecks[slot] = (ActiveWreck){
        .active = true, .pos = pos, .hull_yaw = hull_yaw,
        .vehicle_class = vehicle_class, .remaining_ms = 180000
    };
}

void field_ops_spawn_smoke(ServerWorld *world, Vec2i pos, uint32_t radius_mm, uint32_t duration_ms) {
    for (int i = 0; i < MAX_SMOKE_CLOUDS; i++) {
        ActiveSmokeCloud *sc = &world->smokes[i];
        if (!sc->active) {
            sc->active = true; sc->pos = pos; sc->radius_mm = radius_mm;
            sc->remaining_ms = duration_ms; sc->total_ms = duration_ms;
            return;
        }
    }
}

void combat_launch_smoke_grenade(ServerWorld *world, uint8_t player_id) {
    if (player_id >= MAX_PLAYERS) return;
    ServerPlayer *p = &world->players[player_id];
    if (!p->is_connected || !p->in_battle || p->crew.posts[POST_COMMANDER].health == 0) return;
    if (!p->tank_stats.has_smoke_launcher || p->smoke_grenades == 0) return;

    p->smoke_grenades--;
    int32_t launch_yaw = angle_norm(p->turret_yaw + deg_to_angle(p->tank_stats.smoke_mount_deg));
    Vec2i drop_pos = {
        .x = p->pos.x + ((25000 * fixed_cos(launch_yaw)) >> TRIG_SHIFT),
        .y = p->pos.y + ((25000 * fixed_sin(launch_yaw)) >> TRIG_SHIFT)
    };
    field_ops_spawn_smoke(world, drop_pos, 32000, 25000);
    logger_log(LOG_COMBAT, "P%u launched smoke grenade (left: %u)", player_id, p->smoke_grenades);
}

static void check_tank_ramming(ServerWorld *world) {
    static uint32_t last_ram_tick[MAX_PLAYERS][MAX_PLAYERS] = {0};

    for (int i = 0; i < MAX_PLAYERS; i++) {
        ServerPlayer *a = &world->players[i];
        if (!a->is_connected || !a->has_reported || !a->in_battle || a->crew.posts[POST_COMMANDER].health == 0) continue;

        for (int j = i + 1; j < MAX_PLAYERS; j++) {
            ServerPlayer *b = &world->players[j];
            if (!b->is_connected || !b->has_reported || !b->in_battle || b->crew.posts[POST_COMMANDER].health == 0) continue;
            if (world->current_tick - last_ram_tick[i][j] < TICK_RATE) continue;

            if (vec2i_dist(a->pos, b->pos) < (TANK_RADIUS_MM * 2)) {
                RamResult ram = physics_resolve_tank_ram(
                    a->pos, a->hull_yaw, a->speed_mm_s, a->tank_stats.total_mass_kg,
                    b->pos, b->hull_yaw, b->speed_mm_s, b->tank_stats.total_mass_kg
                );
                if (ram.damage_a > 0 || ram.damage_b > 0) {
                    last_ram_tick[i][j] = world->current_tick;
                    Vec2i mid = { (a->pos.x + b->pos.x) / 2, (a->pos.y + b->pos.y) / 2 };

                    a->condition_pct = (a->condition_pct > ram.damage_a) ? (a->condition_pct - ram.damage_a) : 0;
                    crew_apply_hit(&a->crew, POST_DRIVER, ram.damage_a / 2, ram.concussion_a);
                    bool dead_a = (a->condition_pct == 0 || a->crew.posts[POST_COMMANDER].health == 0);
                    if (dead_a) combat_spawn_wreck(world, a->pos, a->hull_yaw, a->vehicle_class);

                    PacketCombatEvent ev_a = {
                        .type = PACKET_COMBAT_EVENT, .shooter_id = (uint8_t)j, .target_id = (uint8_t)i,
                        .outcome = HIT_NON_PENETRATION, .combat_flags = COMBAT_FLAG_RAMMING,
                        .impact_pos = mid, .concussion_power = ram.concussion_a,
                        .internal_damage = ram.damage_a, .hit_post = POST_DRIVER, .target_destroyed = dead_a
                    };
                    notify_combat_event(world, &ev_a);

                    b->condition_pct = (b->condition_pct > ram.damage_b) ? (b->condition_pct - ram.damage_b) : 0;
                    crew_apply_hit(&b->crew, POST_DRIVER, ram.damage_b / 2, ram.concussion_b);
                    bool dead_b = (b->condition_pct == 0 || b->crew.posts[POST_COMMANDER].health == 0);
                    if (dead_b) combat_spawn_wreck(world, b->pos, b->hull_yaw, b->vehicle_class);

                    PacketCombatEvent ev_b = {
                        .type = PACKET_COMBAT_EVENT, .shooter_id = (uint8_t)i, .target_id = (uint8_t)j,
                        .outcome = HIT_NON_PENETRATION, .combat_flags = COMBAT_FLAG_RAMMING,
                        .impact_pos = mid, .concussion_power = ram.concussion_b,
                        .internal_damage = ram.damage_b, .hit_post = POST_DRIVER, .target_destroyed = dead_b
                    };
                    notify_combat_event(world, &ev_b);
                }
            }
        }
    }
}

void field_ops_update_world(ServerWorld *world) {
    check_tank_ramming(world);

    uint32_t dt_ms = 1000 / TICK_RATE;
    int32_t wind_step = (int32_t)(world->env.wind_speed_mm_s / TICK_RATE);
    PacketSmokeSync spkt = { .type = PACKET_SMOKE_SYNC };

    for (int s = 0; s < MAX_SMOKE_CLOUDS; s++) {
        ActiveSmokeCloud *sc = &world->smokes[s];
        if (!sc->active) continue;
        if (sc->remaining_ms <= dt_ms) { sc->active = false; continue; }
        sc->remaining_ms -= dt_ms;
        sc->pos.x += (wind_step * fixed_cos(world->env.wind_dir_yaw)) >> TRIG_SHIFT;
        sc->pos.y += (wind_step * fixed_sin(world->env.wind_dir_yaw)) >> TRIG_SHIFT;
        sc->radius_mm += 150;

        if (spkt.cloud_count < MAX_SMOKE_CLOUDS) {
            SmokeCloudNet *cn = &spkt.clouds[spkt.cloud_count++];
            cn->pos = sc->pos;
            cn->radius_mm = (uint16_t)(sc->radius_mm > 65000 ? 65000 : sc->radius_mm);
            cn->density_pct = (uint8_t)((sc->remaining_ms * 100) / sc->total_ms);
        }
    }

    PacketWreckSync wpkt = { .type = PACKET_WRECK_SYNC };
    for (int w = 0; w < MAX_WRECKS; w++) {
        ActiveWreck *wk = &world->wrecks[w];
        if (!wk->active) continue;
        if (wk->remaining_ms <= dt_ms) { wk->active = false; continue; }
        wk->remaining_ms -= dt_ms;

        if (wpkt.wreck_count < MAX_WRECKS) {
            WreckNet *wn = &wpkt.wrecks[wpkt.wreck_count++];
            wn->pos = wk->pos;
            wn->hull_yaw = wk->hull_yaw;
            wn->vehicle_class = wk->vehicle_class;
        }
    }

    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (world->players[i].is_connected && world->players[i].in_battle && world->players[i].peer) {
            enet_peer_send(world->players[i].peer, 1, enet_packet_create(&spkt, sizeof(spkt), ENET_PACKET_FLAG_UNSEQUENCED));
            enet_peer_send(world->players[i].peer, 1, enet_packet_create(&wpkt, sizeof(wpkt), ENET_PACKET_FLAG_UNSEQUENCED));
        }
    }
}

void combat_handle_assist_repair(ServerWorld *world, uint8_t helper_id, uint8_t ally_id) {
    if (helper_id >= MAX_PLAYERS || ally_id >= MAX_PLAYERS || helper_id == ally_id) return;
    ServerPlayer *helper = &world->players[helper_id];
    ServerPlayer *ally = &world->players[ally_id];
    if (!helper->is_connected || !ally->is_connected || !helper->in_battle || !ally->in_battle) return;
    if (helper->team_id != ally->team_id || ally->crew.posts[POST_COMMANDER].health == 0) return;

    bool immobilized = (ally->is_bogged_down || (ally->state_flags & STATE_FLAG_BOGGED_DOWN));
    bool needs_help = (ally->condition_pct < 100 || immobilized);
    for (int i = 0; i < POST_COUNT; i++) if (ally->crew.posts[i].health < 100) needs_help = true;
    if (!needs_help) return;

    if (vec2i_dist_sq(helper->pos, ally->pos) <= (uint64_t)15000 * 15000) {
        if (immobilized) {
            ally->is_bogged_down = false;
            ally->state_flags &= ~STATE_FLAG_BOGGED_DOWN;
            PacketPositionCorrection corr = { .type = PACKET_POSITION_CORRECTION, .valid_pos = ally->pos, .status_flags = ally->state_flags };
            snprintf(corr.reason, sizeof(corr.reason), "RECOVERED / FLIPPED BACK BY ALLY P%u!", helper_id);
            enet_peer_send(ally->peer, 0, enet_packet_create(&corr, sizeof(corr), ENET_PACKET_FLAG_RELIABLE));
        }
        ally->condition_pct = (ally->condition_pct + 25 > 100) ? 100 : (ally->condition_pct + 25);
        for (int i = 0; i < POST_COUNT; i++) {
            if (ally->crew.posts[i].health > 0) {
                uint16_t hp = ally->crew.posts[i].health + 20;
                ally->crew.posts[i].health = (hp > 100) ? 100 : (uint8_t)hp;
            }
        }
        crew_recalculate_efficiency(&ally->crew);

        PacketRepairNotify rep_ntf = { .type = PACKET_REPAIR_NOTIFY, .helper_id = helper_id, .new_condition_pct = ally->condition_pct };
        for (int i = 0; i < POST_COUNT; i++) rep_ntf.post_hp[i] = ally->crew.posts[i].health;
        enet_peer_send(ally->peer, 0, enet_packet_create(&rep_ntf, sizeof(rep_ntf), ENET_PACKET_FLAG_RELIABLE));

        helper->session_score += 250;
        PacketRewardUpdate rew = { .type = PACKET_REWARD_UPDATE, .total_score = helper->session_score, .last_delta = 250, .reason = 2 };
        enet_peer_send(helper->peer, 0, enet_packet_create(&rew, sizeof(rew), ENET_PACKET_FLAG_RELIABLE));
        logger_log(LOG_INFO, "P%u assisted/recovered ally P%u (+250 pts)", helper_id, ally_id);
    }
}

void combat_handle_self_repair(ServerWorld *world, uint8_t player_id) {
    if (player_id >= MAX_PLAYERS) return;
    ServerPlayer *p = &world->players[player_id];
    if (!p->is_connected || !p->in_battle || p->crew.posts[POST_COMMANDER].health == 0) return;
    if (p->speed_mm_s > 100 || p->speed_mm_s < -100) return;

    p->condition_pct = (p->condition_pct + 35 > 100) ? 100 : (p->condition_pct + 35);
    for (int i = 0; i < POST_COUNT; i++) {
        if (p->crew.posts[i].health > 0) {
            uint16_t hp = p->crew.posts[i].health + 30;
            p->crew.posts[i].health = (hp > 100) ? 100 : (uint8_t)hp;
        }
    }
    crew_recalculate_efficiency(&p->crew);
    logger_log(LOG_INFO, "P%u completed field self-repair -> Hull HP: %u%%", player_id, p->condition_pct);
}
