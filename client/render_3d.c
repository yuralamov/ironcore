/**
 * @file render_3d.c
 * @brief 3D-прототип боя на Raylib 3D: камеры командира, наводчика и 3-го лица,
 * 3D-окружение, техника, дымовые завесы, баллистическая сетка и мини-планшет.
 */

#include <math.h>
#include <raylib.h>
#include <rlgl.h>
#include "client_state.h"
#include "render_driver.h"

static Vector3 world_to_3d(Vec2i wpos, float y_m) {
    float x_m = (float)wpos.x / (float)METER_MM;
    float z_m = -(float)wpos.y / (float)METER_MM;
    return (Vector3){ x_m, y_m, z_m };
}

static float yaw_to_deg_3d(int32_t yaw) {
    return ((float)yaw / (float)ANGLE_FULL) * 360.0f;
}

/** @brief Процедурная 3D-модель бронетехники (в будущем заменяется на .glb из Blender) */
static void draw_tank_3d(Vec2i pos, float elev_m, int32_t hull_yaw, int32_t turret_yaw,
                         int32_t hull_pitch, int32_t gun_pitch,
                         uint8_t vclass, Color hull_col, bool is_wreck) {
    Vector3 base = world_to_3d(pos, elev_m);
    float hull_deg  = yaw_to_deg_3d(hull_yaw);
    float tur_deg   = yaw_to_deg_3d(turret_yaw);
    float hpitch_deg = yaw_to_deg_3d(hull_pitch);
    float gpitch_deg = yaw_to_deg_3d(gun_pitch + hull_pitch);

    float w = (vclass == VCLASS_LIGHT_TANK) ? 2.1f : ((vclass == VCLASS_HEAVY_TANK) ? 3.5f : 3.0f);
    float h = (vclass == VCLASS_LIGHT_TANK) ? 1.1f : 1.3f;
    float l = (vclass == VCLASS_LIGHT_TANK) ? 4.2f : ((vclass == VCLASS_HEAVY_TANK) ? 6.4f : 5.8f);

    // Корпус машины (с учетом раскачки подвески при разгоне/торможении)
    rlPushMatrix();
        rlTranslatef(base.x, base.y + h * 0.5f + 0.3f, base.z);
        rlRotatef(hull_deg, 0.0f, 1.0f, 0.0f);
        rlRotatef(hpitch_deg, 0.0f, 0.0f, 1.0f);
        DrawCube((Vector3){0, 0, 0}, l, h, w, hull_col);
        DrawCubeWires((Vector3){0, 0, 0}, l, h, w, is_wreck ? DARKGRAY : BLACK);
    rlPopMatrix();

    // Башня и ствол орудия с вертикальной наводкой
    rlPushMatrix();
        rlTranslatef(base.x, base.y + h + 0.65f, base.z);
        rlRotatef(tur_deg, 0.0f, 1.0f, 0.0f);
        if (vclass != VCLASS_SPG) {
            DrawCube((Vector3){0, 0, 0}, l * 0.42f, 0.75f, w * 0.68f, hull_col);
            DrawCubeWires((Vector3){0, 0, 0}, l * 0.42f, 0.75f, w * 0.68f, BLACK);
        }
        if (vclass != VCLASS_LIGHT_TANK) {
            rlRotatef(gpitch_deg, 0.0f, 0.0f, 1.0f);
            DrawCube((Vector3){l * 0.48f, 0.05f, 0.0f}, l * 0.65f, 0.16f, 0.16f, DARKGRAY);
        }
    rlPopMatrix();
}

static Color get_terrain_cell_color(const BattleMap *map, Vec2i wpos, float y_m) {
    SurfaceType surf = map_get_surface_at(map, wpos);
    if (surf == SURFACE_ASPHALT)      return (Color){ 75, 78, 82, 255 };    // Асфальтовое шоссе
    if (surf == SURFACE_DIRT_ROAD)    return (Color){ 130, 110, 82, 255 };  // Грунтовая дорога
    if (surf == SURFACE_SHALLOW_FORD) return (Color){ 145, 165, 155, 255 }; // Песчаный брод
    if (surf == SURFACE_SWAMP)        return (Color){ 88, 96, 48, 255 };    // Топкое болото
    if (surf == SURFACE_CONCRETE)     return (Color){ 115, 118, 122, 255 }; // Бетонные плиты
    if (surf == SURFACE_GRAVEL)       return (Color){ 140, 134, 124, 255 }; // Щебень
    if (surf == SURFACE_ICE)          return (Color){ 185, 215, 235, 255 }; // Лёд
    if (y_m < -0.2f)                  return (Color){ 50, 80, 110, 255 };   // Русло реки
    if (y_m > 7.0f)                   return (Color){ 138, 130, 102, 255 }; // Вершина холма
    if (y_m > 2.0f)                   return (Color){ 118, 132, 82, 255 };  // Склон
    return (Color){ 102, 124, 74, 255 };                                    // Луг / равнина
}

/** @brief Отрисовка объемного 3D-рельефа местности (Terrain Mesh) с грунтами и дорогами */
static void draw_terrain_mesh_3d(const BattleMap *map, Vec2i center_pos) {
    const int step_m = 25;
    int cx_m = ((center_pos.x / METER_MM) / step_m) * step_m;
    int cz_m = ((-center_pos.y / METER_MM) / step_m) * step_m;

    int min_x = cx_m - 350, max_x = cx_m + 350;
    int min_z = cz_m - 350, max_z = cz_m + 350;

    int map_min_x = -map->half_width_mm / METER_MM;
    int map_max_x =  map->half_width_mm / METER_MM;
    int map_min_z = -map->half_height_mm / METER_MM;
    int map_max_z =  map->half_height_mm / METER_MM;

    if (min_x < map_min_x) min_x = map_min_x;
    if (max_x > map_max_x) max_x = map_max_x;
    if (min_z < map_min_z) min_z = map_min_z;
    if (max_z > map_max_z) max_z = map_max_z;

    rlBegin(RL_TRIANGLES);
    for (int z = min_z; z < max_z; z += step_m) {
        for (int x = min_x; x < max_x; x += step_m) {
            Vec2i p00 = { x * METER_MM,          -z * METER_MM };
            Vec2i p10 = { (x + step_m) * METER_MM, -z * METER_MM };
            Vec2i p01 = { x * METER_MM,          -(z + step_m) * METER_MM };
            Vec2i p11 = { (x + step_m) * METER_MM, -(z + step_m) * METER_MM };

            float y00 = (float)map_get_elevation_mm(map, p00) / METER_MM;
            float y10 = (float)map_get_elevation_mm(map, p10) / METER_MM;
            float y01 = (float)map_get_elevation_mm(map, p01) / METER_MM;
            float y11 = (float)map_get_elevation_mm(map, p11) / METER_MM;

            Vec2i p_mid = { (x + step_m / 2) * METER_MM, -(z + step_m / 2) * METER_MM };
            Color col = get_terrain_cell_color(map, p_mid, (y00 + y11) * 0.5f);

            rlColor4ub(col.r, col.g, col.b, 255);
            rlVertex3f((float)x,          y00, (float)z);
            rlVertex3f((float)x,          y01, (float)(z + step_m));
            rlVertex3f((float)(x + step_m), y10, (float)z);

            rlVertex3f((float)(x + step_m), y10, (float)z);
            rlVertex3f((float)x,          y01, (float)(z + step_m));
            rlVertex3f((float)(x + step_m), y11, (float)(z + step_m));
        }
    }
    rlEnd();
    
    float water_w = (float)(max_x - min_x);
    float water_l = (float)(max_z - min_z);
    float water_cx = (float)(min_x + max_x) * 0.5f;
    float water_cz = (float)(min_z + max_z) * 0.5f;
    DrawCube((Vector3){ water_cx, -0.05f, water_cz }, water_w, 0.08f, water_l,
             Fade((Color){ 30, 95, 185, 255 }, 0.68f));
}

void render_3d_battle(ClientApp *app, uint32_t now_ms) {
    // Переключение камер в 3D-режиме (F1: 3-е лицо, F2: Командир, F3: Прицел наводчика)
    if (IsKeyPressed(KEY_F1)) app->cam_3d_mode = CAM_3D_THIRD_PERSON;
    if (IsKeyPressed(KEY_F2)) app->cam_3d_mode = CAM_3D_COMMANDER;
    if (IsKeyPressed(KEY_F3)) app->cam_3d_mode = CAM_3D_GUNNER_SIGHT;

    float my_elev_m = (float)map_get_elevation_mm(&app->map, app->pos) / (float)METER_MM;
    Vector3 me_3d = world_to_3d(app->pos, my_elev_m);

    float tur_rad = ((float)app->turret_yaw / (float)ANGLE_FULL) * 2.0f * 3.14159265f;
    Vector3 look_dir = { cosf(tur_rad), 0.0f, -sinf(tur_rad) };

    Camera3D cam = { .up = { 0.0f, 1.0f, 0.0f }, .projection = CAMERA_PERSPECTIVE };

    if (app->cam_3d_mode == CAM_3D_GUNNER_SIGHT) {
        float pitch_rad = ((float)(app->gun_pitch + app->hull_pitch) / (float)ANGLE_FULL) * 2.0f * 3.14159265f;
        float aim_dy = sinf(pitch_rad) * 100.0f;
        cam.position = (Vector3){ me_3d.x + look_dir.x * 2.8f, me_3d.y + 2.05f, me_3d.z + look_dir.z * 2.8f };
        cam.target   = (Vector3){ cam.position.x + look_dir.x * 100.0f, cam.position.y + aim_dy, cam.position.z + look_dir.z * 100.0f };
        cam.fovy     = 18.0f; // Оптическое увеличение прицела (~4x)
    } else if (app->cam_3d_mode == CAM_3D_COMMANDER) {
        // Камера командира: если люк открыт (E) — выше над башней с широким биноклем
        float hatch_h = app->commander_exposed ? 3.4f : 2.55f;
        cam.position = (Vector3){ me_3d.x, me_3d.y + hatch_h, me_3d.z };
        cam.target   = (Vector3){ cam.position.x + look_dir.x * 60.0f, cam.position.y - 1.5f, cam.position.z + look_dir.z * 60.0f };
        cam.fovy     = app->commander_exposed ? 72.0f : 42.0f;
    } else {
        // Камера от 3-го лица позади и выше башни по направлению орудия
        cam.position = (Vector3){ me_3d.x - look_dir.x * 13.0f, me_3d.y + 5.8f, me_3d.z - look_dir.z * 13.0f };
        cam.target   = (Vector3){ me_3d.x + look_dir.x * 18.0f, me_3d.y + 1.6f, me_3d.z + look_dir.z * 18.0f };
        cam.fovy     = 55.0f;
    }

    Color sky_col = (Color){ 155, 195, 235, 255 };
    if (app->env.time_of_day == TIME_MORNING)      sky_col = (Color){ 220, 175, 145, 255 };
    else if (app->env.time_of_day == TIME_EVENING) sky_col = (Color){ 195, 115, 85, 255 };
    else if (app->env.time_of_day == TIME_NIGHT)   sky_col = (Color){ 14, 18, 32, 255 };
    if (app->env.weather == WEATHER_FOG)           sky_col = (Color){ 185, 190, 195, 255 };

    BeginDrawing();
    ClearBackground(sky_col);
    BeginMode3D(cam);

    // Земля (поле боя) и координатная сетка
    draw_terrain_mesh_3d(&app->map, app->pos);

    // Тыловые базы команд (маркерные зоны на земле)
    DrawCube((Vector3){ -540.0f, 0.08f, 0.0f }, 80.0f, 0.15f, 120.0f, Fade(BLUE, 0.45f));
    DrawCube((Vector3){  540.0f, 0.08f, 0.0f }, 80.0f, 0.15f, 120.0f, Fade(RED, 0.45f));

    // Капитальные здания и укрытия
    for (uint16_t i = 0; i < app->map.obstacle_count; i++) {
        if (app->map.obstacles[i].state == 2) continue;
        ObstacleBox *b = &app->map.obstacles[i].box;
        float cx = ((float)(b->min_x + b->max_x) * 0.5f) / METER_MM;
        float cz = -((float)(b->min_y + b->max_y) * 0.5f) / METER_MM;
        if (fabsf(cx - me_3d.x) > 450.0f || fabsf(cz - me_3d.z) > 450.0f) continue;

        float sx = (float)(b->max_x - b->min_x) / METER_MM;
        float sz_len = (float)(b->max_y - b->min_y) / METER_MM;
        float surf_y = (float)map_get_elevation_mm(&app->map, (Vec2i){ (int32_t)(cx * METER_MM), (int32_t)(-cz * METER_MM) }) / METER_MM;
        DrawCube((Vector3){ cx, surf_y + 4.0f, cz }, sx, 8.0f, sz_len, (Color){ 130, 125, 115, 255 });
        DrawCubeWires((Vector3){ cx, surf_y + 4.0f, cz }, sx, 8.0f, sz_len, BLACK);
    }

    // Лесные массивы (процедурные группы деревьев)
    for (uint8_t i = 0; i < app->map.cover_count; i++) {
        Vector3 fc = world_to_3d(app->map.covers[i].center, 0.0f);
        float r_m = (float)app->map.covers[i].radius_mm / METER_MM;
        DrawCylinder(fc, r_m, r_m, 0.12f, 24, (Color){ 65, 110, 55, 180 });
        for (int t = 0; t < 14; t++) {
            float ang = (float)t * 0.45f;
            float dist = (r_m * 0.75f) * ((t % 3 + 1) / 3.0f);
            float tx = fc.x + cosf(ang) * dist;
            float tz = fc.z + sinf(ang) * dist;
            float tree_y = (float)map_get_elevation_mm(&app->map, (Vec2i){ (int32_t)(tx * METER_MM), (int32_t)(-tz * METER_MM) }) / METER_MM;
            DrawCylinder((Vector3){ tx, tree_y, tz }, 0.35f, 0.45f, 3.5f, 6, BROWN);
            DrawCylinder((Vector3){ tx, tree_y + 3.2f, tz }, 0.0f, 2.6f, 6.5f, 8, DARKGREEN);
        }
    }

    // Остовы подбитой техники
    for (uint8_t w = 0; w < app->wreck_count; w++) {
        WreckNet *wk = &app->wrecks[w];
        float we = (float)map_get_elevation_mm(&app->map, wk->pos) / METER_MM;
        draw_tank_3d(wk->pos, we, wk->hull_yaw, wk->hull_yaw, 0, 0, wk->vehicle_class, (Color){ 45, 45, 45, 255 }, true);
        Vector3 wp = world_to_3d(wk->pos, we + 2.2f);
        DrawSphere(wp, 1.8f, Fade(DARKGRAY, 0.55f));
    }

    // Союзники и обнаруженные враги (только визуальные и радио-контакты; акустика идет на мини-планшет)
    for (int i = 0; i < MAX_PLAYERS; i++) {
        TrackedContact *tc = &app->tracked[i];
        if (!tc->active || (now_ms - tc->last_seen_ms > 2000) || tc->source == CONTACT_AUDIO_PING) continue;
        float te = (float)map_get_elevation_mm(&app->map, tc->pos) / METER_MM;
        Color tcol = (tc->team_id == app->my_team) ? BLUE : ((tc->source == CONTACT_DIRECT_VISION) ? MAROON : ORANGE);
        draw_tank_3d(tc->pos, te, tc->hull_yaw, tc->turret_yaw, 0, 0, tc->vehicle_class, tcol, false);
    }

    // Свой танк (не рисуем в режиме прицела наводчика, чтобы ствол не перекрывал обзор)
    if (app->cam_3d_mode != CAM_3D_GUNNER_SIGHT) {
            draw_tank_3d(app->pos, my_elev_m, app->hull_yaw, app->turret_yaw, app->hull_pitch,
            app->gun_pitch, app->vehicle_class, DARKGREEN, app->is_destroyed);
    }

    // Объемные облака дыма
    for (uint8_t s = 0; s < app->smoke_count; s++) {
        SmokeCloudNet *sc = &app->smokes[s];
        Vector3 sp = world_to_3d(sc->pos, 3.5f);
        float r_m = (float)sc->radius_mm / METER_MM;
        unsigned char alpha = (unsigned char)((sc->density_pct * 200) / 100);
        DrawSphere(sp, r_m, (Color){ 220, 225, 230, alpha });
    }

    // Летящие 3D-трассеры снарядов и пулеметных очередей
    for (uint8_t tr = 0; tr < app->tracer_count; tr++) {
        TracerNet *tn = &app->tracers[tr];
        Vector3 tp = world_to_3d(tn->pos, (float)tn->z_mm / (float)METER_MM);
        Color tcol = (tn->shell_type == SHELL_MG) ? YELLOW :
                     ((tn->shell_type == SHELL_SMOKE) ? LIGHTGRAY : ORANGE);
        float r_tr = (tn->shell_type == SHELL_MG) ? 0.14f : 0.32f;
        DrawSphere(tp, r_tr, tcol);
    }

    if (app->has_impact_fx && (now_ms - app->last_impact_ms < 600)) {
        Vector3 fx = world_to_3d(app->last_impact_pos, 2.0f);
        DrawSphere(fx, 3.2f, Fade(ORANGE, 0.85f));
    }

    EndMode3D();

    // 1. Оптические маски камер (Прицел наводчика F3 или Триплекс командира F2)
    if (app->cam_3d_mode == CAM_3D_GUNNER_SIGHT) {
        bool has_therm = false;
        for (int i = 0; i < MAX_EQUIPPED_MODS; i++) if (app->equipped_mods[i] == 4) has_therm = true;
        if (has_therm && app->thermal_active && !(app->warn_flags & 2)) {
            DrawRectangle(0, 0, SCREEN_W, SCREEN_H, (Color){ 20, 180, 140, 45 });
        }
        int cx = SCREEN_W / 2, cy = SCREEN_H / 2;
        DrawLine(cx - 260, cy, cx + 260, cy, GREEN);
        DrawLine(cx, cy - 180, cx, cy + 220, GREEN);
        DrawText("400m",  cx + 12, cy + 35, 13, GREEN);
        DrawText("800m",  cx + 12, cy + 85, 13, GREEN);
        DrawText("1200m", cx + 12, cy + 145, 13, GREEN);
        float elev_deg = ((float)(app->gun_pitch + app->hull_pitch) / (float)ANGLE_FULL) * 360.0f;
        DrawText(TextFormat("GUNNER OPTIC [4x] | Elev: %+.1f deg (UP/DOWN or Wheel)", elev_deg),
                 cx - 175, 24, 15, GREEN);
    } else if (app->cam_3d_mode == CAM_3D_COMMANDER) {
        DrawText(app->commander_exposed ? "COMMANDER: BINOCULARS (HATCH OPEN - WIDE FOV)"
                                        : "COMMANDER: PERISCOPE (HATCH CLOSED)",
                 SCREEN_W / 2 - 190, 24, 16, GOLD);
    }

    // 2. Полупрозрачный тактический мини-планшет в правом верхнем углу
    int mm_size = 220;
    int mm_x = SCREEN_W - mm_size - 15;
    int mm_y = 15;
    float mm_scale = (float)mm_size / ((float)(app->map.half_width_mm * 2) / METER_MM);
    Vector2 mm_c = { mm_x + mm_size * 0.5f, mm_y + mm_size * 0.5f };

    if (app->has_tactical_tex) {
        DrawTexturePro(app->tactical_tex,
            (Rectangle){ 0, 0, (float)app->tactical_tex.width, (float)app->tactical_tex.height },
            (Rectangle){ (float)mm_x, (float)mm_y, (float)mm_size, (float)mm_size },
            (Vector2){ 0, 0 }, 0.0f, Fade(WHITE, 0.82f));
    } else {
        DrawRectangle(mm_x, mm_y, mm_size, mm_size, Fade((Color){ 24, 28, 30, 255 }, 0.72f));
    }
    DrawRectangleLines(mm_x, mm_y, mm_size, mm_size, Fade(RAYWHITE, 0.7f));

    for (int i = 0; i < MAX_PLAYERS; i++) {
        TrackedContact *tc = &app->tracked[i];
        if (!tc->active || (now_ms - tc->last_seen_ms > 2000)) continue;
        float px = mm_c.x + ((float)tc->pos.x / METER_MM) * mm_scale;
        float py = mm_c.y - ((float)tc->pos.y / METER_MM) * mm_scale;
        Color cc = (tc->source == CONTACT_AUDIO_PING) ? ORANGE : ((tc->team_id == app->my_team) ? SKYBLUE : RED);
        DrawCircle((int)px, (int)py, (tc->source == CONTACT_AUDIO_PING) ? 4.5f : 3.5f, cc);
    }

    float my_mx = mm_c.x + ((float)app->pos.x / METER_MM) * mm_scale;
    float my_my = mm_c.y - ((float)app->pos.y / METER_MM) * mm_scale;
    DrawCircle((int)my_mx, (int)my_my, 4.0f, GREEN);
    DrawLine((int)my_mx, (int)my_my,
             (int)(my_mx + cosf(tur_rad) * 16.0f), (int)(my_my - sinf(tur_rad) * 16.0f), YELLOW);
    DrawText("[TAB] 2D Map | [F1-F3] Cam", mm_x + 12, mm_y + mm_size + 6, 12, RAYWHITE);

    // 3. Компактная панель телеметрии в левом нижнем углу
    int hud_w = 450, hud_h = 155;
    int hud_x = 15, hud_y = SCREEN_H - hud_h - 15;
    DrawRectangle(hud_x, hud_y, hud_w, hud_h, Fade(BLACK, 0.72f));
    DrawRectangleLines(hud_x, hud_y, hud_w, hud_h, Fade(GRAY, 0.6f));

    const char *sh_name = (app->selected_shell == SHELL_HE) ? "HE" :
                          ((app->selected_shell == SHELL_SMOKE) ? "SMK" : "AP");

    DrawText(TextFormat("%s:%u%% | %s:%u/%uL | %s:%d km/h | %s:%u%%",
             app->cfg.str_hull, app->condition_pct,
             app->cfg.str_fuel, app->fuel_ml / 1000, app->max_fuel_l,
             app->cfg.str_speed, (app->speed_mm_s * 36) / 10000,
             app->cfg.str_battery, (uint32_t)app->battery_charge_pct),
             hud_x + 12, hud_y + 12, 13, app->is_destroyed ? RED : RAYWHITE);

    DrawText(TextFormat("%s: C:%u%% G:%u%% L:%u%% D:%u%% | %s:%u (+%u)",
             app->cfg.str_crew,
             app->crew.posts[POST_COMMANDER].efficiency, app->crew.posts[POST_GUNNER].efficiency,
             app->crew.posts[POST_LOADER].efficiency, app->crew.posts[POST_DRIVER].efficiency,
             app->cfg.str_bank, app->bank_score, app->session_score),
             hud_x + 12, hud_y + 36, 13, SKYBLUE);

    DrawText(TextFormat("Shell:%s (AP:%u HE:%u SMK:%u) | MG:%u | Grn:%u",
             sh_name, app->ammo_ap, app->ammo_he, app->ammo_smoke, app->ammo_mg, app->smoke_grenades),
             hud_x + 12, hud_y + 60, 13, YELLOW);

    if (app->combat_status_msg[0] != '\0') {
        DrawText(app->combat_status_msg, hud_x + 12, hud_y + 86, 13, GOLD);
    }

    DrawText("F1:3rd | F2:Cmd | F3:Gunner | TAB:2D | E:Hatch | T:Therm | Y:Base",
             hud_x + 12, hud_y + 114, 11, GREEN);

    EndDrawing();
}
