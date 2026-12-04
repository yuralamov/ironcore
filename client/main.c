#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <raylib.h>
#include "client_state.h"

int main(int argc, char **argv) {
    const char *server_ip = (argc > 1) ? argv[1] : SERVER_DEFAULT_IP;
    const char *callsign  = (argc > 2) ? argv[2] : "Gromoboy";
    int32_t start_x_m     = (argc > 3) ? atoi(argv[3]) : 0;
    int32_t start_y_m     = (argc > 4) ? atoi(argv[4]) : 0;

    ClientApp app = {0};
    config_load_from_file(&app.cfg, "client/controls.ini");
    snprintf(app.callsign, sizeof(app.callsign), "%s", callsign);
    app.pos = (Vec2i){ start_x_m * METER_MM, start_y_m * METER_MM };
    app.engine_running = true;
    app.max_speed_mm_s = 14000;
    app.vision_range_mm = 400 * METER_MM;
    app.radio_range_mm = 800 * METER_MM;
    app.max_fuel_l = 460;
    app.fuel_ml = 460000;
    app.selected_shell = SHELL_AP;
    app.condition_pct = 100;
    app.active_chassis_id = 1;
    crew_init_healthy(&app.crew);
    map_init_default(&app.map);
    env_init_default(&app.env);
    app.radio_active = true;

    if (!net_init(&app, server_ip)) {
        return EXIT_FAILURE;
    }

    InitWindow(SCREEN_W, SCREEN_H, "IronCore - Tactical Command & Hangar");
    SetTargetFPS(60);

    while (!WindowShouldClose()) {
        uint32_t now_ms = enet_time_get();
        float dt = GetFrameTime();

        net_update(&app, now_ms);

        if (app.in_battle) {
            tank_update_physics(&app, dt, now_ms);
            render_tactical_board(&app, now_ms);
        } else {
            render_hangar_screen(&app);
        }
    }

    CloseWindow();
    net_shutdown(&app);
    return EXIT_SUCCESS;
}
