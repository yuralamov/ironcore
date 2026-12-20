/**
 * @file net_client.c
 * @brief Сетевой модуль клиента: прием пакетов мира, синхронизация Ангара/базы и автопереключение БК.
 */

#include <stdio.h>
#include <string.h>
#include "client_state.h"
#include "asset_store.h"

bool net_init(ClientApp *app, const char *server_ip) {
    if (enet_initialize() != 0) return false;

    app->host = enet_host_create(NULL, 1, 2, 0, 0);
    if (!app->host) {
        enet_deinitialize();
        return false;
    }

    ENetAddress address = {0};
    enet_address_set_host(&address, server_ip);
    address.port = (app->cfg_server_port > 0) ? app->cfg_server_port : SERVER_PORT;

    app->peer = enet_host_connect(app->host, &address, 2, 0);
    if (!app->peer) {
        enet_host_destroy(app->host);
        enet_deinitialize();
        return false;
    }

    app->my_id = 255;
    return true;
}

static void auto_switch_depleted_shell(ClientApp *app) {
    uint16_t cur_cnt = (app->selected_shell == SHELL_AP) ? app->ammo_ap :
                       ((app->selected_shell == SHELL_HE) ? app->ammo_he : app->ammo_smoke);
    if (cur_cnt > 0) return;

    uint8_t cand = app->prev_selected_shell;
    uint16_t cand_cnt = (cand == SHELL_AP) ? app->ammo_ap :
                        ((cand == SHELL_HE) ? app->ammo_he : app->ammo_smoke);
    if (cand != 0 && cand != app->selected_shell && cand_cnt > 0) {
        app->selected_shell = cand;
        snprintf(app->combat_status_msg, sizeof(app->combat_status_msg),
                 "AMMO DEPLETED -> AUTO-SWITCHED SHELL!");
        return;
    }

    if (app->ammo_ap > 0)         app->selected_shell = SHELL_AP;
    else if (app->ammo_he > 0)    app->selected_shell = SHELL_HE;
    else if (app->ammo_smoke > 0) app->selected_shell = SHELL_SMOKE;
    else return;

    snprintf(app->combat_status_msg, sizeof(app->combat_status_msg),
             "AMMO DEPLETED -> AUTO-SWITCHED SHELL!");
}

void net_update(ClientApp *app, uint32_t now_ms) {
    ENetEvent event;
    while (enet_host_service(app->host, &event, 0) > 0) {
        switch (event.type) {
            case ENET_EVENT_TYPE_CONNECT: {
                app->connected = true;
                PacketLogin lg = { .type = PACKET_LOGIN };
                snprintf(lg.callsign, sizeof(lg.callsign), "%s", app->callsign);
                enet_peer_send(app->peer, 0,
                               enet_packet_create(&lg, sizeof(lg), ENET_PACKET_FLAG_RELIABLE));
                break;
            }
            case ENET_EVENT_TYPE_RECEIVE:
                if (event.packet->dataLength >= 1) {
                    uint8_t type = event.packet->data[0];

                    if (type == PACKET_WELCOME && event.packet->dataLength == sizeof(PacketWelcome)) {
                        PacketWelcome *w = (PacketWelcome *)event.packet->data;
                        app->my_id = w->player_id;
                        app->my_team = w->team_id;
                        app->max_speed_mm_s = w->max_speed_mm_s;
                        app->vision_range_mm = w->vision_range_mm;
                        app->radio_range_mm = w->radio_range_mm;
                        app->max_fuel_l = w->fuel_capacity_l;
                        app->fuel_ml = (uint32_t)w->fuel_capacity_l * 1000;
                        app->vehicle_value = w->total_value;
                        app->warn_flags = w->warn_flags;
                        app->bank_score = w->bank_score;
                        app->condition_pct = w->condition_pct;
                        app->vehicle_class = w->vehicle_class;
                        app->drive_type = w->drive_type;
                        app->battery_ah = w->battery_ah;
                        app->battery_charge_pct = 100.0f;

                        app->scenario_count = (w->scenario_count <= 16) ? w->scenario_count : 16;
                        bool matched = false;
                        for (uint8_t i = 0; i < app->scenario_count; i++) {
                            snprintf(app->scenario_ids[i], sizeof(app->scenario_ids[i]),
                                     "%s", w->scenario_ids[i]);
                            snprintf(app->scenario_names[i], sizeof(app->scenario_names[i]),
                                     "%s", w->scenario_names[i]);
                            if (strcmp(app->selected_scenario_id, app->scenario_ids[i]) == 0) {
                                matched = true;
                            }
                        }
                        if (!matched && app->scenario_count > 0) {
                            snprintf(app->selected_scenario_id, sizeof(app->selected_scenario_id),
                                     "%s", app->scenario_ids[0]);
                            asset_mkdir_parents("./client/var/last_scenario.txt");
                            FILE *sf = fopen("./client/var/last_scenario.txt", "w");
                            if (sf) {
                                fprintf(sf, "%s\n", app->selected_scenario_id);
                                fclose(sf);
                            }
                        }

                        if (w->map_bundle[0] != '\0' && strcmp(app->map.name, w->map_bundle) != 0) {
                            char map_dir[256] = {0};
                            const char *use_dir = asset_ensure_map_bundle(w->map_bundle,
                                                                          app->cfg_cdn_url,
                                                                          map_dir, sizeof(map_dir))
                                                  ? map_dir : w->map_bundle;
                            map_load_bundle(&app->map, use_dir);
                            snprintf(app->map.name, sizeof(app->map.name), "%s", w->map_bundle);

                            if (app->has_tactical_tex) {
                                UnloadTexture(app->tactical_tex);
                                app->has_tactical_tex = false;
                            }
                            char tex_path[300];
                            snprintf(tex_path, sizeof(tex_path), "%s/tactical_2d.png", use_dir);
                            if (FileExists(tex_path)) {
                                app->tactical_tex = LoadTexture(tex_path);
                                app->has_tactical_tex = (app->tactical_tex.id > 0);
                            }
                        }
                    }
                    else if (type == PACKET_INTEL_UPDATE && event.packet->dataLength >= 6) {
                        PacketIntelUpdate *intel = (PacketIntelUpdate *)event.packet->data;
                        for (uint8_t i = 0; i < intel->contact_count; i++) {
                            IntelContact *c = &intel->contacts[i];
                            TrackedContact *tc = &app->tracked[c->player_id];
                            tc->active = true;
                            tc->player_id = c->player_id;
                            tc->team_id = c->team_id;
                            tc->source = c->source;
                            tc->pos = c->pos;
                            tc->hull_yaw = c->hull_yaw;
                            tc->turret_yaw = c->turret_yaw;
                            tc->fuel_pct = c->fuel_pct;
                            tc->condition_pct = c->condition_pct;
                            tc->last_seen_ms = now_ms;
                            tc->vehicle_class = c->vehicle_class;
                        }
                    } else if (type == PACKET_REPAIR_NOTIFY && event.packet->dataLength == sizeof(PacketRepairNotify)) {
                        PacketRepairNotify *rn = (PacketRepairNotify *)event.packet->data;
                        app->condition_pct = rn->new_condition_pct;
                        app->engine_damaged = false;
                        app->fuel_leaking = false;
                        for (int i = 0; i < POST_COUNT; i++) app->crew.posts[i].health = rn->post_hp[i];
                        crew_recalculate_efficiency(&app->crew);
                        snprintf(app->combat_status_msg, sizeof(app->combat_status_msg),
                                 "ASSISTED BY ALLY P%u! Hull HP: %u%%", rn->helper_id, app->condition_pct);
                    } else if (type == PACKET_COMBAT_EVENT && event.packet->dataLength == sizeof(PacketCombatEvent)) {
                        PacketCombatEvent *ev = (PacketCombatEvent *)event.packet->data;
                        app->has_impact_fx = true;
                        app->last_impact_pos = ev->impact_pos;
                        app->last_impact_ms = now_ms;

                        const char *out_str = "HIT";
                        if (ev->outcome == HIT_RICOCHET) out_str = "RICOCHET!";
                        else if (ev->outcome == HIT_NON_PENETRATION) out_str = "NO PEN";
                        else if (ev->outcome == HIT_HE_CONCUSSION) out_str = "HE CONCUSSION!";
                        else if (ev->outcome == HIT_PENETRATION) out_str = "PENETRATION!";

                        if (ev->target_id == app->my_id) {
                            if (ev->combat_flags & COMBAT_FLAG_AMMO_RACK) {
                                app->condition_pct = 0;
                                app->crew.posts[POST_COMMANDER].health = 0;
                                app->is_destroyed = true;
                                snprintf(app->combat_status_msg, sizeof(app->combat_status_msg), "AMMO RACK DETONATED BY P%u!", ev->shooter_id);
                            } else {
                                if (ev->combat_flags & COMBAT_FLAG_ENGINE_HIT) app->engine_damaged = true;
                                if (ev->combat_flags & COMBAT_FLAG_FUEL_LEAK)  app->fuel_leaking = true;
                                uint8_t post_dmg = (ev->outcome == HIT_PENETRATION || (ev->combat_flags & COMBAT_FLAG_RAMMING)) ? ev->internal_damage : 0;
                                crew_apply_hit(&app->crew, ev->hit_post, post_dmg, ev->concussion_power);
                                app->condition_pct = (app->condition_pct > ev->internal_damage) ? (app->condition_pct - ev->internal_damage) : 0;
                                if (ev->target_destroyed || app->crew.posts[POST_COMMANDER].health == 0) {
                                    app->is_destroyed = true;
                                    snprintf(app->combat_status_msg, sizeof(app->combat_status_msg), "TANK DESTROYED BY P%u!", ev->shooter_id);
                                } else {
                                    snprintf(app->combat_status_msg, sizeof(app->combat_status_msg), "HIT BY P%u: %s", ev->shooter_id, out_str);
                                }
                            }
                        } else if (ev->shooter_id == app->my_id) {
                            snprintf(app->combat_status_msg, sizeof(app->combat_status_msg),
                                     ev->target_destroyed ? "TARGET P%u DESTROYED!" : "HIT P%u: %s", ev->target_id, out_str);
                        }
                    } else if (type == PACKET_REWARD_UPDATE && event.packet->dataLength == sizeof(PacketRewardUpdate)) {
                        PacketRewardUpdate *rew = (PacketRewardUpdate *)event.packet->data;
                        app->session_score = rew->total_score;
                        app->bank_score += rew->last_delta;
                        snprintf(app->combat_status_msg, sizeof(app->combat_status_msg), "REWARD: +%u PTS", rew->last_delta);
                    }
                    else if (type == PACKET_HANGAR_SYNC && event.packet->dataLength == sizeof(PacketHangarSync)) {
                        PacketHangarSync *hs = (PacketHangarSync *)event.packet->data;
                        snprintf(app->callsign, sizeof(app->callsign), "%s", hs->callsign);
                        app->bank_score = hs->bank_score;
                        app->crew_xp = hs->crew_xp;
                        app->active_chassis_id = hs->active_chassis_id;
                        memcpy(app->equipped_mods, hs->equipped_mods, sizeof(app->equipped_mods));
                        app->condition_pct = hs->vehicle_condition;
                        app->crew_med_status = hs->crew_med_status;
                        app->in_battle = hs->in_battle;
                        snprintf(app->hangar_msg, sizeof(app->hangar_msg), "%s", hs->status_msg);

                        app->ammo_ap = hs->ammo_ap;
                        app->ammo_he = hs->ammo_he;
                        app->ammo_smoke = hs->ammo_smoke;
                        app->ammo_mg = hs->ammo_mg;
                        app->smoke_grenades = hs->smoke_grenades;

                        if (app->in_battle) {
                            app->pos = (app->my_team == TEAM_ALPHA) ? app->map.spawn_alpha : app->map.spawn_bravo;
                            app->hull_yaw = (app->my_team == TEAM_ALPHA) ? app->map.spawn_alpha_yaw : app->map.spawn_bravo_yaw;
                            app->turret_yaw = app->hull_yaw;
                            app->drift_yaw = app->hull_yaw;
                            app->is_destroyed = false;
                            app->is_overturned = false;
                            app->engine_damaged = false;
                            app->fuel_leaking = false;
                            app->fuel_ml = (uint32_t)app->max_fuel_l * 1000;
                            crew_init_healthy(&app->crew);
                            snprintf(app->combat_status_msg, sizeof(app->combat_status_msg), "%s", hs->status_msg);
                        }
                    } else if (type == PACKET_POSITION_CORRECTION && event.packet->dataLength == sizeof(PacketPositionCorrection)) {
                        PacketPositionCorrection *pc = (PacketPositionCorrection *)event.packet->data;
                        app->pos = pc->valid_pos;
                        app->speed_mm_s = 0;
                        app->is_bogged_down = (pc->status_flags & STATE_FLAG_BOGGED_DOWN) != 0;
                        if (!app->is_bogged_down) app->is_overturned = false;
                        if (pc->reason[0] != '\0') snprintf(app->combat_status_msg, sizeof(app->combat_status_msg), "%s", pc->reason);
                    } else if (type == PACKET_ENV_SYNC && event.packet->dataLength == sizeof(PacketEnvSync)) {
                        PacketEnvSync *ep = (PacketEnvSync *)event.packet->data;
                        app->env.world_time_sec = ep->world_time_sec;
                        app->env.time_of_day = ep->time_of_day;
                        app->env.weather = ep->weather;
                        app->env.wind_dir_yaw = ep->wind_dir_yaw;
                        app->env.wind_speed_mm_s = ep->wind_speed_mm_s;
                        app->env.ground_wetness_pct = ep->ground_wetness_pct;
                    } else if (type == PACKET_SMOKE_SYNC && event.packet->dataLength == sizeof(PacketSmokeSync)) {
                        PacketSmokeSync *sp = (PacketSmokeSync *)event.packet->data;
                        app->smoke_count = (sp->cloud_count > MAX_SMOKE_CLOUDS) ? MAX_SMOKE_CLOUDS : sp->cloud_count;
                        memcpy(app->smokes, sp->clouds, app->smoke_count * sizeof(SmokeCloudNet));
                    } else if (type == PACKET_WRECK_SYNC && event.packet->dataLength == sizeof(PacketWreckSync)) {
                        PacketWreckSync *wp = (PacketWreckSync *)event.packet->data;
                        app->wreck_count = (wp->wreck_count > MAX_WRECKS) ? MAX_WRECKS : wp->wreck_count;
                        memcpy(app->wrecks, wp->wrecks, app->wreck_count * sizeof(WreckNet));
                    } else if (type == PACKET_TRACER_SYNC && event.packet->dataLength == sizeof(PacketTracerSync)) {
                        PacketTracerSync *tp = (PacketTracerSync *)event.packet->data;
                        app->tracer_count = (tp->tracer_count > MAX_TRACERS) ? MAX_TRACERS : tp->tracer_count;
                        memcpy(app->tracers, tp->tracers, app->tracer_count * sizeof(TracerNet));
                    }
                }
                enet_packet_destroy(event.packet);
                break;

            case ENET_EVENT_TYPE_DISCONNECT:
                app->connected = false;
                break;
            default:
                break;
        }
    }

    if (app->connected && app->in_battle && (now_ms - app->last_net_time >= (1000 / TICK_RATE))) {
        app->last_net_time = now_ms;
        app->client_tick++;

        uint8_t flags = 0;
        if (app->commander_exposed) flags |= STATE_FLAG_COMMANDER_EXPOSED;
        if (app->engine_running)    flags |= STATE_FLAG_ENGINE_RUNNING;
        if (app->camo_net)          flags |= STATE_FLAG_CAMO_NET_ACTIVE;
        if (app->is_overturned)     flags |= STATE_FLAG_BOGGED_DOWN;
        if (app->thermal_active)    flags |= STATE_FLAG_THERMAL_ON;
        if (app->radio_active)      flags |= STATE_FLAG_RADIO_ON;

        PacketStateReport rep = {
            .type = PACKET_STATE_REPORT, .client_tick = app->client_tick, .pos = app->pos,
            .hull_yaw = app->hull_yaw, .turret_yaw = app->turret_yaw, .speed_mm_s = app->speed_mm_s,
            .state_flags = flags, .fuel_liters = (uint16_t)(app->fuel_ml / 1000)
        };
        enet_peer_send(app->peer, 1, enet_packet_create(&rep, sizeof(rep), ENET_PACKET_FLAG_UNSEQUENCED));
    }
}

void net_send_shoot(ClientApp *app, uint32_t now_ms) {
    if (!app->connected || app->is_destroyed) return;
    auto_switch_depleted_shell(app);

    if (app->selected_shell == SHELL_AP) {
        if (app->ammo_ap == 0) return;
        app->ammo_ap--;
    } else if (app->selected_shell == SHELL_SMOKE) {
        if (app->ammo_smoke == 0) return;
        app->ammo_smoke--;
    } else {
        if (app->ammo_he == 0) return;
        app->ammo_he--;
    }
    PacketShoot pkt = {
        .type = PACKET_SHOOT,
        .shell_type = app->selected_shell,
        .aim_yaw = app->turret_yaw,
        .aim_pitch = app->gun_pitch + app->hull_pitch
    };
    enet_peer_send(app->peer, 0, enet_packet_create(&pkt, sizeof(pkt), ENET_PACKET_FLAG_RELIABLE));
    app->last_shot_ms = now_ms;
    auto_switch_depleted_shell(app);
}

void net_send_assist_repair(ClientApp *app, uint8_t ally_id) {
    if (!app->connected || app->is_destroyed) return;
    PacketAssistRepair pkt = { .type = PACKET_ASSIST_REPAIR, .ally_id = ally_id };
    enet_peer_send(app->peer, 0, enet_packet_create(&pkt, sizeof(pkt), ENET_PACKET_FLAG_RELIABLE));
}

void net_send_self_repair(ClientApp *app) {
    if (!app->connected || app->is_destroyed) return;
    PacketSelfRepair pkt = { .type = PACKET_SELF_REPAIR };
    enet_peer_send(app->peer, 0, enet_packet_create(&pkt, sizeof(pkt), ENET_PACKET_FLAG_RELIABLE));
}

void net_send_hangar_action(ClientApp *app, uint8_t action, uint16_t param) {
    if (!app->connected) return;
    PacketHangarAction pkt = { .type = PACKET_HANGAR_ACTION, .action = action, .param = param };
    enet_peer_send(app->peer, 0, enet_packet_create(&pkt, sizeof(pkt), ENET_PACKET_FLAG_RELIABLE));
}

void net_send_winch_pull(ClientApp *app) {
    if (!app->connected || app->is_destroyed) return;
    PacketWinchPull pkt = { .type = PACKET_WINCH_PULL };
    enet_peer_send(app->peer, 0, enet_packet_create(&pkt, sizeof(pkt), ENET_PACKET_FLAG_RELIABLE));
}

void net_send_smoke_launch(ClientApp *app) {
    if (!app->connected || app->is_destroyed || app->smoke_grenades == 0) return;
    app->smoke_grenades--;
    PacketSmokeLaunch pkt = { .type = PACKET_SMOKE_LAUNCH };
    enet_peer_send(app->peer, 0, enet_packet_create(&pkt, sizeof(pkt), ENET_PACKET_FLAG_RELIABLE));
}

void net_send_mg_burst(ClientApp *app) {
    if (!app->connected || app->is_destroyed || app->ammo_mg == 0) return;
    app->ammo_mg--;
    PacketShoot pkt = { .type = PACKET_SHOOT, .shell_type = SHELL_MG, .aim_yaw = app->turret_yaw };
    enet_peer_send(app->peer, 0, enet_packet_create(&pkt, sizeof(pkt), ENET_PACKET_FLAG_UNSEQUENCED));
}

void net_send_base_resupply(ClientApp *app) {
    if (!app->connected || app->is_destroyed) return;
    PacketBaseResupply pkt = { .type = PACKET_BASE_RESUPPLY };
    enet_peer_send(app->peer, 0, enet_packet_create(&pkt, sizeof(pkt), ENET_PACKET_FLAG_RELIABLE));
}

void net_shutdown(ClientApp *app) {
    if (app->connected && app->peer) enet_peer_disconnect_now(app->peer, 0);
    if (app->host) enet_host_destroy(app->host);
    enet_deinitialize();
}
