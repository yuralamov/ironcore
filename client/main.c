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
#include "asset_store.h"
#include "app_icon.h"

static void client_load_ini(ClientApp *app, const char *ini_path) {
    snprintf(app->etc_dir, sizeof(app->etc_dir), "./client/etc");
    snprintf(app->dev_assets_dir, sizeof(app->dev_assets_dir), "../ironcore_data/ironcore_assets");
    snprintf(app->cache_dir, sizeof(app->cache_dir), "./client/var/cache/assets");
    snprintf(app->log_dir, sizeof(app->log_dir), "./client/var/log");
    snprintf(app->log_file, sizeof(app->log_file), "client.log");
    snprintf(app->cfg_server_host, sizeof(app->cfg_server_host), "127.0.0.1");
    app->cfg_server_port = SERVER_PORT;
    app->cfg_cdn_url[0] = '\0';

    FILE *f = fopen(ini_path, "r");
    if (!f) return;

    char line[384];
    while (fgets(line, sizeof(line), f)) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r' || line[len - 1] == ' ')) {
            line[--len] = '\0';
        }
        if (line[0] == '#' || line[0] == '[' || line[0] == '\0') continue;
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        const char *k = line;
        const char *v = eq + 1;

        if (strcmp(k, "etc_dir") == 0)             snprintf(app->etc_dir, sizeof(app->etc_dir), "%s", v);
        else if (strcmp(k, "dev_assets_dir") == 0) snprintf(app->dev_assets_dir, sizeof(app->dev_assets_dir), "%s", v);
        else if (strcmp(k, "cache_dir") == 0)      snprintf(app->cache_dir, sizeof(app->cache_dir), "%s", v);
        else if (strcmp(k, "log_dir") == 0)        snprintf(app->log_dir, sizeof(app->log_dir), "%s", v);
        else if (strcmp(k, "log_file") == 0)       snprintf(app->log_file, sizeof(app->log_file), "%s", v);
        else if (strcmp(k, "server_host") == 0)    snprintf(app->cfg_server_host, sizeof(app->cfg_server_host), "%s", v);
        else if (strcmp(k, "server_port") == 0)    app->cfg_server_port = (uint16_t)atoi(v);
        else if (strcmp(k, "cdn_url") == 0)        snprintf(app->cfg_cdn_url, sizeof(app->cfg_cdn_url), "%s", v);
    }
    fclose(f);
}

static void client_load_last_scenario(ClientApp *app) {
    app->selected_scenario_id[0] = '\0';
    FILE *f = fopen("./client/var/last_scenario.txt", "r");
    if (!f) return;
    if (fgets(app->selected_scenario_id, sizeof(app->selected_scenario_id), f)) {
        size_t len = strlen(app->selected_scenario_id);
        while (len > 0 && (app->selected_scenario_id[len - 1] == '\n' ||
                           app->selected_scenario_id[len - 1] == '\r')) {
            app->selected_scenario_id[--len] = '\0';
        }
    }
    fclose(f);
}

int main(int argc, char **argv) {
    ClientApp app = {0};
    client_load_ini(&app, "./client/etc/client.ini");
    client_load_last_scenario(&app);
    asset_store_configure(app.dev_assets_dir, app.etc_dir, app.cache_dir);

    if (argc >= 2 && argv[1][0] != '\0') {
        snprintf(app.cfg_server_host, sizeof(app.cfg_server_host), "%s", argv[1]);
    }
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

    map_init_default(&app.map);
    env_init_default(&app.env);
    crew_init_healthy(&app.crew);

    if (!net_init(&app, app.cfg_server_host)) {
        fprintf(stderr, "Failed to initialize network.\n");
        return 1;
    }

    InitWindow(SCREEN_W, SCREEN_H, "IronCore: Tactical Armored Warfare (2D / 3D)");
    Image icon = LoadImageFromMemory(".png", assets_ironcore_logo_png, (int)assets_ironcore_logo_png_len);
    if (icon.data != NULL) {
        ImageFormat(&icon, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
        ImageResize(&icon, 64, 64);
        SetWindowIcon(icon);
        UnloadImage(icon);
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
