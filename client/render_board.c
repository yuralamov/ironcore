/**
 * @file render_board.c
 * @brief Отрисовка 2D тактического планшета боя: топография, тыловые базы, остовы техники,
 * разведданные (оптика, тепловизор, рация, акустика), дымовые завесы и HUD телеметрии.
 */

#include <math.h>
#include <raylib.h>
#include "client_state.h"

static Vector2 world_to_screen(Vec2i wpos) {
    float wx_m = (float)wpos.x / (float)METER_MM;
    float wy_m = (float)wpos.y / (float)METER_MM;
    return (Vector2){
        (SCREEN_W * 0.5f) + (wx_m * PIXELS_PER_METER),
        (SCREEN_H * 0.5f) - (wy_m * PIXELS_PER_METER)
    };
}

static float angle_to_raylib_deg(int32_t ang) {
    float deg = ((float)ang / (float)ANGLE_FULL) * 360.0f;
    return -deg;
}

static void draw_vehicle_tactical_symbol(Vector2 pos, uint8_t vclass, int32_t hull_yaw, Color col) {
    float deg = angle_to_raylib_deg(hull_yaw);

    if (vclass == VCLASS_LIGHT_TANK) {
        DrawPolyLinesEx(pos, 4, 11.0f, deg, 2.0f, col);
        DrawCircleV(pos, 3.0f, col);
    } else if (vclass == VCLASS_HEAVY_TANK) {
        DrawPoly(pos, 4, 12.5f, deg, col);
        DrawPolyLinesEx(pos, 4, 15.0f, deg, 2.0f, col);
    } else if (vclass == VCLASS_SPG) {
        DrawPoly(pos, 3, 12.0f, deg, col);
    } else if (vclass == VCLASS_SPAAG) {
        DrawCircleLines((int)pos.x, (int)pos.y, 10.0f, col);
        DrawLine((int)pos.x, (int)pos.y - 12, (int)pos.x, (int)pos.y + 12, col);
    } else if (vclass == VCLASS_TOWED_GUN) {
        DrawCircleLines((int)pos.x, (int)pos.y, 8.0f, col);
        DrawLine((int)pos.x - 8, (int)pos.y - 8, (int)pos.x + 8, (int)pos.y + 8, col);
    } else {
        DrawPoly(pos, 4, 10.5f, deg, col);
    }
}

static void draw_base_zone(const ObstacleBox *box, const char *label, Color col) {
    Vector2 tl = world_to_screen((Vec2i){ box->min_x, box->max_y });
    int w = (int)(((float)(box->max_x - box->min_x) / METER_MM) * PIXELS_PER_METER);
    int h = (int)(((float)(box->max_y - box->min_y) / METER_MM) * PIXELS_PER_METER);
    DrawRectangle((int)tl.x, (int)tl.y, w, h, Fade(col, 0.25f));
    DrawRectangleLines((int)tl.x, (int)tl.y, w, h, col);
    DrawText(label, (int)tl.x + 6, (int)tl.y + h / 2 - 6, 11, col);
}

void render_tactical_board(ClientApp *app, uint32_t now_ms) {
    BeginDrawing();
    ClearBackground((Color){ 232, 226, 210, 255 });

    // Координатная сетка (шаг 100 м)
    int step_px = (int)(100.0f * PIXELS_PER_METER);
    for (int x = SCREEN_W / 2; x < SCREEN_W; x += step_px) DrawLine(x, 0, x, SCREEN_H, (Color){ 200, 194, 178, 255 });
    for (int x = SCREEN_W / 2; x > 0; x -= step_px)        DrawLine(x, 0, x, SCREEN_H, (Color){ 200, 194, 178, 255 });
    for (int y = SCREEN_H / 2; y < SCREEN_H; y += step_px) DrawLine(0, y, SCREEN_W, y, (Color){ 200, 194, 178, 255 });
    for (int y = SCREEN_H / 2; y > 0; y -= step_px)        DrawLine(0, y, SCREEN_W, y, (Color){ 200, 194, 178, 255 });

    // Грунты и водные преграды
    for (uint8_t i = 0; i < app->map.surface_count; i++) {
        SurfaceZone *sz = &app->map.surfaces[i];
        Vector2 tl = world_to_screen((Vec2i){ sz->area.min_x, sz->area.max_y });
        int w = (int)(((float)(sz->area.max_x - sz->area.min_x) / METER_MM) * PIXELS_PER_METER);
        int h = (int)(((float)(sz->area.max_y - sz->area.min_y) / METER_MM) * PIXELS_PER_METER);

        Color col = BLANK;
        if (sz->type == SURFACE_ASPHALT)           col = (Color){ 90, 90, 95, 180 };
        else if (sz->type == SURFACE_DEEP_WATER)   col = (Color){ 40, 110, 200, 170 };
        else if (sz->type == SURFACE_SHALLOW_FORD) col = (Color){ 110, 185, 220, 210 };
        else if (sz->type == SURFACE_SWAMP)        col = (Color){ 105, 115, 55, 150 };
        if (col.a > 0) DrawRectangle((int)tl.x, (int)tl.y, w, h, col);
    }

    // Тыловые базы/ангары команд
    draw_base_zone(&app->map.base_alpha, "BASE ALPHA", BLUE);
    draw_base_zone(&app->map.base_bravo, "BASE BRAVO", RED);
    
    // Лесные массивы (маскировка)
    for (uint8_t i = 0; i < app->map.cover_count; i++) {
        Vector2 c = world_to_screen(app->map.covers[i].center);
        float r = ((float)app->map.covers[i].radius_mm / METER_MM) * PIXELS_PER_METER;
        DrawCircleV(c, r, (Color){ 165, 195, 145, 140 });
        DrawCircleLines((int)c.x, (int)c.y, r, (Color){ 90, 130, 75, 180 });
    }

    // Здания и препятствия
    for (uint8_t i = 0; i < app->map.obstacle_count; i++) {
        ObstacleBox *b = &app->map.obstacles[i];
        Vector2 tl = world_to_screen((Vec2i){ b->min_x, b->max_y });
        int w = (int)(((float)(b->max_x - b->min_x) / METER_MM) * PIXELS_PER_METER);
        int h = (int)(((float)(b->max_y - b->min_y) / METER_MM) * PIXELS_PER_METER);
        DrawRectangle((int)tl.x, (int)tl.y, w, h, (Color){ 110, 105, 95, 255 });
        DrawRectangleLines((int)tl.x, (int)tl.y, w, h, BLACK);
    }

    // Время суток и осадки
    if (app->env.time_of_day == TIME_MORNING) {
        DrawRectangle(0, 0, SCREEN_W, SCREEN_H, (Color){ 255, 190, 120, 35 });
    } else if (app->env.time_of_day == TIME_EVENING) {
        DrawRectangle(0, 0, SCREEN_W, SCREEN_H, (Color){ 220, 110, 60, 50 });
    } else if (app->env.time_of_day == TIME_NIGHT) {
        DrawRectangle(0, 0, SCREEN_W, SCREEN_H, (Color){ 10, 15, 35, 145 });
    }

    if (app->env.weather == WEATHER_FOG) {
        DrawRectangle(0, 0, SCREEN_W, SCREEN_H, (Color){ 200, 205, 210, 95 });
    } else if (app->env.weather == WEATHER_RAIN || app->env.weather == WEATHER_SNOW) {
        Color drop_col = (app->env.weather == WEATHER_RAIN) ? SKYBLUE : RAYWHITE;
        for (int i = 0; i < 60; i++) {
            int rx = ((i * 197 + (int)(now_ms / 4)) % SCREEN_W);
            int ry = ((i * 131 + (int)(now_ms / 2)) % SCREEN_H);
            if (app->env.weather == WEATHER_RAIN) DrawLine(rx, ry, rx - 4, ry + 12, Fade(drop_col, 0.5f));
            else DrawCircle(rx, ry, 2.0f, Fade(drop_col, 0.7f));
        }
    }

    Vector2 me_scr = world_to_screen(app->pos);

    if (app->radio_active) {
        float radio_px = ((float)app->radio_range_mm / METER_MM) * PIXELS_PER_METER;
        DrawCircleLines((int)me_scr.x, (int)me_scr.y, radio_px, (Color){ 40, 100, 180, 90 });
    }

    bool has_thermal_mod = false;
    for (int i = 0; i < MAX_EQUIPPED_MODS; i++) {
        if (app->equipped_mods[i] == 4) has_thermal_mod = true;
    }
    bool thermal_working = (has_thermal_mod && app->thermal_active && !(app->warn_flags & 2));

    float cmd_eff = app->crew.posts[POST_COMMANDER].efficiency / 100.0f;
    float env_mult = env_get_vision_multiplier_pct(&app->env, thermal_working) / 100.0f;
    float base_vis_m = (float)app->vision_range_mm / METER_MM;
    float view_range = (app->commander_exposed ? base_vis_m * 1.75f : base_vis_m) * cmd_eff * env_mult * PIXELS_PER_METER;
    float half_fov_deg = app->commander_exposed ? 60.0f : 30.0f;
    float ray_deg = angle_to_raylib_deg(app->turret_yaw);

    Color cone_col = thermal_working ? (Color){ 50, 220, 180, 55 } : (Color){ 60, 160, 80, 45 };
    DrawCircleSector(me_scr, view_range, ray_deg - half_fov_deg, ray_deg + half_fov_deg, 24, cone_col);

    // Остовы подбитой техники (остаются на карте на 3 минуты как укрытия и ориентиры)
    for (uint8_t w = 0; w < app->wreck_count; w++) {
        WreckNet *wk = &app->wrecks[w];
        Vector2 w_scr = world_to_screen(wk->pos);
        draw_vehicle_tactical_symbol(w_scr, wk->vehicle_class, wk->hull_yaw, (Color){ 55, 55, 55, 220 });
        DrawCircleV((Vector2){ w_scr.x + 3, w_scr.y - 4 }, 6.0f, Fade(DARKGRAY, 0.45f));
        DrawText("WRECK", (int)w_scr.x - 16, (int)w_scr.y + 12, 10, DARKGRAY);
    }

    // Контакты разведки и акустические пеленги
    for (int i = 0; i < MAX_PLAYERS; i++) {
        TrackedContact *tc = &app->tracked[i];
        if (!tc->active || (now_ms - tc->last_seen_ms > 2000)) continue;

        Vector2 p_scr = world_to_screen(tc->pos);
        if (tc->source == CONTACT_AUDIO_PING) {
            float pulse = 14.0f + (float)((now_ms / 40) % 12);
            DrawCircleLines((int)p_scr.x, (int)p_scr.y, pulse, Fade(ORANGE, 0.85f));
            DrawCircleLines((int)p_scr.x, (int)p_scr.y, pulse * 0.6f, Fade(GOLD, 0.6f));
            DrawText("AUDIO", (int)p_scr.x + 14, (int)p_scr.y - 6, 11, ORANGE);
            continue;
        }

        Color col = (tc->team_id == app->my_team) ? BLUE : ((tc->source == CONTACT_DIRECT_VISION) ? RED : ORANGE);
        draw_vehicle_tactical_symbol(p_scr, tc->vehicle_class, tc->hull_yaw, col);

        float t_rad = ((float)tc->turret_yaw / (float)ANGLE_FULL) * 2.0f * 3.14159265f;
        DrawLineEx(p_scr, (Vector2){ p_scr.x + cosf(t_rad) * 18.0f, p_scr.y - sinf(t_rad) * 18.0f }, 3.0f, col);
        DrawText(TextFormat("P%u [%u%%]", tc->player_id, tc->condition_pct), (int)p_scr.x - 18, (int)p_scr.y - 24, 12, col);
    }

    // Дымовые завесы
    for (uint8_t s = 0; s < app->smoke_count; s++) {
        SmokeCloudNet *sc = &app->smokes[s];
        Vector2 sc_scr = world_to_screen(sc->pos);
        float r_px = ((float)sc->radius_mm / METER_MM) * PIXELS_PER_METER;
        unsigned char alpha = (unsigned char)((sc->density_pct * 210) / 100);
        DrawCircleV(sc_scr, r_px, (Color){ 215, 220, 225, alpha });
        DrawCircleLines((int)sc_scr.x, (int)sc_scr.y, r_px, Fade(GRAY, 0.5f));
    }

    if (app->has_impact_fx && (now_ms - app->last_impact_ms < 700)) {
        Vector2 fx = world_to_screen(app->last_impact_pos);
        DrawCircleV(fx, 14.0f, Fade(YELLOW, 0.85f));
        DrawCircleLines((int)fx.x, (int)fx.y, 20.0f, RED);
    }

    draw_vehicle_tactical_symbol(me_scr, app->vehicle_class, app->hull_yaw, DARKGREEN);
    float my_t_rad = ((float)app->turret_yaw / (float)ANGLE_FULL) * 2.0f * 3.14159265f;
    DrawLineEx(me_scr, (Vector2){ me_scr.x + cosf(my_t_rad) * 20.0f, me_scr.y - sinf(my_t_rad) * 20.0f }, 3.5f, BLACK);

    // Панель телеметрии (HUD)
    DrawRectangle(10, 10, 470, 280, Fade(BLACK, 0.78f));
    DrawText(TextFormat("ID:%u | %s:%u%% | Conc:%u%% | %s:%u (+%u)",
             app->my_id, app->cfg.str_hull, app->condition_pct, app->crew.concussion_pct,
             app->cfg.str_bank, app->bank_score, app->session_score),
             20, 18, 15, app->is_destroyed ? RED : RAYWHITE);

    DrawText(TextFormat("%s: C:%u%% G:%u%% L:%u%% D:%u%%",
             app->cfg.str_crew,
             app->crew.posts[POST_COMMANDER].efficiency,
             app->crew.posts[POST_GUNNER].efficiency,
             app->crew.posts[POST_LOADER].efficiency,
             app->crew.posts[POST_DRIVER].efficiency), 20, 42, 14, SKYBLUE);

    DrawText(TextFormat("%s:%u/%uL | %s:%d km/h",
             app->cfg.str_fuel, app->fuel_ml / 1000, app->max_fuel_l,
             app->cfg.str_speed, (app->speed_mm_s * 36) / 10000), 20, 64, 14, LIGHTGRAY);

    if (app->crew.is_field_repairing) {
        uint8_t pct = (app->crew.repair_target_ms > 0)
                      ? (uint8_t)((app->crew.repair_progress_ms * 100) / app->crew.repair_target_ms) : 0;
        DrawText(TextFormat("FIELD REPAIR / HEAL: %u%% (DO NOT MOVE!)", pct), 20, 88, 14, ORANGE);
    } else {
        const char *sh_name = "AP";
        if (app->selected_shell == SHELL_HE) sh_name = "HE";
        else if (app->selected_shell == SHELL_SMOKE) sh_name = "SMK";

        DrawText(TextFormat("Shell[1-3]:%s (AP:%u HE:%u SMK:%u) | MG[V]:%u | Grn[X]:%u",
                 sh_name, app->ammo_ap, app->ammo_he, app->ammo_smoke, app->ammo_mg, app->smoke_grenades),
                 20, 88, 13, YELLOW);
    }

    if (map_is_in_friendly_base(&app->map, app->my_team, app->pos)) {
        DrawText("[IN FRIENDLY BASE: PRESS Y TO RESUPPLY & REPAIR]", 20, 114, 14, GREEN);
    } else if (app->combat_status_msg[0] != '\0') {
        DrawText(app->combat_status_msg, 20, 114, 14, GOLD);
    }

    DrawText(TextFormat("%s%s%s%s: Drive | %s/%s: Turret | %s: Fire | %s: MG | %s: Smoke",
             config_key_name(app->cfg.keys[ACT_THROTTLE_UP]),
             config_key_name(app->cfg.keys[ACT_STEER_LEFT]),
             config_key_name(app->cfg.keys[ACT_THROTTLE_DOWN]),
             config_key_name(app->cfg.keys[ACT_STEER_RIGHT]),
             config_key_name(app->cfg.keys[ACT_TURRET_LEFT]),
             config_key_name(app->cfg.keys[ACT_TURRET_RIGHT]),
             config_key_name(app->cfg.keys[ACT_FIRE_MAIN]),
             config_key_name(app->cfg.keys[ACT_FIRE_MG]),
             config_key_name(app->cfg.keys[ACT_SMOKE_GRENADE])), 20, 142, 12, GREEN);

    DrawText(TextFormat("%s: Repair | %s: Assist | %s: Winch | %s: Base | %s: Hangar",
             config_key_name(app->cfg.keys[ACT_SELF_REPAIR]),
             config_key_name(app->cfg.keys[ACT_ASSIST_ALLY]),
             config_key_name(app->cfg.keys[ACT_WINCH_PULL]),
             config_key_name(app->cfg.keys[ACT_BASE_RESUPPLY]),
             config_key_name(app->cfg.keys[ACT_RETURN_HANGAR])), 20, 162, 12, GREEN);

    DrawText(TextFormat("Pos: (%d m, %d m) | Elev: %d m",
             app->pos.x / METER_MM, app->pos.y / METER_MM,
             map_get_elevation_mm(&app->map, app->pos) / METER_MM), 20, 186, 13, LIGHTGRAY);

    SurfaceType surf = map_get_surface_at(&app->map, app->pos);
    const char *surf_name = "PLOWED FIELD (70%)";
    if (surf == SURFACE_ASPHALT)           surf_name = "ASPHALT ROAD (100%)";
    else if (surf == SURFACE_DIRT_ROAD)    surf_name = "DIRT ROAD (85%)";
    else if (surf == SURFACE_SHALLOW_FORD) surf_name = "SHALLOW FORD (45%)";
    else if (surf == SURFACE_SWAMP)        surf_name = "SWAMP / BOG (25% - DANGER!)";
    else if (surf == SURFACE_DEEP_WATER)   surf_name = "DEEP WATER (NEED OPVT!)";

    DrawText(TextFormat("%s: %s%s", app->cfg.str_surface, surf_name,
             app->is_bogged_down ? " [STUCK! PRESS G]" : ""),
             20, 212, 14, app->is_bogged_down ? RED : SKYBLUE);

    uint32_t hh = (app->env.world_time_sec / 3600) % 24;
    uint32_t mm = (app->env.world_time_sec % 3600) / 60;
    const char *tod_str = "DAY";
    if (app->env.time_of_day == TIME_MORNING) tod_str = "MORNING";
    else if (app->env.time_of_day == TIME_EVENING) tod_str = "EVENING";
    else if (app->env.time_of_day == TIME_NIGHT) tod_str = "NIGHT";

    const char *w_str = "CLEAR";
    if (app->env.weather == WEATHER_RAIN) w_str = "RAIN";
    else if (app->env.weather == WEATHER_SNOW) w_str = "SNOW";
    else if (app->env.weather == WEATHER_FOG) w_str = "FOG";

    DrawText(TextFormat("%s: %02u:%02u (%s) | %s: %s | Wet: %u%%",
             app->cfg.str_time, hh, mm, tod_str,
             app->cfg.str_weather, w_str, app->env.ground_wetness_pct), 20, 236, 14, GOLD);

    DrawText(TextFormat("%s:%u%% | [T] %s:%s | [U] %s:%s",
             app->cfg.str_battery, (uint32_t)app->battery_charge_pct,
             app->cfg.str_thermal, app->thermal_active ? "ON" : "OFF",
             app->cfg.str_radio, app->radio_active ? "ON" : "SILENT"), 20, 256, 14,
             (app->battery_charge_pct < 20.0f) ? RED : SKYBLUE);

    EndDrawing();
}
