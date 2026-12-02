#include <stdlib.h>
#include <math.h>
#include <raylib.h>
#include "client_state.h"

void tank_update_physics(ClientApp *app, float dt, uint32_t now_ms) {
    if (app->is_destroyed) {
        app->speed_mm_s = 0;
        return;
    }

    // 1. Постепенный выход из фугасной контузии (~5% в секунду)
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

    // Коэффициенты эффективности каждого поста (0.0 .. 1.0)
    float cmd_eff    = app->crew.posts[POST_COMMANDER].efficiency / 100.0f;
    float gunner_eff = app->crew.posts[POST_GUNNER].efficiency / 100.0f;
    float loader_eff = app->crew.posts[POST_LOADER].efficiency / 100.0f;
    float driver_eff = app->crew.posts[POST_DRIVER].efficiency / 100.0f;

    // 2. Полевой ремонт и перевязка (клавиша H, ТОЛЬКО при полной остановке!)
    if (IsKeyPressed(KEY_H) && app->speed_mm_s == 0 && !app->crew.is_field_repairing) {
        app->crew.is_field_repairing = true;
        app->crew.repair_progress_ms = 0;
        // Базовое время 6000 мс, замедляется при ранении мехвода/командира
        float repair_speed = (driver_eff * 0.7f + cmd_eff * 0.3f);
        if (repair_speed < 0.25f) repair_speed = 0.25f;
        app->crew.repair_target_ms = (uint16_t)(6000.0f / repair_speed);
    }

    if (app->crew.is_field_repairing) {
        if (app->speed_mm_s != 0) {
            // Тронулись с места -> полевой ремонт прерван
            app->crew.is_field_repairing = false;
            app->crew.repair_progress_ms = 0;
        } else {
            app->crew.repair_progress_ms += (uint16_t)(dt * 1000.0f);
            if (app->crew.repair_progress_ms >= app->crew.repair_target_ms) {
                // Ремонт завершен: восстанавливаем узлы (+35%) и подлечиваем посты (+30 HP)
                app->crew.is_field_repairing = false;
                app->crew.repair_progress_ms = 0;
                app->condition_pct = (app->condition_pct + 35 > 100) ? 100 : (app->condition_pct + 35);
                for (int i = 0; i < POST_COUNT; i++) {
                    if (app->crew.posts[i].health > 0) {
                        uint16_t hp = app->crew.posts[i].health + 30;
                        app->crew.posts[i].health = (hp > 100) ? 100 : (uint8_t)hp;
                    }
                }
                crew_recalculate_efficiency(&app->crew);
            }
            return; // Пока идет ремонт, танк обездвижен и не стреляет
        }
    }

    // 3. Команды игрока (при контузии командира вводится задержка исполнения приказов)
    uint32_t cmd_delay = crew_get_command_delay_ms(&app->crew);
    static uint32_t pending_shoot_time = 0;

    if (IsKeyPressed(KEY_ONE)) app->selected_shell = SHELL_AP;
    if (IsKeyPressed(KEY_TWO)) app->selected_shell = SHELL_HE;
    if (IsKeyPressed(KEY_E))   app->commander_exposed = !app->commander_exposed;
    if (IsKeyPressed(KEY_R))   app->engine_running = !app->engine_running;
    if (IsKeyPressed(KEY_C) && app->speed_mm_s == 0) app->camo_net = !app->camo_net;

    // Перезарядка зависит от Заряжающего и Командира
    float reload_factor = (loader_eff * 0.8f + cmd_eff * 0.2f);
    if (reload_factor < 0.25f) reload_factor = 0.25f;
    uint32_t reload_ms = (uint32_t)(3000.0f / reload_factor);

    if (IsKeyPressed(KEY_SPACE) && (now_ms - app->last_shot_ms >= reload_ms) && pending_shoot_time == 0) {
        if (cmd_delay == 0) {
            net_send_shoot(app, now_ms);
        } else {
            pending_shoot_time = now_ms + cmd_delay; // Отложенный приказ из-за контузии командира!
        }
    }
    if (pending_shoot_time > 0 && now_ms >= pending_shoot_time) {
        pending_shoot_time = 0;
        net_send_shoot(app, now_ms);
    }

    // 4. Наведение башни (зависит от Наводчика)
    int32_t turret_turn = (int32_t)(900.0f * gunner_eff * dt);
    if (IsKeyDown(KEY_LEFT))  app->turret_yaw = angle_norm(app->turret_yaw + turret_turn);
    if (IsKeyDown(KEY_RIGHT)) app->turret_yaw = angle_norm(app->turret_yaw - turret_turn);

    // 5. Движение корпуса (зависит от Мехвода и исправности узлов)
    if (app->engine_running && app->fuel_ml > 0) {
        float mob_factor = driver_eff * (0.4f + 0.6f * (app->condition_pct / 100.0f));
        int32_t hull_turn = (int32_t)(600.0f * mob_factor * dt);
        if (IsKeyDown(KEY_A)) {
            app->hull_yaw = angle_norm(app->hull_yaw + hull_turn);
            app->turret_yaw = angle_norm(app->turret_yaw + hull_turn);
        }
        if (IsKeyDown(KEY_D)) {
            app->hull_yaw = angle_norm(app->hull_yaw - hull_turn);
            app->turret_yaw = angle_norm(app->turret_yaw - hull_turn);
        }

        int32_t max_fwd = (int32_t)((float)app->max_speed_mm_s * mob_factor);
        if (IsKeyDown(KEY_W)) {
            app->speed_mm_s += (int32_t)(8000.0f * mob_factor * dt);
            if (app->speed_mm_s > max_fwd) app->speed_mm_s = max_fwd;
            app->camo_net = false;
        } else if (IsKeyDown(KEY_S)) {
            app->speed_mm_s -= (int32_t)(8000.0f * mob_factor * dt);
            if (app->speed_mm_s < -5000) app->speed_mm_s = -5000;
            app->camo_net = false;
        } else {
            app->speed_mm_s = (int32_t)(app->speed_mm_s * 0.92f);
            if (abs(app->speed_mm_s) < 100) app->speed_mm_s = 0;
        }

        uint32_t burn = (uint32_t)((5.0f + (fabsf((float)app->speed_mm_s) / 1000.0f) * 3.0f) * dt);
        app->fuel_ml = (app->fuel_ml > burn) ? (app->fuel_ml - burn) : 0;
    } else {
        app->speed_mm_s = 0;
    }

    int32_t step_mm = (int32_t)((float)app->speed_mm_s * dt);
    Vec2i next_pos = {
        .x = app->pos.x + ((step_mm * fixed_cos(app->hull_yaw)) >> TRIG_SHIFT),
        .y = app->pos.y + ((step_mm * fixed_sin(app->hull_yaw)) >> TRIG_SHIFT)
    };

    if (!map_check_collision(&app->map, next_pos, 3000)) {
        app->pos = next_pos;
    } else {
        app->speed_mm_s = 0;
    }
}
