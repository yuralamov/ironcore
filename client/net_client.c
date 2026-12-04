#include <stdio.h>
#include <string.h>
#include "client_state.h"

bool net_init(ClientApp *app, const char *server_ip) {
    if (enet_initialize() != 0) {
        fprintf(stderr, "[NET] Failed to initialize ENet.\n");
        return false;
    }

    app->host = enet_host_create(NULL, 1, 2, 0, 0);
    if (!app->host) {
        fprintf(stderr, "[NET] Failed to create ENet host.\n");
        enet_deinitialize();
        return false;
    }

    ENetAddress address = {0};
    enet_address_set_host(&address, server_ip);
    address.port = SERVER_PORT;

    app->peer = enet_host_connect(app->host, &address, 2, 0);
    if (!app->peer) {
        fprintf(stderr, "[NET] Failed to connect to peer.\n");
        enet_host_destroy(app->host);
        enet_deinitialize();
        return false;
    }

    app->my_id = 255;
    return true;
}

void net_update(ClientApp *app, uint32_t now_ms) {
    ENetEvent event;
    while (enet_host_service(app->host, &event, 0) > 0) {
        switch (event.type) {
            case ENET_EVENT_TYPE_CONNECT: {
                app->connected = true;
                printf("[NET] Connected to server! Logging in as '%s'...\n", app->callsign);

                PacketLogin lg = { .type = PACKET_LOGIN };
                snprintf(lg.callsign, sizeof(lg.callsign), "%s", app->callsign);
                enet_peer_send(app->peer, 0, enet_packet_create(&lg, sizeof(lg), ENET_PACKET_FLAG_RELIABLE));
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
                        app->ammo_smoke = w->ammo_capacity / 5;
                        uint16_t combat_shells = w->ammo_capacity - app->ammo_smoke;
                        app->ammo_ap = combat_shells / 2;
                        app->ammo_he = combat_shells - app->ammo_ap;
                        app->smoke_grenades = 0;
                        for (int i = 0; i < MAX_EQUIPPED_MODS; i++) {
                            if (app->equipped_mods[i] == 9) app->smoke_grenades = 6;
                        }
                        app->battery_ah = w->battery_ah;
                        app->battery_charge_pct = 100.0f;
                        printf("[NET] Welcome! ID:%u | MaxSpeed:%d km/h | Vision:%um | Radio:%um | Value:%u\n",
                               app->my_id, (app->max_speed_mm_s * 36) / 10000,
                               app->vision_range_mm / 1000, app->radio_range_mm / 1000, app->vehicle_value);
                    } else if (type == PACKET_INTEL_UPDATE && event.packet->dataLength >= 6) {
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
                        for (int i = 0; i < POST_COUNT; i++) {
                            app->crew.posts[i].health = rn->post_hp[i];
                        }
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
                                snprintf(app->combat_status_msg, sizeof(app->combat_status_msg),
                                         "AMMO RACK DETONATED BY P%u!", ev->shooter_id);
                            } else {
                                if (ev->combat_flags & COMBAT_FLAG_ENGINE_HIT) app->engine_damaged = true;
                                if (ev->combat_flags & COMBAT_FLAG_FUEL_LEAK)  app->fuel_leaking = true;

                                uint8_t post_dmg = (ev->outcome == HIT_PENETRATION || (ev->combat_flags & COMBAT_FLAG_RAMMING))
                                                   ? ev->internal_damage : 0;
                                crew_apply_hit(&app->crew, ev->hit_post, post_dmg, ev->concussion_power);

                                app->condition_pct = (app->condition_pct > ev->internal_damage)
                                                     ? (app->condition_pct - ev->internal_damage) : 0;

                                const char *post_names[4] = { "CMD", "GUNNER", "LOADER", "DRIVER" };
                                const char *p_str = (ev->hit_post < POST_COUNT) ? post_names[ev->hit_post] : "NONE";

                                if (ev->target_destroyed || app->crew.posts[POST_COMMANDER].health == 0) {
                                    app->is_destroyed = true;
                                    snprintf(app->combat_status_msg, sizeof(app->combat_status_msg),
                                             "TANK DESTROYED BY P%u!", ev->shooter_id);
                                } else if (ev->combat_flags & COMBAT_FLAG_RAMMING) {
                                    snprintf(app->combat_status_msg, sizeof(app->combat_status_msg),
                                             "RAMMED BY P%u! Dmg:%u%% Post:%s", ev->shooter_id, ev->internal_damage, p_str);
                                } else {
                                    snprintf(app->combat_status_msg, sizeof(app->combat_status_msg),
                                             "HIT P%u: %s | Post:%s%s%s", ev->shooter_id, out_str, p_str,
                                             app->engine_damaged ? " [ENG!]" : "",
                                             app->fuel_leaking ? " [LEAK!]" : "");
                                }
                            }
                        } else if (ev->shooter_id == app->my_id) {
                            if (ev->target_destroyed) {
                                snprintf(app->combat_status_msg, sizeof(app->combat_status_msg),
                                         "TARGET P%u DESTROYED!", ev->target_id);
                            } else if (ev->target_id == 255) {
                                snprintf(app->combat_status_msg, sizeof(app->combat_status_msg), "HIT OBSTACLE / WALL");
                            } else if (ev->combat_flags & COMBAT_FLAG_RAMMING) {
                                snprintf(app->combat_status_msg, sizeof(app->combat_status_msg),
                                         "RAMMED P%u (Dmg:%u%%)", ev->target_id, ev->internal_damage);
                            } else {
                                snprintf(app->combat_status_msg, sizeof(app->combat_status_msg),
                                         "HIT P%u: %s", ev->target_id, out_str);
                            }
                        }
                    } else if (type == PACKET_REWARD_UPDATE && event.packet->dataLength == sizeof(PacketRewardUpdate)) {
                        PacketRewardUpdate *rew = (PacketRewardUpdate *)event.packet->data;
                        app->session_score = rew->total_score;
                        app->bank_score += rew->last_delta;
                        if (rew->reason == 1) {
                            snprintf(app->combat_status_msg, sizeof(app->combat_status_msg),
                                     "ENEMY DESTROYED! +%u PTS (Total: %u)", rew->last_delta, rew->total_score);
                        } else {
                            snprintf(app->combat_status_msg, sizeof(app->combat_status_msg),
                                     "ALLY ASSISTED! +%u PTS (Total: %u)", rew->last_delta, rew->total_score);
                        }
                    } else if (type == PACKET_HANGAR_SYNC && event.packet->dataLength == sizeof(PacketHangarSync)) {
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

                        app->smoke_grenades = 0;
                        for (int i = 0; i < MAX_EQUIPPED_MODS; i++) {
                            if (app->equipped_mods[i] == 9) app->smoke_grenades = 6;
                        }

                        if (app->in_battle) {
                            app->is_destroyed = false;
                            app->engine_damaged = false;
                            app->fuel_leaking = false;
                            crew_init_healthy(&app->crew);
                        }
                    } else if (type == PACKET_POSITION_CORRECTION && event.packet->dataLength == sizeof(PacketPositionCorrection)) {
                        PacketPositionCorrection *pc = (PacketPositionCorrection *)event.packet->data;
                        app->pos = pc->valid_pos;
                        app->speed_mm_s = 0;
                        app->is_bogged_down = (pc->status_flags & STATE_FLAG_BOGGED_DOWN) != 0;
                        if (pc->reason[0] != '\0') {
                            snprintf(app->combat_status_msg, sizeof(app->combat_status_msg), "%s", pc->reason);
                        }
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
                        app->smoke_count = sp->cloud_count;
                        if (app->smoke_count > MAX_SMOKE_CLOUDS) app->smoke_count = MAX_SMOKE_CLOUDS;
                        memcpy(app->smokes, sp->clouds, app->smoke_count * sizeof(SmokeCloudNet));
                    }
                }
                enet_packet_destroy(event.packet);
                break;

            case ENET_EVENT_TYPE_DISCONNECT:
                app->connected = false;
                printf("[NET] Disconnected from server.\n");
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
        if (app->thermal_active)    flags |= STATE_FLAG_THERMAL_ON;
        if (app->radio_active)      flags |= STATE_FLAG_RADIO_ON;

        PacketStateReport rep = {
            .type = PACKET_STATE_REPORT,
            .client_tick = app->client_tick,
            .pos = app->pos,
            .hull_yaw = app->hull_yaw,
            .turret_yaw = app->turret_yaw,
            .speed_mm_s = app->speed_mm_s,
            .state_flags = flags,
            .fuel_liters = (uint16_t)(app->fuel_ml / 1000)
        };
        enet_peer_send(app->peer, 1, enet_packet_create(&rep, sizeof(rep), ENET_PACKET_FLAG_UNSEQUENCED));
    }
}

void net_send_assist_repair(ClientApp *app, uint8_t ally_id) {
    if (!app->connected || app->is_destroyed) return;
    PacketAssistRepair pkt = {
        .type = PACKET_ASSIST_REPAIR,
        .ally_id = ally_id
    };
    enet_peer_send(app->peer, 0, enet_packet_create(&pkt, sizeof(pkt), ENET_PACKET_FLAG_RELIABLE));
}

void net_send_shoot(ClientApp *app, uint32_t now_ms) {
    if (!app->connected || app->is_destroyed) return;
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
        .aim_yaw = app->turret_yaw
    };
    enet_peer_send(app->peer, 0, enet_packet_create(&pkt, sizeof(pkt), ENET_PACKET_FLAG_RELIABLE));
    app->last_shot_ms = now_ms;
}

void net_shutdown(ClientApp *app) {
    if (app->connected && app->peer) {
        enet_peer_disconnect_now(app->peer, 0);
    }
    if (app->host) {
        enet_host_destroy(app->host);
    }
    enet_deinitialize();
}

void net_send_self_repair(ClientApp *app) {
    if (!app->connected || app->is_destroyed) return;
    PacketSelfRepair pkt = { .type = PACKET_SELF_REPAIR };
    enet_peer_send(app->peer, 0, enet_packet_create(&pkt, sizeof(pkt), ENET_PACKET_FLAG_RELIABLE));
}

// Функция отправки действий
void net_send_hangar_action(ClientApp *app, uint8_t action, uint16_t param) {
    if (!app->connected) return;
    PacketHangarAction pkt = {
        .type = PACKET_HANGAR_ACTION,
        .action = action,
        .param = param
    };
    enet_peer_send(app->peer, 0, enet_packet_create(&pkt, sizeof(pkt), ENET_PACKET_FLAG_RELIABLE));
}

// Функция отправки запроса на вытягивание лебедкой
void net_send_winch_pull(ClientApp *app) {
    if (!app->connected || app->is_destroyed) return;
    PacketWinchPull pkt = { .type = PACKET_WINCH_PULL };
    enet_peer_send(app->peer, 0, enet_packet_create(&pkt, sizeof(pkt), ENET_PACKET_FLAG_RELIABLE));
}

// Функция отправки отстрела дымовой гранаты
void net_send_smoke_launch(ClientApp *app) {
    if (!app->connected || app->is_destroyed || app->smoke_grenades == 0) return;
    app->smoke_grenades--;
    PacketSmokeLaunch pkt = { .type = PACKET_SMOKE_LAUNCH };
    enet_peer_send(app->peer, 0, enet_packet_create(&pkt, sizeof(pkt), ENET_PACKET_FLAG_RELIABLE));
}

// Функция отправки пулеметного выстрела
void net_send_mg_burst(ClientApp *app) {
    if (!app->connected || app->is_destroyed || app->ammo_mg == 0) return;
    app->ammo_mg--;
    PacketShoot pkt = {
        .type = PACKET_SHOOT,
        .shell_type = SHELL_MG,
        .aim_yaw = app->turret_yaw
    };
    enet_peer_send(app->peer, 0, enet_packet_create(&pkt, sizeof(pkt), ENET_PACKET_FLAG_UNSEQUENCED));
}
