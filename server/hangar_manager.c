#include <stdio.h>
#include <string.h>
#include "server_state.h"
#include "logger.h"

#define MIN_BATTLE_CONDITION_PCT 20

void hangar_send_sync(ServerPlayer *p, const char *msg) {
    if (!p || !p->is_connected || !p->peer) return;

    PacketHangarSync pkt = {0};
    pkt.type = PACKET_HANGAR_SYNC;
    snprintf(pkt.callsign, sizeof(pkt.callsign), "%s", p->db_profile.callsign);
    pkt.bank_score = p->db_profile.score_balance;
    pkt.crew_xp = p->db_profile.crew_xp;
    pkt.active_chassis_id = p->db_profile.active_chassis_id;
    memcpy(pkt.equipped_mods, p->db_profile.equipped_mods, sizeof(pkt.equipped_mods));
    pkt.vehicle_condition = p->condition_pct;
    pkt.crew_med_status = p->db_profile.crew_med_status;
    pkt.in_battle = p->in_battle;
    if (msg) {
        snprintf(pkt.status_msg, sizeof(pkt.status_msg), "%s", msg);
    }

    enet_peer_send(p->peer, 0, enet_packet_create(&pkt, sizeof(pkt), ENET_PACKET_FLAG_RELIABLE));
}

void hangar_handle_login(ServerWorld *world, ServerPlayer *p, const char *callsign) {
    if (!callsign || callsign[0] == '\0') return;

    // Если до этого был загружен дефолтный профиль — загружаем реальный позывной
    if (!db_load_or_create_player(callsign, &p->db_profile)) {
        hangar_send_sync(p, "DB Error loading profile!");
        return;
    }

    p->condition_pct = p->db_profile.vehicle_condition;
    p->in_battle = false;
    p->has_reported = false;

    // Пересобираем танк по сохраненному в БД шасси и модулям
    const ChassisSpec *ch = catalog_find_chassis(&world->catalog, p->db_profile.active_chassis_id);
    if (!ch) ch = catalog_find_chassis(&world->catalog, 1);
    if (ch) {
        p->tank_stats = catalog_assemble_vehicle(&world->catalog, ch->id, p->db_profile.equipped_mods, MAX_EQUIPPED_MODS);
        p->armor = p->tank_stats.final_armor;
        p->base_vision_mm = p->tank_stats.vision_range_mm;
        p->radio_range_mm = p->tank_stats.radio_range_mm;
        p->max_fuel_liters = ch->fuel_capacity_l;
        p->fuel_liters = ch->fuel_capacity_l;
    }

    printf("[HANGAR] Login '%s' (ID:%u) | Bank: %u pts | Chassis: %u | Cond: %u%%\n",
           p->db_profile.callsign, p->player_id, p->db_profile.score_balance,
           p->db_profile.active_chassis_id, p->condition_pct);

    hangar_send_sync(p, "Welcome to Hangar! Ready for orders.");
}

void hangar_handle_action(ServerWorld *world, ServerPlayer *p, uint8_t action, uint16_t param) {
    if (!p || !p->is_connected) return;

    if (action == HANGAR_ACT_BUY_CHASSIS) {
        if (p->in_battle) return;
        const ChassisSpec *ch = catalog_find_chassis(&world->catalog, param);
        if (!ch) {
            hangar_send_sync(p, "Unknown chassis ID.");
            return;
        }
        if (p->db_profile.score_balance < ch->base_cost) {
            hangar_send_sync(p, "Not enough score points for this chassis!");
            return;
        }
        // Покупка нового шасси (модули снимаются на склад / обнуляются при смене корпуса)
        p->db_profile.score_balance -= ch->base_cost;
        p->db_profile.active_chassis_id = ch->id;
        memset(p->db_profile.equipped_mods, 0, sizeof(p->db_profile.equipped_mods));
        p->condition_pct = 100;
        p->db_profile.vehicle_condition = 100;

        p->tank_stats = catalog_assemble_vehicle(&world->catalog, ch->id, p->db_profile.equipped_mods, MAX_EQUIPPED_MODS);
        p->armor = p->tank_stats.final_armor;
        p->base_vision_mm = p->tank_stats.vision_range_mm;
        p->radio_range_mm = p->tank_stats.radio_range_mm;
        p->max_fuel_liters = ch->fuel_capacity_l;
        p->fuel_liters = ch->fuel_capacity_l;

        db_save_player_progress(&p->db_profile);
        hangar_send_sync(p, "New chassis purchased and ready!");

    } else if (action == HANGAR_ACT_BUY_MODULE) {
        if (p->in_battle) return;
        const ModuleSpec *mod = catalog_find_module(&world->catalog, param);
        if (!mod) {
            hangar_send_sync(p, "Unknown module ID.");
            return;
        }
        if (p->db_profile.score_balance < mod->cost) {
            hangar_send_sync(p, "Not enough score points for module!");
            return;
        }
        int free_slot = -1;
        for (int i = 0; i < MAX_EQUIPPED_MODS; i++) {
            if (p->db_profile.equipped_mods[i] == 0) {
                free_slot = i;
                break;
            }
        }
        if (free_slot == -1) {
            hangar_send_sync(p, "All 6 module slots are full! Unequip first.");
            return;
        }

        p->db_profile.score_balance -= mod->cost;
        p->db_profile.equipped_mods[free_slot] = mod->id;

        p->tank_stats = catalog_assemble_vehicle(&world->catalog, p->db_profile.active_chassis_id,
                                                 p->db_profile.equipped_mods, MAX_EQUIPPED_MODS);
        p->armor = p->tank_stats.final_armor;
        p->base_vision_mm = p->tank_stats.vision_range_mm;
        p->radio_range_mm = p->tank_stats.radio_range_mm;

        db_save_player_progress(&p->db_profile);
        hangar_send_sync(p, "Module installed! Check weight & power.");

    } else if (action == HANGAR_ACT_UNEQUIP_SLOT) {
        if (p->in_battle || param >= MAX_EQUIPPED_MODS) return;
        uint16_t mod_id = p->db_profile.equipped_mods[param];
        if (mod_id == 0) {
            hangar_send_sync(p, "Slot is already empty.");
            return;
        }
        const ModuleSpec *mod = catalog_find_module(&world->catalog, mod_id);
        if (mod) {
            // Возвращаем 80% стоимости при демонтаже/сдаче на склад
            p->db_profile.score_balance += (mod->cost * 80) / 100;
        }
        p->db_profile.equipped_mods[param] = 0;

        p->tank_stats = catalog_assemble_vehicle(&world->catalog, p->db_profile.active_chassis_id,
                                                 p->db_profile.equipped_mods, MAX_EQUIPPED_MODS);
        p->armor = p->tank_stats.final_armor;
        p->base_vision_mm = p->tank_stats.vision_range_mm;
        p->radio_range_mm = p->tank_stats.radio_range_mm;

        db_save_player_progress(&p->db_profile);
        hangar_send_sync(p, "Module unequipped (80% value refunded).");

    } else if (action == HANGAR_ACT_ENTER_BATTLE) {
        if (p->condition_pct < MIN_BATTLE_CONDITION_PCT) {
            hangar_send_sync(p, "DENIED: Hull condition < 20%! Wait for repair.");
            return;
        }
        p->in_battle = true;
        p->has_reported = false;
        crew_init_healthy(&p->crew);
        
    } else if (action == HANGAR_ACT_ENTER_BATTLE) {
        if (p->condition_pct < MIN_BATTLE_CONDITION_PCT) {
            hangar_send_sync(p, "DENIED: Hull condition < 20%! Wait for repair.");
            return;
        }
        p->in_battle = true;
        p->has_reported = false;
        crew_init_healthy(&p->crew);

        // Заряжаем дымовой гранатомет и пополняем боекомплект в ангаре перед выездом
        p->smoke_grenades = p->tank_stats.smoke_grenade_cap;
        const ChassisSpec *ch = catalog_find_chassis(&world->catalog, p->db_profile.active_chassis_id);
        if (ch) {
            p->ammo_smoke = ch->ammo_capacity / 5;
            uint16_t combat_shells = ch->ammo_capacity - p->ammo_smoke;
            p->ammo_ap = combat_shells / 2;
            p->ammo_he = combat_shells - p->ammo_ap;
        }

        logger_log(LOG_INFO, "'%s' deployed into BATTLE! (Smoke grenades: %u)",
                   p->db_profile.callsign, p->smoke_grenades);
        hangar_send_sync(p, "Deployed to combat zone!");
        
        printf("[HANGAR] '%s' deployed into BATTLE!\n", p->db_profile.callsign);
        hangar_send_sync(p, "Deployed to combat zone!");

    } else if (action == HANGAR_ACT_RETURN_HANGAR) {
        if (!p->in_battle) return;
        p->in_battle = false;
        p->has_reported = false;
        p->db_profile.score_balance += p->session_score;
        p->db_profile.crew_xp += p->session_score / 2;
        p->session_score = 0;
        p->db_profile.vehicle_condition = p->condition_pct;
        db_save_player_progress(&p->db_profile);

        printf("[HANGAR] '%s' returned to HANGAR (Bank: %u, Cond: %u%%)\n",
               p->db_profile.callsign, p->db_profile.score_balance, p->condition_pct);
        hangar_send_sync(p, "Returned to Hangar. Progress saved.");
    }
}
