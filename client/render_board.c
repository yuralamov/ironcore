/**
 * @file render_board.c
 * @brief Отрисовка 2D тактического планшета боя со штабной картой tactical_2d.png,
 * динамическим масштабом, разведданными, дымовыми завесами и HUD телеметрии.
 */

#include <math.h>
#include <raylib.h>
#include "client_state.h"

static Vector2 world_to_screen(const BattleMap *map, Vec2i wpos) {
    float map_w_m = (float)(map->half_width_mm * 2) / METER_MM;
    float map_h_m = (float)(map->half_height_mm * 2) / METER_MM;
    float scale_x = (float)SCREEN_W / map_w_m;
    float scale_y = (float)SCREEN_H / map_h_m;
    float scale = (scale_x < scale_y) ? scale_x : scale_y;

    float wx_m = (float)wpos.x / (float)METER_MM;
    float wy_m = (float)wpos.y / (float)METER_MM;
    return (Vector2){
        (SCREEN_W * 0.5f) + (wx_m * scale),
        (SCREEN_H * 0.5f) - (wy_m * scale)
    };
}

static float angle_to_raylib_deg(int32_t ang) {
    return -(((float)ang / (float)ANGLE_FULL) * 360.0f);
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
    } else {
        DrawPoly(pos, 4, 10.5f, deg, col);
    }
}

static void draw_base_zone(const BattleMap *map, const ObstacleBox *box, const char *label, Color col) {
    Vector2 tl = world_to_screen(map, (Vec2i){ box->min_x, box->max_y });
    Vector2 br = world_to_screen(map, (Vec2i){ box->max_x, box->min_y });
    int w = (int)(br.x - tl.x);
    int h = (int)(br.y - tl.y);
    DrawRectangle((int)tl.x, (int)tl.y, w, h, Fade(col, 0.22f));
    DrawRectangleLines((int)tl.x, (int)tl.y, w, h, col);
    DrawText(label, (int)tl.x + 4, (int)tl.y + h / 2 - 5, 10, col);
}

void render_tactical_board(ClientApp *app, uint32_t now_ms) {
    BeginDrawing();
    ClearBackground((Color){ 36, 40, 38, 255 });

    float map_w_m = (float)(app->map.half_width_mm * 2) / METER_MM;
    float map_h_m = (float)(app->map.half_height_mm * 2) / METER_MM;
    float scale_x = (float)SCREEN_W / map_w_m;
    float scale_y = (float)SCREEN_H / map_h_m;
    float board_scale = (scale_x < scale_y) ? scale_x : scale_y;
    int map_px_w = (int)(map_w_m * board_scale);
    int map_px_h = (int)(map_h_m * board_scale);
    int map_ox = (SCREEN_W - map_px_w) / 2;
    int map_oy = (SCREEN_H - map_px_h) / 2;

    if (app->has_tactical_tex) {
        DrawTexturePro(app->tactical_tex,
            (Rectangle){ 0, 0, (float)app->tactical_tex.width, (float)app->tactical_tex.height },
            (Rectangle){ (float)map_ox, (float)map_oy, (float)map_px_w, (float)map_px_h },
            (Vector2){ 0, 0 }, 0.0f, WHITE);
    } else {
        DrawRectangle(map_ox, map_oy, map_px_w, map_px_h, (Color){ 232, 226, 210, 255 });
    }

    draw_base_zone(&app->map, &app->map.base_alpha, "BASE ALPHA", BLUE);
    draw_base_zone(&app->map, &app->map.base_bravo, "BASE BRAVO", RED);

    if (app->env.time_of_day == TIME_NIGHT) {
        DrawRectangle(0, 0, SCREEN_W, SCREEN_H, (Color){ 10, 15, 35, 130 });
    } else if (app->env.weather == WEATHER_FOG) {
        DrawRectangle(0, 0, SCREEN_W, SCREEN_H, (Color){ 200, 205, 210, 85 });
    }

    Vector2 me_scr = world_to_screen(&app->map, app->pos);

    if (app->radio_active) {
        float radio_px = ((float)app->radio_range_mm / METER_MM) * board_scale;
        DrawCircleLines((int)me_scr.x, (int)me_scr.y, radio_px, (Color){ 40, 100, 180, 110 });
    }

    bool has_thermal_mod = false;
    for (int i = 0; i < MAX_EQUIPPED_MODS; i++) if (app->equipped_mods[i] == 4) has_thermal_mod = true;
    bool thermal_working = (has_thermal_mod && app->thermal_active && !(app->warn_flags & 2));

    float cmd_eff = app->crew.posts[POST_COMMANDER].efficiency / 100.0f;
    float env_mult = env_get_vision_multiplier_pct(&app->env, thermal_working) / 100.0f;
    float base_vis_m = (float)app->vision_range_mm / METER_MM;
    float view_range = (app->commander_exposed ? base_vis_m * 1.75f : base_vis_m) * cmd_eff * env_mult * board_scale;
    float half_fov_deg = app->commander_exposed ? 60.0f : 30.0f;
    float ray_deg = angle_to_raylib_deg(app->turret_yaw);

    Color cone_col = thermal_working ? (Color){ 50, 220, 180, 65 } : (Color){ 60, 160, 80, 55 };
    DrawCircleSector(me_scr, view_range, ray_deg - half_fov_deg, ray_deg + half_fov_deg, 24, cone_col);

    for (uint8_t w = 0; w < app->wreck_count; w++) {
        WreckNet *wk = &app->wrecks[w];
        Vector2 w_scr = world_to_screen(&app->map, wk->pos);
        draw_vehicle_tactical_symbol(w_scr, wk->vehicle_class, wk->hull_yaw, (Color){ 55, 55, 55, 220 });
        DrawText("WRECK", (int)w_scr.x - 16, (int)w_scr.y + 12, 10, DARKGRAY);
    }

    for (int i = 0; i < MAX_PLAYERS; i++) {
        TrackedContact *tc = &app->tracked[i];
        if (!tc->active || (now_ms - tc->last_seen_ms > 2000)) continue;

        Vector2 p_scr = world_to_screen(&app->map, tc->pos);
        if (tc->source == CONTACT_AUDIO_PING) {
            float pulse = 14.0f + (float)((now_ms / 40) % 12);
            DrawCircleLines((int)p_scr.x, (int)p_scr.y, pulse, Fade(ORANGE, 0.85f));
            DrawText("AUDIO", (int)p_scr.x + 14, (int)p_scr.y - 6, 11, ORANGE);
            continue;
        }
        Color col = (tc->team_id == app->my_team) ? BLUE : ((tc->source == CONTACT_DIRECT_VISION) ? RED : ORANGE);
        draw_vehicle_tactical_symbol(p_scr, tc->vehicle_class, tc->hull_yaw, col);
        float t_rad = ((float)tc->turret_yaw / (float)ANGLE_FULL) * 2.0f * 3.14159265f;
        DrawLineEx(p_scr, (Vector2){ p_scr.x + cosf(t_rad) * 18.0f, p_scr.y - sinf(t_rad) * 18.0f }, 3.0f, col);
        DrawText(TextFormat("P%u [%u%%]", tc->player_id, tc->condition_pct), (int)p_scr.x - 18, (int)p_scr.y - 24, 12, col);
    }

    for (uint8_t s = 0; s < app->smoke_count; s++) {
        SmokeCloudNet *sc = &app->smokes[s];
        Vector2 sc_scr = world_to_screen(&app->map, sc->pos);
        float r_px = ((float)sc->radius_mm / METER_MM) * board_scale;
        if (r_px < 4.0f) r_px = 4.0f;
        unsigned char alpha = (unsigned char)((sc->density_pct * 210) / 100);
        DrawCircleV(sc_scr, r_px, (Color){ 215, 220, 225, alpha });
    }

    if (app->has_impact_fx && (now_ms - app->last_impact_ms < 700)) {
        Vector2 fx = world_to_screen(&app->map, app->last_impact_pos);
        DrawCircleV(fx, 10.0f, Fade(YELLOW, 0.85f));
        DrawCircleLines((int)fx.x, (int)fx.y, 16.0f, RED);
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
             app->cfg.str_crew, app->crew.posts[POST_COMMANDER].efficiency, app->crew.posts[POST_GUNNER].efficiency,
             app->crew.posts[POST_LOADER].efficiency, app->crew.posts[POST_DRIVER].efficiency), 20, 42, 14, SKYBLUE);
    DrawText(TextFormat("%s:%u/%uL | %s:%d km/h",
             app->cfg.str_fuel, app->fuel_ml / 1000, app->max_fuel_l,
             app->cfg.str_speed, (app->speed_mm_s * 36) / 10000), 20, 64, 14, LIGHTGRAY);

    const char *sh_name = (app->selected_shell == SHELL_HE) ? "HE" : ((app->selected_shell == SHELL_SMOKE) ? "SMK" : "AP");
    DrawText(TextFormat("Shell[1-3]:%s (AP:%u HE:%u SMK:%u) | MG:%u | Grn:%u",
             sh_name, app->ammo_ap, app->ammo_he, app->ammo_smoke, app->ammo_mg, app->smoke_grenades),
             20, 88, 13, YELLOW);

    if (map_is_in_friendly_base(&app->map, app->my_team, app->pos)) {
        DrawText("[IN FRIENDLY BASE: PRESS Y TO RESUPPLY & REPAIR]", 20, 114, 14, GREEN);
    } else if (app->combat_status_msg[0] != '\0') {
        DrawText(app->combat_status_msg, 20, 114, 14, GOLD);
    }

    DrawText(TextFormat("%s%s%s%s: Drive | %s/%s: Turret | %s: Fire | TAB: 3D View",
             config_key_name(app->cfg.keys[ACT_THROTTLE_UP]), config_key_name(app->cfg.keys[ACT_STEER_LEFT]),
             config_key_name(app->cfg.keys[ACT_THROTTLE_DOWN]), config_key_name(app->cfg.keys[ACT_STEER_RIGHT]),
             config_key_name(app->cfg.keys[ACT_TURRET_LEFT]), config_key_name(app->cfg.keys[ACT_TURRET_RIGHT]),
             config_key_name(app->cfg.keys[ACT_FIRE_MAIN])), 20, 142, 12, GREEN);
    DrawText(TextFormat("%s: Repair | %s: Assist | %s: Winch | %s: Base | %s: Hangar",
             config_key_name(app->cfg.keys[ACT_SELF_REPAIR]), config_key_name(app->cfg.keys[ACT_ASSIST_ALLY]),
             config_key_name(app->cfg.keys[ACT_WINCH_PULL]), config_key_name(app->cfg.keys[ACT_BASE_RESUPPLY]),
             config_key_name(app->cfg.keys[ACT_RETURN_HANGAR])), 20, 162, 12, GREEN);
    DrawText(TextFormat("Map: %s | Pos: (%d m, %d m) | Elev: %d m",
             app->map.name, app->pos.x / METER_MM, app->pos.y / METER_MM,
             map_get_elevation_mm(&app->map, app->pos) / METER_MM), 20, 186, 13, LIGHTGRAY);

    SurfaceType surf = map_get_surface_at(&app->map, app->pos);
    const char *surf_name = "PLOWED FIELD (70%)";
    if (surf == SURFACE_ASPHALT)           surf_name = "ASPHALT ROAD (100%)";
    else if (surf == SURFACE_DIRT_ROAD)    surf_name = "DIRT ROAD (85%)";
    else if (surf == SURFACE_SHALLOW_FORD) surf_name = "SHALLOW FORD (45%)";
    else if (surf == SURFACE_SWAMP)        surf_name = "SWAMP / BOG (25%)";
    else if (surf == SURFACE_DEEP_WATER)   surf_name = "DEEP WATER (NEED OPVT!)";
    DrawText(TextFormat("%s: %s", app->cfg.str_surface, surf_name), 20, 212, 14, SKYBLUE);

    uint32_t hh = (app->env.world_time_sec / 3600) % 24;
    uint32_t mm = (app->env.world_time_sec % 3600) / 60;
    DrawText(TextFormat("%s UTC: %02u:%02u | %s:%u%% | [T]Therm:%s | [U]Radio:%s",
             app->cfg.str_time, hh, mm, app->cfg.str_battery, (uint32_t)app->battery_charge_pct,
             app->thermal_active ? "ON" : "OFF", app->radio_active ? "ON" : "SILENT"), 20, 238, 13, GOLD);

    EndDrawing();
}
