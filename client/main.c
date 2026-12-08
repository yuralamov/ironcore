/**
 * @file main.c
 * @brief Точка входа клиента IronCore: инициализация окна, конфига, сети ENet и главного цикла.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <raylib.h>
#include "client_state.h"
#include "render_driver.h"

int main(int argc, char **argv) {
    const char *server_ip = (argc >= 2) ? argv[1] : "127.0.0.1";

    ClientApp app = {0};
    config_load_from_file(&app.cfg, "client/controls.ini");

    if (argc >= 3) snprintf(app.callsign, sizeof(app.callsign), "%s", argv[2]);
    else           snprintf(app.callsign, sizeof(app.callsign), "Tanker_%u", (unsigned)(GetRandomValue(100, 999)));

    app.selected_shell = SHELL_AP;
    app.prev_selected_shell = SHELL_HE;
    app.condition_pct = 100;
    app.engine_running = true;
    app.radio_active = true;
    app.battery_charge_pct = 100.0f;
    app.view_mode = VIEW_MODE_3D_WORLD;
    app.cam_3d_mode = CAM_3D_THIRD_PERSON;

    map_load_bundle(&app.map, "assets/maps/River_Salient_1");
    env_init_default(&app.env);
    crew_init_healthy(&app.crew);

    if (!net_init(&app, server_ip)) {
        fprintf(stderr, "Failed to initialize network.\n");
        return 1;
    }

    InitWindow(SCREEN_W, SCREEN_H, "IronCore: Tactical Armored Warfare (2D / 3D)");
    if (FileExists("assets/icon.png")) {
        Image icon = LoadImage("assets/icon.png");
        SetWindowIcon(icon);
        UnloadImage(icon);
    }
    if (FileExists("assets/maps/River_Salient_1/tactical_2d.png")) {
        app.tactical_tex = LoadTexture("assets/maps/River_Salient_1/tactical_2d.png");
        app.has_tactical_tex = (app.tactical_tex.id > 0);
    }

    SetTargetFPS(60);

    while (!WindowShouldClose()) {
        float dt = GetFrameTime();
        uint32_t now_ms = (uint32_t)(GetTime() * 1000.0);

        net_update(&app, now_ms);

        if (app.in_battle) {
            if (IsKeyPressed(KEY_TAB)) {
                app.view_mode = (app.view_mode == VIEW_MODE_3D_WORLD)
                                ? VIEW_MODE_2D_BOARD : VIEW_MODE_3D_WORLD;
            }
            tank_update_physics(&app, dt, now_ms);
            if (app.view_mode == VIEW_MODE_3D_WORLD) {
                render_3d_battle(&app, now_ms);
            } else {
                render_tactical_board(&app, now_ms);
            }
        } else {
            render_hangar_screen(&app);
        }
    }

    net_shutdown(&app);
    if (app.has_tactical_tex) UnloadTexture(app.tactical_tex);
    CloseWindow();
    return 0;
}
