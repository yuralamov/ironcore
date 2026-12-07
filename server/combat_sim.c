/**
 * @file combat_sim.c
 * @brief Боевая баллистика сервера: спавн снарядов, 3D-парабола с гравитацией,
 * многозонные OBB-хитбоксы корпуса и башни, расчет пробития и рассылка трассеров.
 */

#include <stdio.h>
#include "server_state.h"
#include "logger.h"

static uint8_t pick_post_by_zone(HitZone zone, uint32_t *rng) {
    uint32_t r = xorshift32(rng) % 100;
    switch (zone) {
        case ZONE_HULL_FRONT: return POST_DRIVER;
        case ZONE_TURRET:     return (r < 45) ? POST_COMMANDER : POST_GUNNER;
        case ZONE_HULL_SIDE:  return (r < 60) ? POST_LOADER : POST_GUNNER;
        case ZONE_HULL_REAR:
        default:              return 255;
    }
}

void combat_spawn_projectile(ServerWorld *world, uint8_t shooter_id, uint8_t shell_type, int32_t aim_yaw, int32_t aim_pitch) {
    ServerPlayer *shooter = &world->players[shooter_id];
    if (!shooter->is_connected || !shooter->has_reported || !shooter->in_battle) return;
    if (shooter->crew.posts[POST_COMMANDER].health == 0) return;

    if (shell_type == SHELL_AP) {
        if (shooter->ammo_ap == 0) return;
        shooter->ammo_ap--;
    } else if (shell_type == SHELL_SMOKE) {
        if (shooter->ammo_smoke == 0) return;
        shooter->ammo_smoke--;
    } else if (shell_type == SHELL_MG) {
        if (shooter->ammo_mg == 0) return;
        shooter->ammo_mg--;
    } else {
        if (shooter->ammo_he == 0) return;
        shooter->ammo_he--;
    }

    int32_t min_p = -deg_to_angle(6);
    int32_t max_p = deg_to_angle(45);
    if (aim_pitch < min_p) aim_pitch = min_p;
    if (aim_pitch > max_p) aim_pitch = max_p;

    int32_t ground_z = map_get_elevation_mm(&world->world_map, shooter->pos);

    for (int k = 0; k < MAX_PROJECTILES; k++) {
        ActiveProjectile *pr = &world->projectiles[k];
        if (!pr->active) {
            pr->active = true;
            pr->shooter_id = shooter_id;
            pr->shooter_team = shooter->team_id;
            pr->spec = ballistics_get_default_shell((ShellType)shell_type);
            pr->dir_yaw = angle_norm(aim_yaw);
            pr->start_pos = (Vec2i){
                shooter->pos.x + ((3500 * fixed_cos(pr->dir_yaw)) >> TRIG_SHIFT),
                shooter->pos.y + ((3500 * fixed_sin(pr->dir_yaw)) >> TRIG_SHIFT)
            };
            pr->pos = pr->start_pos;
            pr->z_mm = ground_z + 2050;
            pr->vz_mm_s = (int32_t)(((int64_t)pr->spec.muzzle_vel_mm_s * fixed_sin(aim_pitch)) >> TRIG_SHIFT);
            pr->max_dist_mm = (pr->spec.type == SHELL_SMOKE) ? (350 * METER_MM)
                            : ((pr->spec.type == SHELL_MG) ? (900 * METER_MM) : (2200 * METER_MM));
            shooter->last_fire_tick = world->current_tick;
            break;
        }
    }
}

void combat_update_projectiles(ServerWorld *world) {
    field_ops_update_world(world);
    PacketTracerSync tpkt = { .type = PACKET_TRACER_SYNC };

    for (int i = 0; i < MAX_PROJECTILES; i++) {
        ActiveProjectile *pr = &world->projectiles[i];
        if (!pr->active) continue;

        int32_t step_mm = (int32_t)(pr->spec.muzzle_vel_mm_s / TICK_RATE);
        int32_t wind_step_mm = (int32_t)(world->env.wind_speed_mm_s / TICK_RATE);
        Vec2i next_pos = {
            .x = pr->pos.x + ((step_mm * fixed_cos(pr->dir_yaw)) >> TRIG_SHIFT)
                           + ((wind_step_mm * fixed_cos(world->env.wind_dir_yaw)) >> TRIG_SHIFT),
            .y = pr->pos.y + ((step_mm * fixed_sin(pr->dir_yaw)) >> TRIG_SHIFT)
                           + ((wind_step_mm * fixed_sin(world->env.wind_dir_yaw)) >> TRIG_SHIFT)
        };

        int32_t next_z = pr->z_mm + (pr->vz_mm_s / TICK_RATE);
        pr->vz_mm_s -= (9810 / TICK_RATE);

        int32_t terrain_z = map_get_elevation_mm(&world->world_map, next_pos);
        if (next_z <= terrain_z) {
            if (pr->spec.type == SHELL_SMOKE) field_ops_spawn_smoke(world, next_pos, 35000, 28000);
            else if (pr->spec.type != SHELL_MG) {
                PacketCombatEvent ev = {
                    .type = PACKET_COMBAT_EVENT, .shooter_id = pr->shooter_id, .target_id = 255,
                    .shell_type = (uint8_t)pr->spec.type, .outcome = HIT_NON_PENETRATION, .impact_pos = next_pos
                };
                notify_combat_event(world, &ev);
            }
            pr->active = false;
            continue;
        }

        if (next_z < terrain_z + 8000 && !map_has_line_of_sight(&world->world_map, pr->pos, next_pos)) {
            if (pr->spec.type == SHELL_SMOKE) field_ops_spawn_smoke(world, next_pos, 35000, 28000);
            else {
                PacketCombatEvent ev = {
                    .type = PACKET_COMBAT_EVENT, .shooter_id = pr->shooter_id, .target_id = 255,
                    .shell_type = (uint8_t)pr->spec.type, .outcome = HIT_NON_PENETRATION, .impact_pos = next_pos
                };
                notify_combat_event(world, &ev);
            }
            pr->active = false;
            continue;
        }

        bool hit_tank = false;
        for (int t = 0; t < MAX_PLAYERS; t++) {
            ServerPlayer *tgt = &world->players[t];
            if (t == pr->shooter_id || !tgt->is_connected || !tgt->has_reported || !tgt->in_battle) continue;
            if (tgt->crew.posts[POST_COMMANDER].health == 0) continue;

            int32_t tgt_ground_z = map_get_elevation_mm(&world->world_map, tgt->pos);
            VehicleHitbox3D hb = ballistics_get_hitbox_by_class(tgt->vehicle_class);
            HitZone exact_zone = ZONE_HULL_FRONT;
            int32_t impact_angle = 0;
            bool is_hit = false;

            if (ballistics_raycast_obb(pr->pos, pr->z_mm, next_pos, next_z,
                                       tgt->pos, tgt_ground_z + hb.hull_height_mm,
                                       tgt_ground_z + hb.hull_height_mm + hb.turret_height_mm,
                                       tgt->turret_yaw, hb.turret_half_len_mm, hb.turret_half_wid_mm,
                                       &exact_zone, &impact_angle)) {
                exact_zone = ZONE_TURRET;
                is_hit = true;
            } else if (ballistics_raycast_obb(pr->pos, pr->z_mm, next_pos, next_z,
                                              tgt->pos, tgt_ground_z + 250,
                                              tgt_ground_z + hb.hull_height_mm,
                                              tgt->hull_yaw, hb.hull_half_len_mm, hb.hull_half_wid_mm,
                                              &exact_zone, &impact_angle)) {
                is_hit = true;
            }

            if (is_hit) {
                if (pr->spec.type == SHELL_SMOKE) {
                    field_ops_spawn_smoke(world, tgt->pos, 35000, 28000);
                    pr->active = false;
                    hit_tank = true;
                    break;
                }

                uint32_t dist = vec2i_dist(pr->start_pos, tgt->pos);
                HitResult hr = ballistics_resolve_hit_3d(&pr->spec, &tgt->armor,
                                                         exact_zone, impact_angle, hb.front_slope_deg,
                                                         dist, &world->battle_seed);

                if (hr.ammo_rack_detonated) {
                    uint32_t shells_left = tgt->ammo_ap + tgt->ammo_he + tgt->ammo_smoke;
                    if (shells_left == 0 || (xorshift32(&world->battle_seed) % 80) >= shells_left) {
                        hr.ammo_rack_detonated = false;
                    }
                }

                uint8_t hit_post = 255, post_dmg = 0, cflags = 0;
                if (hr.ammo_rack_detonated) {
                    cflags |= COMBAT_FLAG_AMMO_RACK;
                    tgt->condition_pct = 0;
                    tgt->crew.posts[POST_COMMANDER].health = 0;
                } else {
                    if (hr.engine_hit) cflags |= COMBAT_FLAG_ENGINE_HIT;
                    if (hr.fuel_leak)  cflags |= COMBAT_FLAG_FUEL_LEAK;
                    if (hr.internal_damage > 0) {
                        tgt->condition_pct = (tgt->condition_pct > hr.internal_damage)
                                             ? (tgt->condition_pct - hr.internal_damage) : 0;
                        if (hr.outcome == HIT_PENETRATION) {
                            hit_post = pick_post_by_zone(hr.hit_zone, &world->battle_seed);
                            post_dmg = (pr->spec.type == SHELL_AP) ? 85 : hr.internal_damage;
                        }
                    }
                }

                if (pr->spec.type == SHELL_MG && (tgt->state_flags & STATE_FLAG_COMMANDER_EXPOSED) &&
                    exact_zone == ZONE_TURRET) {
                    hit_post = POST_COMMANDER;
                    post_dmg = 35;
                    hr.outcome = HIT_PENETRATION;
                    hr.internal_damage = 5;
                }

                crew_apply_hit(&tgt->crew, hit_post, post_dmg, hr.concussion_power);
                bool destroyed = (tgt->crew.posts[POST_COMMANDER].health == 0 || tgt->condition_pct == 0);
                if (destroyed) combat_spawn_wreck(world, tgt->pos, tgt->hull_yaw, tgt->vehicle_class);

                logger_log(LOG_COMBAT, "P%u -> P%u | Zone:%u | Ang:%d | Pen:%u/%u | Dead:%d",
                           pr->shooter_id, t, hr.hit_zone, (impact_angle * 360) / ANGLE_FULL,
                           hr.actual_pen_mm, hr.effective_armor_mm, destroyed);

                PacketCombatEvent ev = {
                    .type = PACKET_COMBAT_EVENT, .shooter_id = pr->shooter_id, .target_id = (uint8_t)t,
                    .shell_type = (uint8_t)pr->spec.type, .outcome = (uint8_t)hr.outcome,
                    .hit_zone = (uint8_t)hr.hit_zone, .combat_flags = cflags,
                    .impact_pos = tgt->pos, .concussion_power = hr.concussion_power,
                    .internal_damage = hr.internal_damage, .hit_post = hit_post, .target_destroyed = destroyed
                };
                notify_combat_event(world, &ev);

                if (destroyed && pr->shooter_team != tgt->team_id) {
                    uint32_t reward = tgt->tank_stats.total_value;
                    world->players[pr->shooter_id].session_score += reward;
                    PacketRewardUpdate rew = {
                        .type = PACKET_REWARD_UPDATE, .total_score = world->players[pr->shooter_id].session_score,
                        .last_delta = reward, .reason = 1
                    };
                    enet_peer_send(world->players[pr->shooter_id].peer, 0,
                                   enet_packet_create(&rew, sizeof(rew), ENET_PACKET_FLAG_RELIABLE));
                }

                pr->active = false;
                hit_tank = true;
                break;
            }
        }
        if (hit_tank) continue;

        pr->pos = next_pos;
        pr->z_mm = next_z;
        if (vec2i_dist(pr->start_pos, pr->pos) >= pr->max_dist_mm) {
            if (pr->spec.type == SHELL_SMOKE) field_ops_spawn_smoke(world, pr->pos, 35000, 28000);
            pr->active = false;
        } else if (tpkt.tracer_count < MAX_TRACERS) {
            tpkt.tracers[tpkt.tracer_count++] = (TracerNet){
                .pos = pr->pos, .z_mm = pr->z_mm, .shell_type = (uint8_t)pr->spec.type
            };
        }
    }

    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (world->players[i].is_connected && world->players[i].in_battle && world->players[i].peer) {
            enet_peer_send(world->players[i].peer, 1,
                           enet_packet_create(&tpkt, sizeof(tpkt), ENET_PACKET_FLAG_UNSEQUENCED));
        }
    }
}
