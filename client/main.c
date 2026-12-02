#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <raylib.h>
#include "client_state.h"

static void parse_mods_arg(const char *arg, uint16_t *mods_out) {
    char buf[64];
    snprintf(buf, sizeof(buf), "%s", arg);
    char *tok = strtok(buf, ",");
    int idx = 0;
    while (tok && idx < MAX_EQUIPPED_MODS) {
        mods_out[idx++] = (uint16_t)atoi(tok);
        tok = strtok(NULL, ",");
    }
}

int main(int argc, char **argv) {
    const char *server_ip = (argc > 1) ? argv[1] : SERVER_DEFAULT_IP;
    int32_t start_x_m = (argc > 2) ? atoi(argv[2]) : 0;
    int32_t start_y_m = (argc > 3) ? atoi(argv[3]) : 0;
    uint16_t chassis_id = (argc > 4) ? (uint16_t)atoi(argv[4]) : 1;

    ClientApp app = {0};
    app.pos = (Vec2i){ start_x_m * METER_MM, start_y_m * METER_MM };
    app.req_chassis_id = chassis_id;
    if (argc > 5) {
        parse_mods_arg(argv[5], app.req_mods);
    }

    // Стартовые дефолты до прихода PacketWelcome от сервера
    app.engine_running = true;
    app.max_speed_mm_s = 14000;
    app.vision_range_mm = 400 * METER_MM;
    app.radio_range_mm = 800 * METER_MM;
    app.max_fuel_l = 460;
    app.fuel_ml = 460000;
    app.selected_shell = SHELL_AP;
    app.condition_pct = 100;
    crew_init_healthy(&app.crew);
    map_init_default(&app.map);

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
