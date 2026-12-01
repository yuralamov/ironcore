#include <stdio.h>
#include "server_state.h"

static void notify_combat_event(ServerWorld *world, const PacketCombatEvent *ev) {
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

void combat_spawn_projectile(ServerWorld *world, uint8_t shooter_id, uint8_t shell_type, int32_t aim_yaw) {
    ServerPlayer *shooter = &world->players[shooter_id];
    if (!shooter->is_connected || !shooter->has_reported || shooter->crew.posts[POST_COMMANDER].health == 0) {
        return;
    }

    for (int k = 0; k < MAX_PROJECTILES; k++) {
        ActiveProjectile *pr = &world->projectiles[k];
        if (!pr->active) {
            pr->active = true;
            pr->shooter_id = shooter_id;
            pr->shooter_team = shooter->team_id;
            pr->spec = ballistics_get_default_shell((ShellType)shell_type);
            pr->dir_yaw = angle_norm(aim_yaw);
            // Старт снаряда на срезе ствола (3.5 м от центра танка)
            pr->start_pos = (Vec2i){
                shooter->pos.x + ((3500 * fixed_cos(pr->dir_yaw)) >> TRIG_SHIFT),
                shooter->pos.y + ((3500 * fixed_sin(pr->dir_yaw)) >> TRIG_SHIFT)
            };
            pr->pos = pr->start_pos;
            pr->max_dist_mm = 1500 * METER_MM;
            break;
        }
    }
}

void combat_update_projectiles(ServerWorld *world) {
    for (int i = 0; i < MAX_PROJECTILES; i++) {
        ActiveProjectile *pr = &world->projectiles[i];
        if (!pr->active) continue;

        int32_t step_mm = (int32_t)(pr->spec.muzzle_vel_mm_s / TICK_RATE);
        Vec2i next_pos = {
            .x = pr->pos.x + ((step_mm * fixed_cos(pr->dir_yaw)) >> TRIG_SHIFT),
            .y = pr->pos.y + ((step_mm * fixed_sin(pr->dir_yaw)) >> TRIG_SHIFT)
        };

        // 1. Проверка столкновения со зданиями/стенами
        if (!map_has_line_of_sight(&world->world_map, pr->pos, next_pos)) {
            PacketCombatEvent ev = {
                .type = PACKET_COMBAT_EVENT,
                .shooter_id = pr->shooter_id,
                .target_id = 255,
                .shell_type = (uint8_t)pr->spec.type,
                .outcome = HIT_NON_PENETRATION,
                .impact_pos = next_pos
            };
            notify_combat_event(world, &ev);
            pr->active = false;
            continue;
        }

        // 2. Проверка попадания в танки
        bool hit_tank = false;
        for (int t = 0; t < MAX_PLAYERS; t++) {
            ServerPlayer *tgt = &world->players[t];
            if (t == pr->shooter_id || !tgt->is_connected || !tgt->has_reported) continue;
            if (tgt->crew.posts[POST_COMMANDER].health == 0) continue;
            
            ObstacleBox tank_box = {
                tgt->pos.x - TANK_RADIUS_MM, tgt->pos.y - TANK_RADIUS_MM,
                tgt->pos.x + TANK_RADIUS_MM, tgt->pos.y + TANK_RADIUS_MM
            };
            if (line_intersects_box(pr->pos, next_pos, &tank_box)) {
                uint32_t dist = vec2i_dist(pr->start_pos, tgt->pos);
                HitResult hr = ballistics_resolve_hit(&pr->spec, &tgt->armor,
                                                      pr->dir_yaw, tgt->hull_yaw, dist, &world->battle_seed);
            
                uint8_t hit_post = 255;
                uint8_t post_dmg = 0;
            
                if (hr.internal_damage > 0) {
                    tgt->condition_pct = (tgt->condition_pct > hr.internal_damage)
                                         ? (tgt->condition_pct - hr.internal_damage) : 0;
                    if (hr.outcome == HIT_PENETRATION) {
                        // Выбираем случайный пост экипажа, пораженный конусом осколков (0..3)
                        hit_post = (uint8_t)(xorshift32(&world->battle_seed) % POST_COUNT);
                        post_dmg = hr.internal_damage;
                    }
                }
            
                // Применяем урон по посту и общую фугасную контузию
                crew_apply_hit(&tgt->crew, hit_post, post_dmg, hr.concussion_power);
            
                bool destroyed = (tgt->crew.posts[POST_COMMANDER].health == 0 || tgt->condition_pct == 0);
                printf("[COMBAT] P%u hit P%u (%s) | Pen: %umm vs Armor: %umm | Post: %u | Destroyed: %d\n",
                       pr->shooter_id, t, (pr->spec.type == SHELL_AP) ? "AP" : "HE",
                       hr.actual_pen_mm, hr.effective_armor_mm, hit_post, destroyed);
            
                PacketCombatEvent ev = {
                    .type = PACKET_COMBAT_EVENT,
                    .shooter_id = pr->shooter_id,
                    .target_id = (uint8_t)t,
                    .shell_type = (uint8_t)pr->spec.type,
                    .outcome = (uint8_t)hr.outcome,
                    .impact_pos = tgt->pos,
                    .concussion_power = hr.concussion_power,
                    .internal_damage = hr.internal_damage,
                    .hit_post = hit_post,
                    .target_destroyed = destroyed
                };
                notify_combat_event(world, &ev);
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
