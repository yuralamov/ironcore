#include <math.h>
#include <raylib.h>
#include "client_state.h"

static Vector2 world_to_screen(Vec2i pos) {
    float sx = (SCREEN_W * 0.5f) + ((float)pos.x / METER_MM) * PIXELS_PER_METER;
    float sy = (SCREEN_H * 0.5f) - ((float)pos.y / METER_MM) * PIXELS_PER_METER;
    return (Vector2){ sx, sy };
}

static float angle_to_raylib_deg(int32_t a) {
    return -(float)a * (360.0f / (float)ANGLE_FULL);
}

// Отрисовка стандартного тактического условного знака по классу техники
static void draw_vehicle_tactical_symbol(Vector2 pos, uint8_t vclass, int32_t hull_yaw, Color col) {
    float deg = angle_to_raylib_deg(hull_yaw);

    if (vclass == VCLASS_LIGHT_TANK) {
        // Легкий танк / бронеавтомобиль: ромб с точкой в центре
        DrawPolyLinesEx(pos, 4, 11.0f, deg, 2.0f, col);
        DrawCircleV(pos, 3.0f, col);
    } else if (vclass == VCLASS_HEAVY_TANK) {
        // Тяжелый танк: жирный прямоугольник/ромб с двойной обводкой
        DrawPoly(pos, 4, 12.5f, deg, col);
        DrawPolyLinesEx(pos, 4, 15.0f, deg, 2.0f, col);
    } else if (vclass == VCLASS_SPG) {
        // САУ / ПТ-САУ: треугольник, направленный по курсу орудия
        DrawPoly(pos, 3, 12.0f, deg, col);
    } else if (vclass == VCLASS_SPAAG) {
        // ЗСУ: круг с зенитным лучом
        DrawCircleLines((int)pos.x, (int)pos.y, 10.0f, col);
        DrawLine((int)pos.x, (int)pos.y - 12, (int)pos.x, (int)pos.y + 12, col);
    } else if (vclass == VCLASS_TOWED_GUN) {
        // Буксируемое орудие (ПТО/гаубица): перечеркнутый круг
        DrawCircleLines((int)pos.x, (int)pos.y, 8.0f, col);
        DrawLine((int)pos.x - 8, (int)pos.y - 8, (int)pos.x + 8, (int)pos.y + 8, col);
    } else {
        // Средний танк (СТ) по умолчанию: классический тактический ромб
        DrawPoly(pos, 4, 10.5f, deg, col);
    }
}

void render_tactical_board(ClientApp *app, uint32_t now_ms) {
    BeginDrawing();
    ClearBackground((Color){ 235, 230, 215, 255 });

    for (int x = 0; x <= SCREEN_W; x += 100) {
        DrawLine(x, 0, x, SCREEN_H, (Color){ 200, 195, 180, 255 });
    }
    for (int y = 0; y <= SCREEN_H; y += 100) {
        DrawLine(0, y, SCREEN_W, y, (Color){ 200, 195, 180, 255 });
    }

    DrawCircleLines(SCREEN_W / 2, SCREEN_H / 2, 180, (Color){ 165, 120, 80, 140 });
    DrawCircleLines(SCREEN_W / 2, SCREEN_H / 2, 280, (Color){ 165, 120, 80, 140 });

    // Отрисовка грунтов и водных преград (шоссе, река, брод, болото)
    for (uint8_t i = 0; i < app->map.surface_count; i++) {
        SurfaceZone *sz = &app->map.surfaces[i];
        Vector2 tl = world_to_screen((Vec2i){ sz->area.min_x, sz->area.max_y });
        int w = (int)(((float)(sz->area.max_x - sz->area.min_x) / METER_MM) * PIXELS_PER_METER);
        int h = (int)(((float)(sz->area.max_y - sz->area.min_y) / METER_MM) * PIXELS_PER_METER);

        Color col = BLANK;
        if (sz->type == SURFACE_ASPHALT)           col = (Color){ 90, 90, 95, 180 };    // Серый асфальт
        else if (sz->type == SURFACE_DEEP_WATER)   col = (Color){ 40, 110, 200, 170 };  // Синяя глубокая река
        else if (sz->type == SURFACE_SHALLOW_FORD) col = (Color){ 110, 185, 220, 210 }; // Светлый брод
        else if (sz->type == SURFACE_SWAMP)        col = (Color){ 105, 115, 55, 150 };  // Болотная топь

        if (col.a > 0) DrawRectangle((int)tl.x, (int)tl.y, w, h, col);
    }

    // Лесные массивы (зоны маскировки)
    for (uint8_t i = 0; i < app->map.cover_count; i++) {
        CoverZone *cz = &app->map.covers[i];
        Vector2 c_scr = world_to_screen(cz->center);
        float r_px = ((float)cz->radius_mm / METER_MM) * PIXELS_PER_METER;
        DrawCircleV(c_scr, r_px, (Color){ 80, 140, 70, 65 });
        DrawCircleLines((int)c_scr.x, (int)c_scr.y, r_px, (Color){ 60, 110, 50, 140 });
    }

    // Здания и жесткие укрытия
    for (uint8_t i = 0; i < app->map.obstacle_count; i++) {
        ObstacleBox *ob = &app->map.obstacles[i];
        Vector2 top_left = world_to_screen((Vec2i){ ob->min_x, ob->max_y });
        int w = (int)(((float)(ob->max_x - ob->min_x) / METER_MM) * PIXELS_PER_METER);
        int h = (int)(((float)(ob->max_y - ob->min_y) / METER_MM) * PIXELS_PER_METER);
        DrawRectangle((int)top_left.x, (int)top_left.y, w, h, (Color){ 65, 65, 70, 230 });
        DrawRectangleLines((int)top_left.x, (int)top_left.y, w, h, BLACK);
    }

    // 1. Атмосферное освещение (Утро / День / Вечер / Ночь)
    if (app->env.time_of_day == TIME_MORNING) {
        DrawRectangle(0, 0, SCREEN_W, SCREEN_H, (Color){ 255, 190, 120, 35 }); // Рассветная дымка
    } else if (app->env.time_of_day == TIME_EVENING) {
        DrawRectangle(0, 0, SCREEN_W, SCREEN_H, (Color){ 220, 110, 60, 50 });  // Закатный свет
    } else if (app->env.time_of_day == TIME_NIGHT) {
        DrawRectangle(0, 0, SCREEN_W, SCREEN_H, (Color){ 10, 15, 35, 145 });    // Ночная темнота
    }

    // 2. Визуализация погоды (Туман, Дождь, Снег)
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

    // Круг радиосвязи (отображается только если рация включена на U)
    if (app->radio_active) {
        float radio_px = ((float)app->radio_range_mm / METER_MM) * PIXELS_PER_METER;
        DrawCircleLines((int)me_scr.x, (int)me_scr.y, radio_px, (Color){ 40, 100, 180, 90 });
    }

    // Сектор обзора с учетом оптики и эффективности командира
    // Круг радиосвязи (отображается только если рация включена на U)
    if (app->radio_active) {
        float radio_px = ((float)app->radio_range_mm / METER_MM) * PIXELS_PER_METER;
        DrawCircleLines((int)me_scr.x, (int)me_scr.y, radio_px, (Color){ 40, 100, 180, 90 });
    }

    // Проверяем, установлен ли тепловизор (ID 4) и включен ли тумблер T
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

    // Другие танки и призраки тактической памяти
    for (int i = 0; i < MAX_PLAYERS; i++) {
        TrackedContact *tc = &app->tracked[i];
        if (!tc->active) continue;

        uint32_t age = now_ms - tc->last_seen_ms;
        if (age > 15000) {
            tc->active = false;
            continue;
        }

        bool is_stale = (age > 250);
        Vector2 p_scr = world_to_screen(tc->pos);
        Color col = (tc->team_id == app->my_team) ? BLUE : RED;
        if (is_stale) col.a = 90;

        if (tc->source == CONTACT_AUDIO_PING) {
            // Акустический пеленг (звук двигателя, движения или выстрела за укрытием)
            float pulse = 14.0f + (float)((now_ms / 40) % 12);
            DrawCircleLines((int)p_scr.x, (int)p_scr.y, pulse, Fade(ORANGE, 0.85f));
            DrawCircleLines((int)p_scr.x, (int)p_scr.y, pulse * 0.6f, Fade(GOLD, 0.6f));
            DrawText("AUDIO", (int)p_scr.x + 14, (int)p_scr.y - 6, 11, ORANGE);
            continue;
        }

        draw_vehicle_tactical_symbol(p_scr, tc->vehicle_class, tc->hull_yaw, col);
        if (tc->team_id == app->my_team && !is_stale) {
            DrawText(TextFormat("ALLY %u [F:%u%%]", tc->player_id, tc->fuel_pct),
                     (int)p_scr.x + 12, (int)p_scr.y - 8, 12, col);
        } else {
            DrawText(TextFormat("ID:%u%s", tc->player_id, is_stale ? " (?)" : ""),
                     (int)p_scr.x + 12, (int)p_scr.y - 8, 12, col);
        }
    }

    // Вспышка попадания / разрыва снаряда
    if (app->has_impact_fx && (now_ms - app->last_impact_ms < 1500)) {
        Vector2 imp_scr = world_to_screen(app->last_impact_pos);
        float alpha = 1.0f - ((float)(now_ms - app->last_impact_ms) / 1500.0f);
        DrawCircleV(imp_scr, 14.0f, Fade(ORANGE, alpha));
        DrawCircleLines((int)imp_scr.x, (int)imp_scr.y, 22.0f, Fade(RED, alpha));
    }
    
    // Отрисовка активных дымовых завес (плывут по ветру и постепенно рассеиваются)
    for (uint8_t s = 0; s < app->smoke_count; s++) {
        SmokeCloudNet *sc = &app->smokes[s];
        Vector2 sc_scr = world_to_screen(sc->pos);
        float r_px = ((float)sc->radius_mm / METER_MM) * PIXELS_PER_METER;
        unsigned char alpha = (unsigned char)((sc->density_pct * 210) / 100);
        DrawCircleV(sc_scr, r_px, (Color){ 215, 220, 225, alpha });
        DrawCircleLines((int)sc_scr.x, (int)sc_scr.y, r_px, Fade(GRAY, 0.5f));
    }

    // Свой танк
    draw_vehicle_tactical_symbol(me_scr, app->vehicle_class, app->hull_yaw, DARKGREEN);
    float rad = -(float)app->turret_yaw * (2.0f * PI / (float)ANGLE_FULL);
    Vector2 barrel_end = { me_scr.x + cosf(rad) * 20.0f, me_scr.y + sinf(rad) * 20.0f };
    DrawLineEx(me_scr, barrel_end, 3.0f, BLACK);

    // Панель телеметрии (HUD)
    DrawRectangle(10, 10, 445, 275, (Color){ 30, 35, 30, 220 });
    DrawText(TextFormat("ID:%u | HP:%u%% | Conc:%u%% | Bank:%u (+%u)",
             app->my_id, app->condition_pct, app->crew.concussion_pct,
             app->bank_score, app->session_score),
             20, 18, 15, app->is_destroyed ? RED : RAYWHITE);
    int32_t alt_m = map_get_elevation_mm(&app->map, app->pos) / METER_MM;
    DrawText(TextFormat("Pos:(%d,%d)m Alt:+%dm | Spd:%d/%d | Fuel:%u/%uL%s",
             app->pos.x / 1000, app->pos.y / 1000, alt_m,
             (app->speed_mm_s * 36) / 10000, (app->max_speed_mm_s * 36) / 10000,
             app->fuel_ml / 1000, app->max_fuel_l,
             app->fuel_leaking ? " [LEAK!]" : ""), 20, 40, 14, LIGHTGRAY);
    SurfaceType surf = map_get_surface_at(&app->map, app->pos);
    const char *surf_name = "PLOWED FIELD (70%)";
    if (surf == SURFACE_ASPHALT)           surf_name = "ASPHALT ROAD (100%)";
    else if (surf == SURFACE_DIRT_ROAD)    surf_name = "DIRT ROAD (85%)";
    else if (surf == SURFACE_SHALLOW_FORD) surf_name = "SHALLOW FORD (45%)";
    else if (surf == SURFACE_SWAMP)        surf_name = "SWAMP / BOG (25% - DANGER!)";
    else if (surf == SURFACE_DEEP_WATER)   surf_name = "DEEP WATER (NEED OPVT!)";

    DrawText(TextFormat("Surface: %s%s", surf_name, app->is_bogged_down ? " [STUCK! PRESS G]" : ""),
             20, 212, 14, app->is_bogged_down ? RED : SKYBLUE);

    DrawText(TextFormat("CREW -> CMD:%u%% (%ums) | GUN:%u%% | LDR:%u%% | DRV:%u%%",
             app->crew.posts[POST_COMMANDER].efficiency, crew_get_command_delay_ms(&app->crew),
             app->crew.posts[POST_GUNNER].efficiency,
             app->crew.posts[POST_LOADER].efficiency,
             app->crew.posts[POST_DRIVER].efficiency), 20, 64, 14, GOLD);

    if (app->crew.is_field_repairing) {
        uint8_t pct = (app->crew.repair_target_ms > 0)
                      ? (uint8_t)((app->crew.repair_progress_ms * 100) / app->crew.repair_target_ms) : 0;
        DrawText(TextFormat("FIELD REPAIR / HEAL: %u%% (DO NOT MOVE!)", pct), 20, 88, 15, ORANGE);
    } else {
    if (app->crew.is_field_repairing) {
        uint8_t pct = (app->crew.repair_target_ms > 0)
                      ? (uint8_t)((app->crew.repair_progress_ms * 100) / app->crew.repair_target_ms) : 0;
        DrawText(TextFormat("FIELD REPAIR / HEAL: %u%% (DO NOT MOVE!)", pct), 20, 88, 15, ORANGE);
    } else {
        const char *sh_name = "AP";
        if (app->selected_shell == SHELL_HE) sh_name = "HE";
        else if (app->selected_shell == SHELL_SMOKE) sh_name = "SMK";

        DrawText(TextFormat("Shell[1-3]:%s (AP:%u HE:%u SMK:%u) | MG[V]:%u | Grn[X]:%u",
                 sh_name, app->ammo_ap, app->ammo_he, app->ammo_smoke, app->ammo_mg, app->smoke_grenades),
                 20, 88, 13, YELLOW);


    }

    DrawText(TextFormat("Last Event: %s",
             (app->combat_status_msg[0] != '\0') ? app->combat_status_msg : "None"), 20, 114, 15, SKYBLUE);
    DrawText("WASD: Drive | Arrows: Turret | SPACE: Fire | H: Repair | F: Assist | G: Winch", 20, 142, 12, GREEN);
    DrawText("1-3: AP/HE/SMK | X: Smoke Grn | E: Hatch | C: Camo | B: Hangar", 20, 164, 12, GREEN);

    if (app->warn_flags != 0) {
        DrawText(TextFormat("WARN: %s %s (Value: %u)",
                 (app->warn_flags & 1) ? "[OVERWEIGHT]" : "",
                 (app->warn_flags & 2) ? "[LOW POWER]" : "",
                 app->vehicle_value), 20, 188, 15, RED);
    } else {
        DrawText(TextFormat("Vehicle Value: %u pts | Engine [R]: %s",
                 app->vehicle_value, app->engine_running ? "ON" : "OFF"), 20, 188, 15, LIME);
    }

    // Часы, время суток, погода и влажность грунта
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

    DrawText(TextFormat("Time: %02u:%02u (%s) | Weather: %s | Wet: %u%%",
             hh, mm, tod_str, w_str, app->env.ground_wetness_pct), 20, 236, 14, GOLD);

    DrawText(TextFormat("Batt:%u%% | [T] Therm:%s | [U] Radio:%s",
             (uint32_t)app->battery_charge_pct,
             app->thermal_active ? "ON" : "OFF",
             app->radio_active ? "ON" : "SILENT"), 20, 256, 14,
             (app->battery_charge_pct < 20.0f) ? RED : SKYBLUE);
    }
    
    EndDrawing();
}
