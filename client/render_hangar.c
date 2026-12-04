#include <raylib.h>
#include "client_state.h"

void render_hangar_screen(ClientApp *app) {
    // Обработка команд в Ангаре
    if (IsKeyPressed(KEY_ENTER)) {
        net_send_hangar_action(app, HANGAR_ACT_ENTER_BATTLE, 0);
    }

    // Покупка шасси: F1 = T-34-76 (1000), F2 = T-34-85 (1800), F3 = Tiger (3500)
    if (IsKeyPressed(KEY_F1)) net_send_hangar_action(app, HANGAR_ACT_BUY_CHASSIS, 1);
    if (IsKeyPressed(KEY_F2)) net_send_hangar_action(app, HANGAR_ACT_BUY_CHASSIS, 2);
    if (IsKeyPressed(KEY_F3)) net_send_hangar_action(app, HANGAR_ACT_BUY_CHASSIS, 3);
    if (IsKeyPressed(KEY_F4)) net_send_hangar_action(app, HANGAR_ACT_BUY_CHASSIS, 4);
    if (IsKeyPressed(KEY_F5)) net_send_hangar_action(app, HANGAR_ACT_BUY_CHASSIS, 5);
    
    // Покупка и установка модулей: клавиши 1..6
    if (IsKeyPressed(KEY_ONE))   net_send_hangar_action(app, HANGAR_ACT_BUY_MODULE, 1); // V-2 Boosted (450)
    if (IsKeyPressed(KEY_TWO))   net_send_hangar_action(app, HANGAR_ACT_BUY_MODULE, 2); // Torsion Bars (400)
    if (IsKeyPressed(KEY_THREE)) net_send_hangar_action(app, HANGAR_ACT_BUY_MODULE, 3); // Kontakt-1 ERA (900)
    if (IsKeyPressed(KEY_FOUR))  net_send_hangar_action(app, HANGAR_ACT_BUY_MODULE, 4); // Thermal Gen2 (1100)
    if (IsKeyPressed(KEY_FIVE))  net_send_hangar_action(app, HANGAR_ACT_BUY_MODULE, 5); // SatCom (1200)
    if (IsKeyPressed(KEY_SIX))   net_send_hangar_action(app, HANGAR_ACT_BUY_MODULE, 6); // APU Generator (500)
    if (IsKeyPressed(KEY_SEVEN)) net_send_hangar_action(app, HANGAR_ACT_BUY_MODULE, 7); // OPVT Snorkel (350)
    if (IsKeyPressed(KEY_EIGHT)) net_send_hangar_action(app, HANGAR_ACT_BUY_MODULE, 8); // Heavy Winch (600)
    if (IsKeyPressed(KEY_NINE)) net_send_hangar_action(app, HANGAR_ACT_BUY_MODULE, 9); // Smoke Grenade Launcher (400)

    // Демонтаж модулей со слотов (80% возврат): клавиши Q, W, E, R, T, Y
    if (IsKeyPressed(KEY_Q)) net_send_hangar_action(app, HANGAR_ACT_UNEQUIP_SLOT, 0);
    if (IsKeyPressed(KEY_W)) net_send_hangar_action(app, HANGAR_ACT_UNEQUIP_SLOT, 1);
    if (IsKeyPressed(KEY_E)) net_send_hangar_action(app, HANGAR_ACT_UNEQUIP_SLOT, 2);
    if (IsKeyPressed(KEY_R)) net_send_hangar_action(app, HANGAR_ACT_UNEQUIP_SLOT, 3);
    if (IsKeyPressed(KEY_T)) net_send_hangar_action(app, HANGAR_ACT_UNEQUIP_SLOT, 4);
    if (IsKeyPressed(KEY_Y)) net_send_hangar_action(app, HANGAR_ACT_UNEQUIP_SLOT, 5);

    // Отрисовка экрана Ангара
    BeginDrawing();
    ClearBackground((Color){ 28, 32, 36, 255 });

    // Шапка профиля
    DrawRectangle(20, 20, SCREEN_W - 40, 80, (Color){ 40, 46, 52, 255 });
    DrawText(TextFormat("IRONCORE HANGAR | COMMANDER: %s", app->callsign), 40, 35, 24, GOLD);
    DrawText(TextFormat("SCORE BANK: %u pts  |  CREW XP: %u  |  NET: %s",
             app->bank_score, app->crew_xp, app->connected ? "ONLINE" : "CONNECTING..."),
             40, 68, 18, RAYWHITE);

    // Левая колонка: Текущая машина и слоты
    DrawRectangle(20, 120, 560, 440, (Color){ 36, 40, 45, 255 });
    const char *ch_name = "Unknown";
    if (app->active_chassis_id == 1) ch_name = "T-34-76 (1941)";
    else if (app->active_chassis_id == 2) ch_name = "T-34-85 (1944)";
    else if (app->active_chassis_id == 3) ch_name = "PzKpfw VI Tiger";
    else if (app->active_chassis_id == 4) ch_name = "BA-64 Recon (Wheeled)";
    else if (app->active_chassis_id == 5) ch_name = "SU-85 SPG";

    DrawText(TextFormat("ACTIVE VEHICLE: %s", ch_name), 40, 140, 20, SKYBLUE);
    DrawText(TextFormat("Hull Condition: %u%% (Min 20%% to deploy) | Crew Med: %u%%",
             app->condition_pct, app->crew_med_status), 40, 172, 16,
             (app->condition_pct >= 20) ? GREEN : RED);
    DrawText(TextFormat("Max Speed: %d km/h | Vision: %u m | Radio: %u m | Value: %u pts",
             (app->max_speed_mm_s * 36) / 10000, app->vision_range_mm / 1000,
             app->radio_range_mm / 1000, app->vehicle_value), 40, 198, 15, LIGHTGRAY);

    if (app->warn_flags != 0) {
        DrawText(TextFormat("WARNING: %s %s",
                 (app->warn_flags & 1) ? "[SUSPENSION OVERWEIGHT]" : "",
                 (app->warn_flags & 2) ? "[GENERATOR LOW POWER]" : ""), 40, 224, 16, RED);
    }

    DrawText("INSTALLED MODULE SLOTS (Unequip 80% refund: Q, W, E, R, T, Y):", 40, 260, 15, ORANGE);
    const char *slot_keys[6] = { "Q", "W", "E", "R", "T", "Y" };
    const char *mod_names[10] = {
        "Empty", "V-2 Boosted Engine", "Reinforced Torsion Bars",
        "Kontakt-1 ERA Kit", "Thermal Imager Gen2", "SatCom Terminal",
        "APU Generator", "OPVT Snorkel Kit", "Heavy Recovery Winch",
        "Smoke Grenade Launcher"
    };

    for (int i = 0; i < MAX_EQUIPPED_MODS; i++) {
        uint16_t mid = app->equipped_mods[i];
        const char *mname = (mid <= 8) ? mod_names[mid] : "Custom Module";
        DrawText(TextFormat("[%s] Slot %d: %s", slot_keys[i], i + 1, mname),
                 50, 290 + i * 28, 16, (mid > 0) ? RAYWHITE : GRAY);
    }

    // Правая колонка: Каталог закупок
    DrawText("PURCHASE CHASSIS (Replaces current vehicle):", 620, 140, 16, GOLD);
    DrawText("[F1] T-34-76 (1941)           - 1000 pts", 630, 166, 15, RAYWHITE);
    DrawText("[F2] T-34-85 (1944)           - 1800 pts", 630, 190, 15, RAYWHITE);
    DrawText("[F3] PzKpfw VI Tiger          - 3500 pts", 630, 214, 15, RAYWHITE);
    DrawText("[F4] BA-64 Recon (Wheeled)    - 600 pts",  630, 238, 15, RAYWHITE);
    DrawText("[F5] SU-85 SPG (Tank Destr.)  - 1650 pts", 630, 262, 15, RAYWHITE);

    DrawText("BUY & INSTALL MODULES (Keys 1 - 8):", 620, 296, 16, GOLD);
    DrawText("[1] V-2 Boosted Engine (+100 HP)          - 450 pts", 630, 322, 15, RAYWHITE);
    DrawText("[2] Reinforced Torsion Bars (+2500 kg)    - 400 pts", 630, 346, 15, RAYWHITE);
    DrawText("[3] Kontakt-1 ERA Kit (+120mm Armor)      - 900 pts", 630, 370, 15, RAYWHITE);
    DrawText("[4] Thermal Imager Gen2 (+450m, 450W)     - 1100 pts", 630, 394, 15, RAYWHITE);
    DrawText("[5] SatCom Terminal (+3500m, 600W)        - 1200 pts", 630, 418, 15, RAYWHITE);
    DrawText("[6] APU Generator (+1500W Power)          - 500 pts", 630, 442, 15, RAYWHITE);
    DrawText("[7] OPVT Snorkel Kit (Deep Water)         - 350 pts", 630, 466, 15, RAYWHITE);
    DrawText("[8] Heavy Recovery Winch (Swamp/Tow)      - 600 pts", 630, 490, 15, RAYWHITE);
    DrawText("[9] Smoke Grenade Launcher (6x Wind Drift)  - 400 pts", 630, 514, 15, RAYWHITE);

    // Нижняя панель статуса и кнопка выезда в бой
    DrawRectangle(20, 580, SCREEN_W - 40, 190, (Color){ 40, 46, 52, 255 });
    DrawText(TextFormat("STATUS: %s", (app->hangar_msg[0] != '\0') ? app->hangar_msg : "Ready"),
             40, 600, 18, YELLOW);

    DrawRectangle(SCREEN_W / 2 - 220, 650, 440, 70, (app->condition_pct >= 20) ? DARKGREEN : MAROON);
    DrawText("PRESS [ENTER] TO DEPLOY INTO BATTLE", SCREEN_W / 2 - 195, 675, 18, RAYWHITE);

    EndDrawing();
}
