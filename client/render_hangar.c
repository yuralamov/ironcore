/**
 * @file render_hangar.c
 * @brief Экран Ангара и штаба: покупка стартовой техники, модулей, настройка раскладки БК и выезд в бой.
 */

#include <stdio.h>
#include <string.h>
#include <raylib.h>
#include "client_state.h"
#include "asset_store.h"

void render_hangar_screen(ClientApp *app) {
    if (IsKeyPressed(KEY_F1)) net_send_hangar_action(app, HANGAR_ACT_BUY_CHASSIS, 1);
    if (IsKeyPressed(KEY_F2)) net_send_hangar_action(app, HANGAR_ACT_BUY_CHASSIS, 2);
    if (IsKeyPressed(KEY_F3)) net_send_hangar_action(app, HANGAR_ACT_BUY_CHASSIS, 3);
    if (IsKeyPressed(KEY_F4)) net_send_hangar_action(app, HANGAR_ACT_BUY_CHASSIS, 4);
    if (IsKeyPressed(KEY_F5)) net_send_hangar_action(app, HANGAR_ACT_BUY_CHASSIS, 5);

    if (IsKeyPressed(KEY_ONE))   net_send_hangar_action(app, HANGAR_ACT_BUY_MODULE, 1);
    if (IsKeyPressed(KEY_TWO))   net_send_hangar_action(app, HANGAR_ACT_BUY_MODULE, 2);
    if (IsKeyPressed(KEY_THREE)) net_send_hangar_action(app, HANGAR_ACT_BUY_MODULE, 3);
    if (IsKeyPressed(KEY_FOUR))  net_send_hangar_action(app, HANGAR_ACT_BUY_MODULE, 4);
    if (IsKeyPressed(KEY_FIVE))  net_send_hangar_action(app, HANGAR_ACT_BUY_MODULE, 5);
    if (IsKeyPressed(KEY_SIX))   net_send_hangar_action(app, HANGAR_ACT_BUY_MODULE, 6);
    if (IsKeyPressed(KEY_SEVEN)) net_send_hangar_action(app, HANGAR_ACT_BUY_MODULE, 7);
    if (IsKeyPressed(KEY_EIGHT)) net_send_hangar_action(app, HANGAR_ACT_BUY_MODULE, 8);
    if (IsKeyPressed(KEY_NINE))  net_send_hangar_action(app, HANGAR_ACT_BUY_MODULE, 9);

    bool shift_down = (IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT));
    if (IsKeyPressed(KEY_Z)) net_send_hangar_action(app, HANGAR_ACT_TUNE_AMMO, shift_down ? 4 : 1);
    if (IsKeyPressed(KEY_N)) net_send_hangar_action(app, HANGAR_ACT_TUNE_AMMO, shift_down ? 5 : 2);
    if (IsKeyPressed(KEY_M)) net_send_hangar_action(app, HANGAR_ACT_TUNE_AMMO, shift_down ? 6 : 3);

    if (IsKeyPressed(KEY_Q)) net_send_hangar_action(app, HANGAR_ACT_UNEQUIP_SLOT, 0);
    if (IsKeyPressed(KEY_W)) net_send_hangar_action(app, HANGAR_ACT_UNEQUIP_SLOT, 1);
    if (IsKeyPressed(KEY_E)) net_send_hangar_action(app, HANGAR_ACT_UNEQUIP_SLOT, 2);
    if (IsKeyPressed(KEY_R)) net_send_hangar_action(app, HANGAR_ACT_UNEQUIP_SLOT, 3);
    if (IsKeyPressed(KEY_T)) net_send_hangar_action(app, HANGAR_ACT_UNEQUIP_SLOT, 4);
    if (IsKeyPressed(KEY_Y)) net_send_hangar_action(app, HANGAR_ACT_UNEQUIP_SLOT, 5);

    if (IsKeyPressed(KEY_ENTER)) {
        net_send_hangar_action(app, HANGAR_ACT_ENTER_BATTLE, 0);
    }

    int cur_sc_idx = 0;
    if (app->scenario_count > 0) {
        for (uint8_t i = 0; i < app->scenario_count; i++) {
            if (strcmp(app->selected_scenario_id, app->scenario_ids[i]) == 0) {
                cur_sc_idx = (int)i;
                break;
            }
        }
        if (app->scenario_count > 1 &&
            (IsKeyPressed(KEY_RIGHT_BRACKET) || IsKeyPressed(KEY_LEFT_BRACKET))) {
            int step = IsKeyPressed(KEY_RIGHT_BRACKET) ? 1 : -1;
            cur_sc_idx = (cur_sc_idx + step + app->scenario_count) % app->scenario_count;
            snprintf(app->selected_scenario_id, sizeof(app->selected_scenario_id),
                     "%s", app->scenario_ids[cur_sc_idx]);
            asset_mkdir_parents("./client/var/last_scenario.txt");
            FILE *sf = fopen("./client/var/last_scenario.txt", "w");
            if (sf) {
                fprintf(sf, "%s\n", app->selected_scenario_id);
                fclose(sf);
            }
        }
    }
    BeginDrawing();
    ClearBackground((Color){ 28, 32, 36, 255 });

    DrawRectangle(20, 20, SCREEN_W - 40, 70, (Color){ 42, 48, 54, 255 });
    DrawRectangleLines(20, 20, SCREEN_W - 40, 70, GOLD);
    DrawText(TextFormat("%s | COMMANDER: %s", app->cfg.str_hangar_title, app->callsign), 40, 35, 24, GOLD);
    DrawText(TextFormat("%s: %u pts | CREW XP: %u", app->cfg.str_bank, app->bank_score, app->crew_xp), 40, 65, 16, GREEN);

    // Левая колонка: текущая машина, состояние, раскладка БК и слоты модулей
    DrawRectangle(20, 110, 560, 510, (Color){ 36, 40, 46, 255 });
    DrawRectangleLines(20, 110, 560, 510, GRAY);

    const char *ch_name = "NONE (SELECT & BUY VEHICLE [F1-F5])";
    if (app->active_chassis_id == 1) ch_name = "T-34-76 (1941)";
    else if (app->active_chassis_id == 2) ch_name = "T-34-85 (1944)";
    else if (app->active_chassis_id == 3) ch_name = "PzKpfw VI Tiger";
    else if (app->active_chassis_id == 4) ch_name = "BA-64 Recon (Wheeled)";
    else if (app->active_chassis_id == 5) ch_name = "SU-85 SPG";

    DrawText(TextFormat("ACTIVE VEHICLE: %s", ch_name), 40, 130, 18,
             (app->active_chassis_id == 0) ? ORANGE : SKYBLUE);
    DrawText(TextFormat("Hull Condition: %u%% (Min 20%%) | Crew Med: %u%%",
             app->condition_pct, app->crew_med_status), 40, 162, 15,
             (app->condition_pct < 20) ? RED : RAYWHITE);

    DrawText(TextFormat("Ammo Loadout: AP:%u | HE:%u | SMOKE:%u",
             app->ammo_ap, app->ammo_he, app->ammo_smoke), 40, 190, 15, YELLOW);
    DrawText("Tune: [Z/N/M] +AP/+HE/+SMK | [Shift+Z/N/M] -AP/-HE/-SMK", 40, 212, 13, LIGHTGRAY);

    DrawText("EQUIPPED MODULES (Unequip keys: Q, W, E, R, T, Y):", 40, 248, 15, GOLD);
    const char *mod_names[10] = {
        "Empty", "V-2 Boosted Engine", "Reinforced Torsion Bars",
        "Kontakt-1 ERA Kit", "Thermal Imager Gen2", "SatCom Terminal",
        "APU Generator", "OPVT Snorkel Kit", "Heavy Recovery Winch",
        "Smoke Grenade Launcher"
    };
    const char *slot_keys[6] = { "Q", "W", "E", "R", "T", "Y" };

    for (int i = 0; i < MAX_EQUIPPED_MODS; i++) {
        uint16_t mid = app->equipped_mods[i];
        const char *mname = (mid <= 9) ? mod_names[mid] : "Custom Module";
        DrawText(TextFormat("Slot %d [%s]: %s", i + 1, slot_keys[i], mname),
                 50, 280 + i * 32, 15, (mid == 0) ? DARKGRAY : RAYWHITE);
    }

    if (app->hangar_msg[0] != '\0') {
        DrawText(app->hangar_msg, 40, 505, 16, YELLOW);
    }

    // Правая колонка: покупка шасси и модулей
    DrawRectangle(600, 110, 580, 510, (Color){ 36, 40, 46, 255 });
    DrawRectangleLines(600, 110, 580, 510, GRAY);

    DrawText("PURCHASE CHASSIS (Replaces current vehicle):", 620, 130, 16, GOLD);
    DrawText("[F1] T-34-76 (1941)           - 1000 pts", 630, 156, 15, RAYWHITE);
    DrawText("[F2] T-34-85 (1944)           - 1800 pts", 630, 180, 15, RAYWHITE);
    DrawText("[F3] PzKpfw VI Tiger          - 3500 pts", 630, 204, 15, RAYWHITE);
    DrawText("[F4] BA-64 Recon (Wheeled)    - 600 pts",  630, 228, 15, RAYWHITE);
    DrawText("[F5] SU-85 SPG (Tank Destr.)  - 1650 pts", 630, 252, 15, RAYWHITE);

    DrawText("BUY & INSTALL MODULES (Keys 1 - 9):", 620, 286, 16, GOLD);
    DrawText("[1] V-2 Boosted Engine (+100 HP)          - 450 pts", 630, 312, 15, RAYWHITE);
    DrawText("[2] Reinforced Torsion Bars (+2500 kg)    - 400 pts", 630, 336, 15, RAYWHITE);
    DrawText("[3] Kontakt-1 ERA Kit (+120mm Armor)      - 900 pts", 630, 360, 15, RAYWHITE);
    DrawText("[4] Thermal Imager Gen2 (+450m, 450W)     - 1100 pts", 630, 384, 15, RAYWHITE);
    DrawText("[5] SatCom Terminal (+3500m, 600W)        - 1200 pts", 630, 408, 15, RAYWHITE);
    DrawText("[6] APU Generator (+1500W Power)          - 500 pts", 630, 432, 15, RAYWHITE);
    DrawText("[7] OPVT Snorkel Kit (Deep Water)         - 350 pts", 630, 456, 15, RAYWHITE);
    DrawText("[8] Heavy Recovery Winch (Swamp/Tow)      - 600 pts", 630, 480, 15, RAYWHITE);
    DrawText("[9] Smoke Grenade Launcher (6x Wind Drift)  - 400 pts", 630, 504, 15, RAYWHITE);

    if (app->scenario_count > 0) {
        const char *sc_label = (app->scenario_count > 1)
            ? TextFormat("SCENARIO: %s  ([ / ] switch)", app->scenario_names[cur_sc_idx])
            : TextFormat("SCENARIO: %s", app->scenario_names[cur_sc_idx]);
        DrawText(sc_label, SCREEN_W / 2 - 245, 632, 16, RAYWHITE);
    }

    const char *btn_text = app->cfg.str_deploy_btn;
    Color btn_col = DARKGREEN;

    if (!app->connected) {
        btn_col = MAROON;
        btn_text = "OFFLINE: NO SERVER CONNECTION";
    } else if (app->active_chassis_id == 0) {
        btn_col = MAROON;
        btn_text = "SELECT & BUY A VEHICLE FIRST [F1-F5]";
    } else if (app->condition_pct < 20) {
        btn_col = MAROON;
        uint32_t need_pct = 20 - app->condition_pct;
        uint32_t sec_left = need_pct * 3;
        btn_text = TextFormat("CRITICAL DAMAGE (%u%%): WAIT ~%u SEC FOR REPAIR", app->condition_pct, sec_left);
    }

    DrawRectangle(SCREEN_W / 2 - 250, 660, 500, 50, btn_col);
    DrawRectangleLines(SCREEN_W / 2 - 250, 660, 500, 50, RAYWHITE);
    DrawText(btn_text, SCREEN_W / 2 - 220, 675, 16, RAYWHITE);

    EndDrawing();
}
