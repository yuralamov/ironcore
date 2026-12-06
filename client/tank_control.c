/**
 * @file tank_control.c
 * @brief Физика танка: движители (гусеницы/колеса), заносы, устойчивость на склонах,
 * вооружение, приборы, АКБ и предупреждения командира.
 */

#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <raylib.h>
#include "client_state.h"

static void select_shell_type(ClientApp *app, uint8_t new_type) {
    if (app->selected_shell != new_type) {
        app->prev_selected_shell = app->selected_shell;
        app->selected_shell = new_type;
    }
}

void tank_update_physics(ClientApp *app, float dt, uint32_t now_ms) {
    if (IsKeyPressed(app->cfg.keys[ACT_RETURN_HANGAR])) {
        net_send_hangar_action(app, HANGAR_ACT_RETURN_HANGAR, 0);
        return;
    }

    if (app->is_destroyed) {
        app->speed_mm_s = 0;
        return;
    }

    if (app->is_overturned) {
        app->speed_mm_s = 0;
        snprintf(app->combat_status_msg, sizeof(app->combat_status_msg),
                 "OVERTURNED! Call ally [%s] to flip back!",
                 config_key_name(app->cfg.keys[ACT_ASSIST_ALLY]));
        return;
    }
    
    int32_t prev_speed = app->speed_mm_s;

    if (IsKeyPressed(app->cfg.keys[ACT_WINCH_PULL])) {
        net_send_winch_pull(app);
    }

    if (IsKeyPressed(app->cfg.keys[ACT_BASE_RESUPPLY])) {
        net_send_base_resupply(app);
    }

    if (app->crew.is_field_repairing) {
        app->speed_mm_s = 0;
        if (IsKeyDown(app->cfg.keys[ACT_THROTTLE_UP]) || IsKeyDown(app->cfg.keys[ACT_THROTTLE_DOWN]) ||
            IsKeyDown(app->cfg.keys[ACT_STEER_LEFT]) || IsKeyDown(app->cfg.keys[ACT_STEER_RIGHT])) {
            app->crew.is_field_repairing = false;
            snprintf(app->combat_status_msg, sizeof(app->combat_status_msg), "FIELD REPAIR CANCELLED!");
            return;
        }
        app->crew.repair_progress_ms += (uint32_t)(dt * 1000.0f);
        if (app->crew.repair_progress_ms >= app->crew.repair_target_ms) {
            app->crew.is_field_repairing = false;
            app->engine_damaged = false;
            app->fuel_leaking = false;
            net_send_self_repair(app);
            snprintf(app->combat_status_msg, sizeof(app->combat_status_msg), "FIELD REPAIR COMPLETE!");
        }
        return;
    }

    if (IsKeyPressed(app->cfg.keys[ACT_SHELL_AP]))      select_shell_type(app, SHELL_AP);
    if (IsKeyPressed(app->cfg.keys[ACT_SHELL_HE]))      select_shell_type(app, SHELL_HE);
    if (IsKeyPressed(app->cfg.keys[ACT_SHELL_SMOKE]))   select_shell_type(app, SHELL_SMOKE);
    if (IsKeyPressed(app->cfg.keys[ACT_SMOKE_GRENADE])) net_send_smoke_launch(app);

    if (IsKeyPressed(app->cfg.keys[ACT_TOGGLE_HATCH]))   app->commander_exposed = !app->commander_exposed;
    if (IsKeyPressed(app->cfg.keys[ACT_TOGGLE_CAMO]))    { if (app->speed_mm_s == 0) app->camo_net = !app->camo_net; }
    if (IsKeyPressed(app->cfg.keys[ACT_TOGGLE_THERMAL])) app->thermal_active = !app->thermal_active;
    if (IsKeyPressed(app->cfg.keys[ACT_TOGGLE_RADIO]))   app->radio_active   = !app->radio_active;

    if (IsKeyPressed(app->cfg.keys[ACT_TOGGLE_ENGINE])) {
        if (!app->engine_running && app->battery_charge_pct < 5.0f) {
            snprintf(app->combat_status_msg, sizeof(app->combat_status_msg), "BATTERY DEAD! Cannot start engine!");
        } else {
            app->engine_running = !app->engine_running;
        }
    }

    if (!app->engine_running && app->battery_charge_pct <= 0.5f) {
        app->thermal_active = false;
        app->radio_active = false;
    }

    if (IsKeyPressed(app->cfg.keys[ACT_SELF_REPAIR]) && app->speed_mm_s == 0) {
        bool need_rep = (app->condition_pct < 100 || app->engine_damaged || app->fuel_leaking);
        for (int i = 0; i < POST_COUNT; i++) {
            if (app->crew.posts[i].health < 100) need_rep = true;
        }
        if (need_rep) {
            app->crew.is_field_repairing = true;
            app->crew.repair_progress_ms = 0;
            app->crew.repair_target_ms = 8000;
        }
    }

    if (IsKeyPressed(app->cfg.keys[ACT_ASSIST_ALLY])) {
        for (int i = 0; i < MAX_PLAYERS; i++) {
            TrackedContact *tc = &app->tracked[i];
            if (tc->active && tc->team_id == app->my_team &&
                vec2i_dist_sq(app->pos, tc->pos) <= (uint64_t)15000 * 15000) {
                net_send_assist_repair(app, tc->player_id);
                break;
            }
        }
    }

    float gunner_eff = app->crew.posts[POST_GUNNER].efficiency / 100.0f;
    int32_t turret_turn = (int32_t)(1200.0f * gunner_eff * dt);
    if (IsKeyDown(app->cfg.keys[ACT_TURRET_LEFT]))  app->turret_yaw = angle_norm(app->turret_yaw + turret_turn);
    if (IsKeyDown(app->cfg.keys[ACT_TURRET_RIGHT])) app->turret_yaw = angle_norm(app->turret_yaw - turret_turn);
    
    // Вертикальная наводка ствола (UP/DOWN или колесико мыши)
    int32_t pitch_step = (int32_t)(420.0f * gunner_eff * dt);
    float wheel = GetMouseWheelMove();
    if (IsKeyDown(app->cfg.keys[ACT_GUN_UP]) || wheel > 0.0f) {
        app->gun_pitch += (wheel > 0.0f) ? (int32_t)(wheel * 90.0f) : pitch_step;
    }
    if (IsKeyDown(app->cfg.keys[ACT_GUN_DOWN]) || wheel < 0.0f) {
        app->gun_pitch -= (wheel < 0.0f) ? (int32_t)(-wheel * 90.0f) : pitch_step;
    }
    int32_t max_elev = (app->vehicle_class == VCLASS_SPG) ? deg_to_angle(45) : deg_to_angle(20);
    int32_t min_depr = -deg_to_angle(5);
    if (app->gun_pitch > max_elev) app->gun_pitch = max_elev;
    if (app->gun_pitch < min_depr) app->gun_pitch = min_depr;

    float loader_eff = app->crew.posts[POST_LOADER].efficiency / 100.0f;
    uint32_t reload_ms = (uint32_t)(3000.0f / (loader_eff > 0.2f ? loader_eff : 0.2f));
    if (IsKeyPressed(app->cfg.keys[ACT_FIRE_MAIN]) && (now_ms - app->last_shot_ms >= reload_ms)) {
        net_send_shoot(app, now_ms);
    }

    static uint32_t last_mg_ms = 0;
    if (IsKeyDown(app->cfg.keys[ACT_FIRE_MG]) && (now_ms - last_mg_ms >= 120)) {
        last_mg_ms = now_ms;
        net_send_mg_burst(app);
    }

    float driver_eff = app->crew.posts[POST_DRIVER].efficiency / 100.0f;

    if (app->engine_running && app->fuel_ml > 0 && !app->is_bogged_down) {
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

        bool is_turning = (IsKeyDown(app->cfg.keys[ACT_STEER_LEFT]) || IsKeyDown(app->cfg.keys[ACT_STEER_RIGHT]));
        float turn_ability = 1.0f;
        if (app->drive_type == DRIVE_WHEELED || app->drive_type == DRIVE_HALFTRACK) {
            int32_t spd_now = abs(app->speed_mm_s);
            if (spd_now < 200) turn_ability = 0.0f;
            else if (spd_now < 4000) {
                turn_ability = 1.35f * ((float)spd_now / 2500.0f);
                if (turn_ability > 1.35f) turn_ability = 1.35f;
            } else turn_ability = 0.85f;
        } else if (is_turning && app->speed_mm_s != 0) {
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
        float drain_pct_s = (app->thermal_active ? 1.8f : 0.0f) + (app->radio_active ? 0.8f : 0.0f);
        if (drain_pct_s > 0.0f && app->battery_charge_pct > 0.0f) {
            app->battery_charge_pct -= drain_pct_s * dt;
            if (app->battery_charge_pct < 0.0f) app->battery_charge_pct = 0.0f;
        }
    }

    if (app->fuel_leaking && app->fuel_ml > 0) {
        uint32_t leak = (uint32_t)(120.0f * dt);
        app->fuel_ml = (app->fuel_ml > leak) ? (app->fuel_ml - leak) : 0;
    }

    // Инерция заноса и проверка опрокидывания на предельной скорости или крутом склоне
    int32_t abs_spd = abs(app->speed_mm_s);
    float grip = (map_get_surface_at(&app->map, app->pos) == SURFACE_ASPHALT) ? 1.0f : 0.65f;
    grip *= (1.0f - app->env.ground_wetness_pct * 0.002f);
    if (grip < 0.35f) grip = 0.35f;

    int32_t yaw_err = angle_diff(app->hull_yaw, app->drift_yaw);
    float align_rate = (abs_spd < 4000) ? 12.0f : (4.5f * grip * driver_eff);
    float step_t = align_rate * dt;
    if (step_t > 1.0f) step_t = 1.0f;
    app->drift_yaw = angle_norm(app->drift_yaw + (int32_t)((float)yaw_err * step_t));

    int32_t slip_deg = (abs(yaw_err) * 360) / ANGLE_FULL;
    if (abs_spd > 7000 && slip_deg > 22) {
        snprintf(app->combat_status_msg, sizeof(app->combat_status_msg), "SKIDDING! Ease throttle!");
    }

    if (abs_spd > 4500) {
        int32_t left_yaw = angle_norm(app->hull_yaw + ANGLE_QUARTER);
        Vec2i p_left  = { app->pos.x + ((2500 * fixed_cos(left_yaw)) >> TRIG_SHIFT), app->pos.y + ((2500 * fixed_sin(left_yaw)) >> TRIG_SHIFT) };
        Vec2i p_right = { app->pos.x - ((2500 * fixed_cos(left_yaw)) >> TRIG_SHIFT), app->pos.y - ((2500 * fixed_sin(left_yaw)) >> TRIG_SHIFT) };
        int32_t side_tilt_mm = abs(map_get_elevation_mm(&app->map, p_left) - map_get_elevation_mm(&app->map, p_right));

        int32_t crit_slip = (app->drive_type == DRIVE_WHEELED) ? 38 : 52;
        int32_t crit_spd  = (app->drive_type == DRIVE_WHEELED) ? 11500 : 14500;
        if ((abs_spd > crit_spd && slip_deg > crit_slip) || side_tilt_mm > 3600) {
            app->is_overturned = true;
            app->speed_mm_s = 0;
            return;
        }
    }

    if (app->speed_mm_s != 0) {
        Vec2i next_pos = {
            .x = app->pos.x + (int32_t)(((int64_t)app->speed_mm_s * fixed_cos(app->drift_yaw) * (int32_t)(dt * 1000.0f)) / (TRIG_ONE * 1000)),
            .y = app->pos.y + (int32_t)(((int64_t)app->speed_mm_s * fixed_sin(app->drift_yaw) * (int32_t)(dt * 1000.0f)) / (TRIG_ONE * 1000))
        };
        if (!map_check_collision(&app->map, next_pos, TANK_RADIUS_MM)) {
            app->pos = next_pos;
        } else {
            app->speed_mm_s = 0;
        }
    }

    // Раскачка подвески при старте и торможении (влияет на угол ствола в момент выстрела)
    int32_t accel = app->speed_mm_s - prev_speed;
    int32_t target_pitch = (accel * 45) / 1000;
    int32_t max_susp = deg_to_angle(3);
    if (target_pitch > max_susp) target_pitch = max_susp;
    if (target_pitch < -max_susp) target_pitch = -max_susp;
    app->hull_pitch += (int32_t)((float)(target_pitch - app->hull_pitch) * (dt * 8.0f));

    static uint32_t last_warn_ms = 0;

    if (now_ms - last_warn_ms >= 5000 && app->crew.posts[POST_COMMANDER].health > 20) {
        uint32_t max_fuel_ml = (uint32_t)app->max_fuel_l * 1000;
        if (max_fuel_ml > 0 && app->fuel_ml < (max_fuel_ml * 15) / 100) {
            last_warn_ms = now_ms;
            snprintf(app->combat_status_msg, sizeof(app->combat_status_msg), "CMD: LOW FUEL (<15%%)! Return to Base [Y]!");
        } else if (app->battery_charge_pct < 15.0f) {
            last_warn_ms = now_ms;
            snprintf(app->combat_status_msg, sizeof(app->combat_status_msg), "CMD: BATTERY CRITICAL (<15%%)! Engine [R]!");
        } else if ((app->ammo_ap + app->ammo_he) <= 3 && app->vehicle_class != VCLASS_LIGHT_TANK) {
            last_warn_ms = now_ms;
            snprintf(app->combat_status_msg, sizeof(app->combat_status_msg), "CMD: AMMO CRITICAL (<=3)! Resupply at Base [Y]!");
        }
    }
}

