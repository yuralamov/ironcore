#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <raylib.h>
#include "client_state.h"

void tank_update_physics(ClientApp *app, float dt, uint32_t now_ms) {
    if (IsKeyPressed(app->cfg.keys[ACT_RETURN_HANGAR])) {
        net_send_hangar_action(app, HANGAR_ACT_RETURN_HANGAR, 0);
        return;
    }
    
    // Самовытягивание лебедкой по клавише G (если увязли в болоте)
    if (IsKeyPressed(app->cfg.keys[ACT_WINCH_PULL]) && app->is_bogged_down) {
        net_send_winch_pull(app);
    }
    
    if (app->is_destroyed) {
        app->speed_mm_s = 0;
        return;
    }

    // 1. Постепенный выход из контузии (~5% в секунду)
    static float recovery_accum = 0.0f;
    if (app->crew.concussion_pct > 0) {
        recovery_accum += 5.0f * dt;
        if (recovery_accum >= 1.0f) {
            uint8_t dec = (uint8_t)recovery_accum;
            app->crew.concussion_pct = (app->crew.concussion_pct > dec) ? (app->crew.concussion_pct - dec) : 0;
            recovery_accum -= (float)dec;
            crew_recalculate_efficiency(&app->crew);
        }
    }

    // Утечка топлива при пробитии бака (теряется до устранения на полевом ремонте H)
    if (app->fuel_leaking && app->fuel_ml > 0) {
        uint32_t leak = (uint32_t)(250.0f * dt); // ~250 мл/сек
        app->fuel_ml = (app->fuel_ml > leak) ? (app->fuel_ml - leak) : 0;
    }

    float cmd_eff    = app->crew.posts[POST_COMMANDER].efficiency / 100.0f;
    float gunner_eff = app->crew.posts[POST_GUNNER].efficiency / 100.0f;
    float loader_eff = app->crew.posts[POST_LOADER].efficiency / 100.0f;
    float driver_eff = app->crew.posts[POST_DRIVER].efficiency / 100.0f;

    // Проверяем, нужен ли вообще ремонт или медпомощь
    bool needs_repair = (app->condition_pct < 100 || app->engine_damaged || app->fuel_leaking || app->crew.concussion_pct > 0);
    for (int i = 0; i < POST_COUNT; i++) {
        if (app->crew.posts[i].health < 100) needs_repair = true;
    }

    // 2. Полевой ремонт и перевязка (клавиша H, ТОЛЬКО при полной остановке и наличии повреждений!)
    if (IsKeyPressed(app->cfg.keys[ACT_SELF_REPAIR]) && app->speed_mm_s == 0 && !app->crew.is_field_repairing && needs_repair) {
        app->crew.is_field_repairing = true;
        app->crew.repair_progress_ms = 0;
        float repair_speed = (driver_eff * 0.7f + cmd_eff * 0.3f);
        if (repair_speed < 0.25f) repair_speed = 0.25f;
        app->crew.repair_target_ms = (uint16_t)(6000.0f / repair_speed);
    }

    if (app->crew.is_field_repairing) {
        if (app->speed_mm_s != 0) {
            app->crew.is_field_repairing = false;
            app->crew.repair_progress_ms = 0;
        } else {
            app->crew.repair_progress_ms += (uint16_t)(dt * 1000.0f);
            if (app->crew.repair_progress_ms >= app->crew.repair_target_ms) {
                app->crew.is_field_repairing = false;
                app->crew.repair_progress_ms = 0;
                app->engine_damaged = false;
                app->fuel_leaking = false;
                app->condition_pct = (app->condition_pct + 35 > 100) ? 100 : (app->condition_pct + 35);
                for (int i = 0; i < POST_COUNT; i++) {
                    if (app->crew.posts[i].health > 0) {
                        uint16_t hp = app->crew.posts[i].health + 30;
                        app->crew.posts[i].health = (hp > 100) ? 100 : (uint8_t)hp;
                    }
                }
                crew_recalculate_efficiency(&app->crew);
                net_send_self_repair(app);
            }
            return;
        }
    }

    // Полевая помощь ближайшему союзнику рядом (< 15 м) по клавише F при остановке
    static uint32_t last_assist_ms = 0;
    if (IsKeyPressed(app->cfg.keys[ACT_ASSIST_ALLY]) && app->speed_mm_s == 0 && (now_ms - last_assist_ms >= 3000)) {
        for (int i = 0; i < MAX_PLAYERS; i++) {
            TrackedContact *tc = &app->tracked[i];
            if (!tc->active || tc->team_id != app->my_team) continue;
            if (vec2i_dist_sq(app->pos, tc->pos) <= (uint64_t)15000 * 15000) {
                net_send_assist_repair(app, tc->player_id);
                last_assist_ms = now_ms;
                break;
            }
        }
    }

    // 3. Команды игрока с учетом задержки контуженного командира
    uint32_t cmd_delay = crew_get_command_delay_ms(&app->crew);
    static uint32_t pending_shoot_time = 0;

    if (IsKeyPressed(app->cfg.keys[ACT_SHELL_AP]))    app->selected_shell = SHELL_AP;
    if (IsKeyPressed(app->cfg.keys[ACT_SHELL_HE]))    app->selected_shell = SHELL_HE;
    if (IsKeyPressed(app->cfg.keys[ACT_SHELL_SMOKE])) app->selected_shell = SHELL_SMOKE;
    if (IsKeyPressed(app->cfg.keys[ACT_SMOKE_GRENADE]))     net_send_smoke_launch(app);
    if (IsKeyPressed(app->cfg.keys[ACT_TOGGLE_HATCH]))   app->commander_exposed = !app->commander_exposed;
    if (IsKeyPressed(app->cfg.keys[ACT_TOGGLE_ENGINE])) {
        if (!app->engine_running && app->battery_charge_pct < 5.0f) {
            snprintf(app->combat_status_msg, sizeof(app->combat_status_msg), "BATTERY DEAD! Cannot start engine!");
        } else {
            app->engine_running = !app->engine_running;
        }
    }

    // Если АКБ разряжена в ноль при заглушенном двигателе — приборы обесточиваются
    if (!app->engine_running && app->battery_charge_pct <= 0.5f) {
        app->thermal_active = false;
        app->radio_active = false;
    }

    if (IsKeyPressed(app->cfg.keys[ACT_TOGGLE_CAMO]) && app->speed_mm_s == 0) app->camo_net = !app->camo_net;
    if (IsKeyPressed(app->cfg.keys[ACT_TOGGLE_THERMAL])) app->thermal_active = !app->thermal_active; // Тумблер тепловизора
    if (IsKeyPressed(app->cfg.keys[ACT_TOGGLE_RADIO])) app->radio_active   = !app->radio_active;   // Тумблер рации / радиомолчание

    float reload_factor = (loader_eff * 0.8f + cmd_eff * 0.2f);
    if (reload_factor < 0.25f) reload_factor = 0.25f;
    uint32_t reload_ms = (uint32_t)(3000.0f / reload_factor);

    if (IsKeyPressed(app->cfg.keys[ACT_FIRE_MAIN]) && (now_ms - app->last_shot_ms >= reload_ms) && pending_shoot_time == 0) {
        if (cmd_delay == 0) {
            net_send_shoot(app, now_ms);
        } else {
            pending_shoot_time = now_ms + cmd_delay;
        }
    }
    if (pending_shoot_time > 0 && now_ms >= pending_shoot_time) {
        pending_shoot_time = 0;
        net_send_shoot(app, now_ms);
    }

    // Стрельба очередью из спаренного/зенитного пулемета при удержании клавиши V (~8 выстр/сек)
    static uint32_t last_mg_ms = 0;
    if (IsKeyDown(app->cfg.keys[ACT_FIRE_MG]) && (now_ms - last_mg_ms >= 120)) {
        last_mg_ms = now_ms;
        net_send_mg_burst(app);
    }

    // 4. Поворот башни
    int32_t turret_turn = (int32_t)(900.0f * gunner_eff * dt);
    if (IsKeyDown(app->cfg.keys[ACT_TURRET_LEFT]))  app->turret_yaw = angle_norm(app->turret_yaw + turret_turn);
    if (IsKeyDown(app->cfg.keys[ACT_TURRET_RIGHT])) app->turret_yaw = angle_norm(app->turret_yaw - turret_turn);

    // 5. Движение корпуса с учетом уклона холмов, леса и повреждений двигателя
    if (app->engine_running && app->fuel_ml > 0 && !app->is_bogged_down) {
        // Генератор заряжает АКБ при работающем двигателе
        if (app->battery_charge_pct < 100.0f) {
            app->battery_charge_pct += 2.0f * dt;
            if (app->battery_charge_pct > 100.0f) app->battery_charge_pct = 100.0f;
        }

        float terrain_factor = map_get_mobility_factor_pct(&app->map, app->pos, app->hull_yaw, app->speed_mm_s) / 100.0f;
        if (map_get_surface_at(&app->map, app->pos) != SURFACE_ASPHALT) {
            terrain_factor *= (1.0f - (app->env.ground_wetness_pct * 0.0015f));
        }

        float eng_factor = app->engine_damaged ? 0.5f : 1.0f;
        float mob_factor = driver_eff * eng_factor * terrain_factor * (0.4f + 0.6f * (app->condition_pct / 100.0f));

        // Кинематика поворота в зависимости от типа движителя
        bool is_turning = (IsKeyDown(app->cfg.keys[ACT_STEER_LEFT]) || IsKeyDown(app->cfg.keys[ACT_STEER_RIGHT]));
        float turn_ability = 1.0f;
        if (app->drive_type == DRIVE_WHEELED || app->drive_type == DRIVE_HALFTRACK) {
            // Колесная машина поворачивает только при движении (пропорционально скорости)
            float spd_ratio = fabsf((float)app->speed_mm_s) / 5000.0f;
            if (spd_ratio > 1.0f) spd_ratio = 1.0f;
            turn_ability = spd_ratio;
        } else if (is_turning && app->speed_mm_s != 0) {
            // Гусеничный танк при торможении одной гусеницы теряет ~15% тяги на развороте
            mob_factor *= 0.85f;
        }

        int32_t hull_turn = (int32_t)(600.0f * mob_factor * turn_ability * dt);
        int32_t steer_dir = (app->speed_mm_s < 0 && app->drive_type != DRIVE_TRACKED) ? -1 : 1;

        if (IsKeyDown(app->cfg.keys[ACT_STEER_LEFT])) {
            app->hull_yaw = angle_norm(app->hull_yaw + hull_turn * steer_dir);
            app->turret_yaw = angle_norm(app->turret_yaw + hull_turn * steer_dir);
        }
        if (IsKeyDown(app->cfg.keys[ACT_STEER_RIGHT])) {
            app->hull_yaw = angle_norm(app->hull_yaw - hull_turn * steer_dir);
            app->turret_yaw = angle_norm(app->turret_yaw - hull_turn * steer_dir);
        }

        int32_t max_fwd = (int32_t)((float)app->max_speed_mm_s * mob_factor);
        if (IsKeyDown(app->cfg.keys[ACT_THROTTLE_UP])) {
            app->speed_mm_s += (int32_t)(8000.0f * mob_factor * dt);
            if (app->speed_mm_s > max_fwd) app->speed_mm_s = max_fwd;
            app->camo_net = false;
        } else if (IsKeyDown(app->cfg.keys[ACT_THROTTLE_DOWN])) {
            app->speed_mm_s -= (int32_t)(8000.0f * mob_factor * dt);
            if (app->speed_mm_s < -5000) app->speed_mm_s = -5000;
            app->camo_net = false;
        } else {
            app->speed_mm_s = (int32_t)(app->speed_mm_s * 0.92f);
            if (abs(app->speed_mm_s) < 100) app->speed_mm_s = 0;
        }

        float elec_load_ml_s = (app->thermal_active ? 4.5f : 0.0f) + (app->radio_active ? 3.0f : 0.0f);
        float load_mult = (terrain_factor < 1.0f) ? (2.0f - terrain_factor) : 1.0f;
        uint32_t burn = (uint32_t)((5.0f + elec_load_ml_s + (fabsf((float)app->speed_mm_s) / 1000.0f) * 3.0f * load_mult) * dt);
        app->fuel_ml = (app->fuel_ml > burn) ? (app->fuel_ml - burn) : 0;
    } else {
        app->speed_mm_s = 0;
        // Двигатель заглушен: топливо не тратится, но включенные приборы разряжают АКБ!
        float drain_pct_s = (app->thermal_active ? 1.8f : 0.0f) + (app->radio_active ? 0.8f : 0.0f);
        if (drain_pct_s > 0.0f && app->battery_charge_pct > 0.0f) {
            app->battery_charge_pct -= drain_pct_s * dt;
            if (app->battery_charge_pct < 0.0f) app->battery_charge_pct = 0.0f;
        }
    }

    int32_t step_mm = (int32_t)((float)app->speed_mm_s * dt);
    Vec2i next_pos = {
        .x = app->pos.x + ((step_mm * fixed_cos(app->hull_yaw)) >> TRIG_SHIFT),
        .y = app->pos.y + ((step_mm * fixed_sin(app->hull_yaw)) >> TRIG_SHIFT)
    };

    if (!map_check_collision(&app->map, next_pos, 3000)) {
        app->pos = next_pos;
    } else {
        uint8_t wall_dmg = 0, wall_conc = 0;
        physics_resolve_wall_crash(app->speed_mm_s, &wall_dmg, &wall_conc);
        if (wall_dmg > 0) {
            app->condition_pct = (app->condition_pct > wall_dmg) ? (app->condition_pct - wall_dmg) : 0;
            crew_apply_hit(&app->crew, POST_DRIVER, wall_dmg / 2, wall_conc);
            if (app->condition_pct == 0 || app->crew.posts[POST_COMMANDER].health == 0) {
                app->is_destroyed = true;
                snprintf(app->combat_status_msg, sizeof(app->combat_status_msg),
                         "TANK WRECKED IN WALL CRASH!");
            } else {
                snprintf(app->combat_status_msg, sizeof(app->combat_status_msg),
                         "WALL CRASH! Hull Dmg: -%u%% | Driver Hurt", wall_dmg);
            }
        }
        app->speed_mm_s = 0;
    }
}
