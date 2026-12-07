/**
 * @file combat_sim.c
 * @brief Боевая симуляция сервера: стрельба, баллистика попаданий, неполная БК,
 * тараны, дымовые завесы, остовы уничтоженной техники, саморемонт и буксировка.
 */

#include <stdio.h>
#include "server_state.h"
#include "logger.h"
#include "../common/physics_collision.h"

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

static void combat_spawn_smoke(ServerWorld *world, Vec2i pos, uint32_t radius_mm, uint32_t duration_ms) {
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
    combat_spawn_smoke(world, drop_pos, 32000, 25000);
    logger_log(LOG_COMBAT, "P%u launched smoke grenade (left: %u)", player_id, p->smoke_grenades);
}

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

    // Ограничение угла возвышения (-6° .. +45°) для защиты от некорректных пакетов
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
            pr->z_mm = ground_z + 2050; // Высота оси ствола (~2.05 м над грунтом)
            pr->vz_mm_s = (int32_t)(((int64_t)pr->spec.muzzle_vel_mm_s * fixed_sin(aim_pitch)) >> TRIG_SHIFT);
            pr->max_dist_mm = (pr->spec.type == SHELL_SMOKE) ? (350 * METER_MM)
                            : ((pr->spec.type == SHELL_MG) ? (900 * METER_MM) : (2200 * METER_MM));
            shooter->last_fire_tick = world->current_tick;
            break;
        }
    }
}

static void combat_check_tank_collisions(ServerWorld *world) {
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

void combat_update_projectiles(ServerWorld *world) {
    combat_check_tank_collisions(world);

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

        // Вертикальная баллистика (парабола под действием силы тяжести g = 9810 мм/с^2)
        int32_t next_z = pr->z_mm + (pr->vz_mm_s / TICK_RATE);
        pr->vz_mm_s -= (9810 / TICK_RATE);

        // 1. Проверка падения снаряда в грунт (недолет или навесной удар)
        int32_t terrain_z = map_get_elevation_mm(&world->world_map, next_pos);
        if (next_z <= terrain_z) {
            if (pr->spec.type == SHELL_SMOKE) {
                combat_spawn_smoke(world, next_pos, 35000, 28000);
            } else if (pr->spec.type != SHELL_MG) {
                PacketCombatEvent ev = {
                    .type = PACKET_COMBAT_EVENT, .shooter_id = pr->shooter_id, .target_id = 255,
                    .shell_type = (uint8_t)pr->spec.type, .outcome = HIT_NON_PENETRATION, .impact_pos = next_pos
                };
                notify_combat_event(world, &ev);
            }
            pr->active = false;
            continue;
        }

        // 2. Проверка попадания в здание (высота зданий 8000 мм = 8 м)
        if (next_z < terrain_z + 8000 && !map_has_line_of_sight(&world->world_map, pr->pos, next_pos)) {
            if (pr->spec.type == SHELL_SMOKE) combat_spawn_smoke(world, next_pos, 35000, 28000);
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

        if (!map_has_line_of_sight(&world->world_map, pr->pos, next_pos)) {
            if (pr->spec.type == SHELL_SMOKE) combat_spawn_smoke(world, next_pos, 35000, 28000);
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

            ObstacleBox tank_box = {
            int32_t tgt_ground_z = map_get_elevation_mm(&world->world_map, tgt->pos);
            VehicleHitbox3D hb = ballistics_get_hitbox_by_class(tgt->vehicle_class);

            HitZone exact_zone = ZONE_HULL_FRONT;
            int32_t impact_angle = 0;
            bool is_hit = false;

            // 1. Сначала проверяем попадание в башню (верхний ярус, повернутый на turret_yaw)
            if (ballistics_raycast_obb(pr->pos, pr->z_mm, next_pos, next_z,
                                       tgt->pos, tgt_ground_z + hb.hull_height_mm,
                                       tgt_ground_z + hb.hull_height_mm + hb.turret_height_mm,
                                       tgt->turret_yaw, hb.turret_half_len_mm, hb.turret_half_wid_mm,
                                       &exact_zone, &impact_angle)) {
                exact_zone = ZONE_TURRET;
                is_hit = true;
            }
            // 2. Если в башню не попали — проверяем нижний ярус (корпус, повернутый на hull_yaw)
            else if (ballistics_raycast_obb(pr->pos, pr->z_mm, next_pos, next_z,
                                            tgt->pos, tgt_ground_z + 250,
                                            tgt_ground_z + hb.hull_height_mm,
                                            tgt->hull_yaw, hb.hull_half_len_mm, hb.hull_half_wid_mm,
                                            &exact_zone, &impact_angle)) {
                is_hit = true;
            }

            if (is_hit) {
                if (pr->spec.type == SHELL_SMOKE) {
                    combat_spawn_smoke(world, tgt->pos, 35000, 28000);
                    pr->active = false;
                    hit_tank = true;
                    break;
                }

                uint32_t dist = vec2i_dist(pr->start_pos, tgt->pos);
                HitResult hr = ballistics_resolve_hit_3d(&pr->spec, &tgt->armor,
                                                         exact_zone, impact_angle, hb.front_slope_deg,
                                                         dist, &world->battle_seed);

                // Неполная или пустая боеукладка пропорционально снижает риск детонации БК
                if (hr.ammo_rack_detonated) {
                    uint32_t shells_left = tgt->ammo_ap + tgt->ammo_he + tgt->ammo_smoke;
                    if (shells_left == 0 || (xorshift32(&world->battle_seed) % 80) >= shells_left) {
                        hr.ammo_rack_detonated = false;
                    }
                }

                uint8_t hit_post = 255;
                uint8_t post_dmg = 0;
                uint8_t cflags = 0;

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

                uint32_t dist = vec2i_dist(pr->start_pos, tgt->pos);
                HitResult hr = ballistics_resolve_hit(&pr->spec, &tgt->armor,
                                                      pr->dir_yaw, tgt->hull_yaw, dist, &world->battle_seed);

                // Неполная или пустая боеукладка пропорционально снижает риск детонации БК
                if (hr.ammo_rack_detonated) {
                    uint32_t shells_left = tgt->ammo_ap + tgt->ammo_he + tgt->ammo_smoke;
                    if (shells_left == 0 || (xorshift32(&world->battle_seed) % 80) >= shells_left) {
                        hr.ammo_rack_detonated = false;
                    }
                }

                uint8_t hit_post = 255;
                uint8_t post_dmg = 0;
                uint8_t cflags = 0;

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

                if (pr->spec.type == SHELL_MG && (tgt->state_flags & STATE_FLAG_COMMANDER_EXPOSED)) {
                    hit_post = POST_COMMANDER;
                    post_dmg = 35;
                    hr.outcome = HIT_PENETRATION;
                    hr.internal_damage = 5;
                }

                crew_apply_hit(&tgt->crew, hit_post, post_dmg, hr.concussion_power);
                bool destroyed = (tgt->crew.posts[POST_COMMANDER].health == 0 || tgt->condition_pct == 0);
                if (destroyed) combat_spawn_wreck(world, tgt->pos, tgt->hull_yaw, tgt->vehicle_class);

                logger_log(LOG_COMBAT, "P%u -> P%u | Zone:%u | Pen:%u/%u | Flags:0x%X | Dead:%d",
                           pr->shooter_id, t, hr.hit_zone, hr.actual_pen_mm, hr.effective_armor_mm, cflags, destroyed);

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
        if (pr->active && tpkt.tracer_count < MAX_TRACERS) {
            tpkt.tracers[tpkt.tracer_count++] = (TracerNet){
                .pos = pr->pos, .z_mm = pr->z_mm, .shell_type = (uint8_t)pr->spec.type
            };
        }
        if (vec2i_dist(pr->start_pos, pr->pos) >= pr->max_dist_mm) {
            if (pr->spec.type == SHELL_SMOKE) combat_spawn_smoke(world, pr->pos, 35000, 28000);
            pr->active = false;
        }
    }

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
            enet_peer_send(world->players[i].peer, 1,
                           enet_packet_create(&spkt, sizeof(spkt), ENET_PACKET_FLAG_UNSEQUENCED));
            enet_peer_send(world->players[i].peer, 1,
                           enet_packet_create(&wpkt, sizeof(wpkt), ENET_PACKET_FLAG_UNSEQUENCED));
            enet_peer_send(world->players[i].peer, 1,
                           enet_packet_create(&tpkt, sizeof(tpkt), ENET_PACKET_FLAG_UNSEQUENCED));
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
    for (int i = 0; i < POST_COUNT; i++) {
        if (ally->crew.posts[i].health < 100) needs_help = true;
    }
    if (!needs_help) return;

    if (vec2i_dist_sq(helper->pos, ally->pos) <= (uint64_t)15000 * 15000) {
        if (immobilized) {
            ally->is_bogged_down = false;
            ally->state_flags &= ~STATE_FLAG_BOGGED_DOWN;
            PacketPositionCorrection corr = {
                .type = PACKET_POSITION_CORRECTION, .valid_pos = ally->pos, .status_flags = ally->state_flags
            };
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

        PacketRepairNotify rep_ntf = {
            .type = PACKET_REPAIR_NOTIFY, .helper_id = helper_id, .new_condition_pct = ally->condition_pct
        };
        for (int i = 0; i < POST_COUNT; i++) rep_ntf.post_hp[i] = ally->crew.posts[i].health;
        enet_peer_send(ally->peer, 0, enet_packet_create(&rep_ntf, sizeof(rep_ntf), ENET_PACKET_FLAG_RELIABLE));

        uint32_t bonus = 250;
        helper->session_score += bonus;
        PacketRewardUpdate rew = {
            .type = PACKET_REWARD_UPDATE, .total_score = helper->session_score, .last_delta = bonus, .reason = 2
        };
        enet_peer_send(helper->peer, 0, enet_packet_create(&rew, sizeof(rew), ENET_PACKET_FLAG_RELIABLE));
        logger_log(LOG_INFO, "P%u assisted/recovered ally P%u (+%u pts)", helper_id, ally_id, bonus);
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
