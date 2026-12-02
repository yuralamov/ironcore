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

void render_tactical_board(ClientApp *app, uint32_t now_ms) {
    BeginDrawing();
    ClearBackground((Color){ 235, 230, 215, 255 }); // Бумажный тактический планшет

    // Координатная сетка (шаг 100 м)
    for (int x = 0; x <= SCREEN_W; x += 100) {
        DrawLine(x, 0, x, SCREEN_H, (Color){ 200, 195, 180, 255 });
    }
    for (int y = 0; y <= SCREEN_H; y += 100) {
        DrawLine(0, y, SCREEN_W, y, (Color){ 200, 195, 180, 255 });
    }

    // Условные изогипсы высоты в центре карты
    DrawCircleLines(SCREEN_W / 2, SCREEN_H / 2, 180, (Color){ 165, 120, 80, 140 });
    DrawCircleLines(SCREEN_W / 2, SCREEN_H / 2, 280, (Color){ 165, 120, 80, 140 });

    Vector2 me_scr = world_to_screen(app->pos);

    // Отрисовка лесных массивов (зоны маскировки)
    for (uint8_t i = 0; i < app->map.cover_count; i++) {
        CoverZone *cz = &app->map.covers[i];
        Vector2 c_scr = world_to_screen(cz->center);
        float r_px = ((float)cz->radius_mm / METER_MM) * PIXELS_PER_METER;
        DrawCircleV(c_scr, r_px, (Color){ 80, 140, 70, 65 });
        DrawCircleLines((int)c_scr.x, (int)c_scr.y, r_px, (Color){ 60, 110, 50, 140 });
    }

    // Отрисовка зданий и жестких укрытий (перекрывают обзор и движение)
    for (uint8_t i = 0; i < app->map.obstacle_count; i++) {
        ObstacleBox *ob = &app->map.obstacles[i];
        Vector2 top_left = world_to_screen((Vec2i){ ob->min_x, ob->max_y });
        int w = (int)(((float)(ob->max_x - ob->min_x) / METER_MM) * PIXELS_PER_METER);
        int h = (int)(((float)(ob->max_y - ob->min_y) / METER_MM) * PIXELS_PER_METER);
        DrawRectangle((int)top_left.x, (int)top_left.y, w, h, (Color){ 65, 65, 70, 230 });
        DrawRectangleLines((int)top_left.x, (int)top_left.y, w, h, BLACK);
    }

    // Круг дальности радиосвязи (800 м)
    DrawCircleLines((int)me_scr.x, (int)me_scr.y, 800.0f * PIXELS_PER_METER, (Color){ 40, 100, 180, 90 });

    // Сектор обзора (расширяется, если командир вылез из люка)
    float view_range = (app->commander_exposed ? 700.0f : 400.0f) * PIXELS_PER_METER;
    float half_fov_deg = app->commander_exposed ? 60.0f : 30.0f;
    float ray_deg = angle_to_raylib_deg(app->turret_yaw);
    DrawCircleSector(me_scr, view_range, ray_deg - half_fov_deg, ray_deg + half_fov_deg, 24,
                     (Color){ 60, 160, 80, 45 });

    // Отрисовка обнаруженных танков и «призрачных меток» тактической памяти (15 сек)
    for (int i = 0; i < MAX_PLAYERS; i++) {
        TrackedContact *tc = &app->tracked[i];
        if (!tc->active) continue;

        uint32_t age = now_ms - tc->last_seen_ms;
        if (age > 15000) {
            tc->active = false;
            continue;
        }

        bool is_stale = (age > 250); // Потерян из виду -> призрак памяти
        Vector2 p_scr = world_to_screen(tc->pos);
        Color col = (tc->team_id == app->my_team) ? BLUE : RED;
        if (is_stale) col.a = 90;

        DrawPoly(p_scr, 4, 10.0f, angle_to_raylib_deg(tc->hull_yaw), col);

        if (tc->team_id == app->my_team && !is_stale) {
            DrawText(TextFormat("ALLY %u [F:%u%%]", tc->player_id, tc->fuel_pct),
                     (int)p_scr.x + 12, (int)p_scr.y - 8, 12, col);
        } else {
            DrawText(TextFormat("ID:%u%s", tc->player_id, is_stale ? " (?)" : ""),
                     (int)p_scr.x + 12, (int)p_scr.y - 8, 12, col);
        }
    }

    // Отрисовка своего танка (корпус + ствол башни)
    DrawPoly(me_scr, 4, 11.0f, angle_to_raylib_deg(app->hull_yaw), DARKGREEN);
    float rad = -(float)app->turret_yaw * (2.0f * PI / (float)ANGLE_FULL);
    Vector2 barrel_end = { me_scr.x + cosf(rad) * 20.0f, me_scr.y + sinf(rad) * 20.0f };
    DrawLineEx(me_scr, barrel_end, 3.0f, BLACK);

    // Круг дальности радиосвязи из реальных ТТХ машины
    float radio_px = ((float)app->radio_range_mm / METER_MM) * PIXELS_PER_METER;
    DrawCircleLines((int)me_scr.x, (int)me_scr.y, radio_px, (Color){ 40, 100, 180, 90 });

    // Сектор обзора с учетом оптики и эффективности командира
    float cmd_eff = app->crew.posts[POST_COMMANDER].efficiency / 100.0f;
    float base_vis_m = (float)app->vision_range_mm / METER_MM;
    float view_range = (app->commander_exposed ? base_vis_m * 1.75f : base_vis_m) * cmd_eff * PIXELS_PER_METER;

    // Панель телеметрии (HUD)
    DrawRectangle(10, 10, 440, 235, (Color){ 30, 35, 30, 220 });
    DrawText(TextFormat("ID: %u | Team: %u | Hull HP: %u%% | Concussion: %u%%",
             app->my_id, app->my_team, app->condition_pct, app->crew.concussion_pct), 20, 18, 16,
             app->is_destroyed ? RED : RAYWHITE);
    DrawText(TextFormat("Pos: (%d,%d)m | Spd: %d/%d km/h | Fuel: %u/%u L",
             app->pos.x / 1000, app->pos.y / 1000,
             (app->speed_mm_s * 36) / 10000, (app->max_speed_mm_s * 36) / 10000,
             app->fuel_ml / 1000, app->max_fuel_l), 20, 40, 15, LIGHTGRAY);

    if (app->warn_flags != 0) {
        DrawText(TextFormat("WARN: %s %s (Value: %u)",
                 (app->warn_flags & 1) ? "[OVERWEIGHT]" : "",
                 (app->warn_flags & 2) ? "[LOW POWER]" : "",
                 app->vehicle_value), 20, 188, 15, RED);
    } else {
        DrawText(TextFormat("Vehicle Value: %u pts | Engine [R]: %s",
                 app->vehicle_value, app->engine_running ? "ON" : "OFF"), 20, 188, 15, LIME);
    }

    // Статус 4 постов экипажа
    DrawText(TextFormat("CREW EFF -> CMD:%u%% (Delay:%ums) | GUN:%u%% | LDR:%u%% | DRV:%u%%",
             app->crew.posts[POST_COMMANDER].efficiency, crew_get_command_delay_ms(&app->crew),
             app->crew.posts[POST_GUNNER].efficiency,
             app->crew.posts[POST_LOADER].efficiency,
             app->crew.posts[POST_DRIVER].efficiency), 20, 64, 14, GOLD);

    // Прогресс полевого ремонта (если запущен на H)
    if (app->crew.is_field_repairing) {
        uint8_t pct = (app->crew.repair_target_ms > 0)
                      ? (uint8_t)((app->crew.repair_progress_ms * 100) / app->crew.repair_target_ms) : 0;
        DrawText(TextFormat("FIELD REPAIR / HEAL IN PROGRESS: %u%% (DO NOT MOVE!)", pct), 20, 88, 15, ORANGE);
    } else {
        DrawText(TextFormat("Shell [1/2]: %s | Hatch [E]: %s | Camo [C]: %s",
                 (app->selected_shell == SHELL_AP) ? "AP" : "HE",
                 app->commander_exposed ? "OPEN" : "CLOSED",
                 app->camo_net ? "ON" : "OFF"), 20, 88, 15, YELLOW);
    }

    DrawText(TextFormat("Last Event: %s",
             (app->combat_status_msg[0] != '\0') ? app->combat_status_msg : "None"), 20, 114, 15, SKYBLUE);
    DrawText("WASD: Drive | Arrows: Turret | SPACE: Fire | H: Field Repair", 20, 144, 14, GREEN);
    DrawText("1/2: AP/HE | E: Hatch | C: Camo | R: Engine", 20, 166, 14, GREEN);

    // Вспышка попадания / разрыва снаряда
    if (app->has_impact_fx && (now_ms - app->last_impact_ms < 1500)) {
        Vector2 imp_scr = world_to_screen(app->last_impact_pos);
        float alpha = 1.0f - ((float)(now_ms - app->last_impact_ms) / 1500.0f);
        DrawCircleV(imp_scr, 14.0f, Fade(ORANGE, alpha));
        DrawCircleLines((int)imp_scr.x, (int)imp_scr.y, 22.0f, Fade(RED, alpha));
    }

    EndDrawing();
}
