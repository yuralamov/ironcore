#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <raylib.h>
#include "client_state.h"

static void update_local_physics(ClientApp *app, float dt, uint32_t now_ms) {
    if (app->is_destroyed) {
        app->speed_mm_s = 0;
        return;
    }

    // Постепенный выход экипажа из контузии
    static float recovery_accum = 0.0f;
    if (app->concussion_pct > 0) {
        recovery_accum += 6.0f * dt; // ~6% в секунду
        if (recovery_accum >= 1.0f) {
            uint8_t dec = (uint8_t)recovery_accum;
            app->concussion_pct = (app->concussion_pct > dec) ? (app->concussion_pct - dec) : 0;
            recovery_accum -= (float)dec;
        }
    }

    // Коэффициент эффективности экипажа (падает при контузии: при 100% контузии экипаж работает в 2.5 раза медленнее)
    float crew_eff = 1.0f - (app->concussion_pct * 0.006f);
    if (crew_eff < 0.35f) crew_eff = 0.35f;

    if (IsKeyPressed(KEY_ONE)) app->selected_shell = SHELL_AP;
    if (IsKeyPressed(KEY_TWO)) app->selected_shell = SHELL_HE;
    if (IsKeyPressed(KEY_E))   app->commander_exposed = !app->commander_exposed;
    if (IsKeyPressed(KEY_R))   app->engine_running = !app->engine_running;
    if (IsKeyPressed(KEY_C) && app->speed_mm_s == 0) app->camo_net = !app->camo_net;

    // Стрельба на Пробел (базовая перезарядка 3000 мс, замедляется при контузии заряжающего/командира)
    uint32_t reload_ms = (uint32_t)(3000.0f / crew_eff);
    if (IsKeyPressed(KEY_SPACE) && (now_ms - app->last_shot_ms >= reload_ms)) {
        net_send_shoot(app, now_ms);
    }

    // Поворот башни стрелками (замедляется при контузии наводчика)
    int32_t turret_turn = (int32_t)(900.0f * crew_eff * dt);
    if (IsKeyDown(KEY_LEFT))  app->turret_yaw = angle_norm(app->turret_yaw + turret_turn);
    if (IsKeyDown(KEY_RIGHT)) app->turret_yaw = angle_norm(app->turret_yaw - turret_turn);

    // Движение корпуса
    if (app->engine_running && app->fuel_ml > 0) {
        int32_t hull_turn = (int32_t)(600.0f * crew_eff * dt);
        if (IsKeyDown(KEY_A)) {
            app->hull_yaw = angle_norm(app->hull_yaw + hull_turn);
            app->turret_yaw = angle_norm(app->turret_yaw + hull_turn);
        }
        if (IsKeyDown(KEY_D)) {
            app->hull_yaw = angle_norm(app->hull_yaw - hull_turn);
            app->turret_yaw = angle_norm(app->turret_yaw - hull_turn);
        }

        if (IsKeyDown(KEY_W)) {
            app->speed_mm_s += (int32_t)(8000.0f * crew_eff * dt);
            if (app->speed_mm_s > 14000) app->speed_mm_s = 14000;
            app->camo_net = false;
        } else if (IsKeyDown(KEY_S)) {
            app->speed_mm_s -= (int32_t)(8000.0f * crew_eff * dt);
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

int main(int argc, char **argv) {
    const char *server_ip = (argc > 1) ? argv[1] : SERVER_DEFAULT_IP;
    int32_t start_x_m = (argc > 2) ? atoi(argv[2]) : 0;
    int32_t start_y_m = (argc > 3) ? atoi(argv[3]) : 0;

    ClientApp app = {0};
    map_init_default(&app.map);
    app.pos = (Vec2i){ start_x_m * METER_MM, start_y_m * METER_MM };
    app.engine_running = true;
    app.fuel_ml = 460000;
    app.selected_shell = SHELL_AP;
    app.condition_pct = 100;

    if (!net_init(&app, server_ip)) {
        return EXIT_FAILURE;
    }

    InitWindow(SCREEN_W, SCREEN_H, "IronCore - Tactical Command Board");
    SetTargetFPS(60);

    while (!WindowShouldClose()) {
        uint32_t now_ms = enet_time_get();
        float dt = GetFrameTime();

        net_update(&app, now_ms);
        update_local_physics(&app, dt, now_ms);
        render_tactical_board(&app, now_ms);
    }

    CloseWindow();
    net_shutdown(&app);
    return EXIT_SUCCESS;
}
