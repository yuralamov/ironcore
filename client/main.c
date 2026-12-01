#include <stdlib.h>
#include <raylib.h>
#include "client_state.h"

int main(int argc, char **argv) {
    const char *server_ip = (argc > 1) ? argv[1] : SERVER_DEFAULT_IP;
    int32_t start_x_m = (argc > 2) ? atoi(argv[2]) : 0;
    int32_t start_y_m = (argc > 3) ? atoi(argv[3]) : 0;

    ClientApp app = {0};
    app.pos = (Vec2i){ start_x_m * METER_MM, start_y_m * METER_MM };
    app.engine_running = true;
    app.fuel_ml = 460000;
    app.selected_shell = SHELL_AP;
    app.condition_pct = 100;
    map_init_default(&app.map);
    crew_init_healthy(&app.crew);

    if (!net_init(&app, server_ip)) {
        return EXIT_FAILURE;
    }

    InitWindow(SCREEN_W, SCREEN_H, "IronCore - Tactical Command Board");
    SetTargetFPS(60);

    while (!WindowShouldClose()) {
        uint32_t now_ms = enet_time_get();
        float dt = GetFrameTime();

        net_update(&app, now_ms);
        tank_update_physics(&app, dt, now_ms);
        render_tactical_board(&app, now_ms);
    }

    CloseWindow();
    net_shutdown(&app);
    return EXIT_SUCCESS;
}
