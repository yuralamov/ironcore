/**
 * @file hangar_manager.c
 * @brief Управление Ангаром, покупкой стартовой техники, неполной раскладкой БК и тыловой базой.
 */

#include <stdio.h>
#include <string.h>
#include "server_state.h"
#include "logger.h"

#define MIN_BATTLE_CONDITION_PCT 20

static void init_default_ammo_cfg(ServerPlayer *p, uint16_t total_cap) {
    p->cfg_ammo_smoke = total_cap / 5;
    uint16_t combat = total_cap - p->cfg_ammo_smoke;
    p->cfg_ammo_ap = combat / 2;
    p->cfg_ammo_he = combat - p->cfg_ammo_ap;
}

void hangar_send_sync(ServerPlayer *p, const char *msg) {
    if (!p->is_connected || !p->peer) return;

    PacketHangarSync pkt = {
        .type = PACKET_HANGAR_SYNC,
        .bank_score = p->db_profile.score_balance,
        .crew_xp = p->db_profile.crew_xp,
        .active_chassis_id = p->db_profile.active_chassis_id,
        .vehicle_condition = p->condition_pct,
        .crew_med_status = p->db_profile.crew_med_status,
        .in_battle = p->in_battle,
        .ammo_ap = p->ammo_ap,
        .ammo_he = p->ammo_he,
        .ammo_smoke = p->ammo_smoke,
        .ammo_mg = p->ammo_mg,
        .smoke_grenades = p->smoke_grenades
    };
    snprintf(pkt.callsign, sizeof(pkt.callsign), "%s", p->db_profile.callsign);
    memcpy(pkt.equipped_mods, p->db_profile.equipped_mods, sizeof(pkt.equipped_mods));
    snprintf(pkt.status_msg, sizeof(pkt.status_msg), "%s", msg ? msg : "");

    enet_peer_send(p->peer, 0, enet_packet_create(&pkt, sizeof(pkt), ENET_PACKET_FLAG_RELIABLE));
}

void hangar_handle_login(ServerWorld *world, ServerPlayer *p, const char *callsign) {
    if (!callsign || callsign[0] == '\0') return;
    db_load_or_create_player(callsign, &p->db_profile);
    p->condition_pct = p->db_profile.vehicle_condition;
    p->in_battle = false;
    p->has_reported = false;

    const ChassisSpec *ch = catalog_find_chassis(&world->catalog, p->db_profile.active_chassis_id);
    if (ch) {
        init_default_ammo_cfg(p, ch->ammo_capacity);
        apply_vehicle_config(world, p, p->db_profile.active_chassis_id,
                             p->db_profile.equipped_mods, MAX_EQUIPPED_MODS);
        hangar_send_sync(p, "Welcome back to Hangar!");
    } else {
        hangar_send_sync(p, "NEW RECRUIT: Choose and buy your first vehicle [F1-F5]!");
    }
}

void hangar_handle_action(ServerWorld *world, ServerPlayer *p, uint8_t action, uint16_t param) {
    if (!p->is_connected) return;

    if (action == HANGAR_ACT_BUY_CHASSIS) {
        if (p->in_battle) return;
        const ChassisSpec *ch = catalog_find_chassis(&world->catalog, param);
        if (!ch) { hangar_send_sync(p, "Unknown chassis ID."); return; }
        if (p->db_profile.active_chassis_id == param) { hangar_send_sync(p, "This chassis is already active."); return; }
        if (p->db_profile.score_balance < ch->base_cost) { hangar_send_sync(p, "Not enough points to purchase chassis!"); return; }

        p->db_profile.score_balance -= ch->base_cost;
        p->db_profile.active_chassis_id = param;
        memset(p->db_profile.equipped_mods, 0, sizeof(p->db_profile.equipped_mods));
        p->condition_pct = 100;
        p->db_profile.vehicle_condition = 100;
        init_default_ammo_cfg(p, ch->ammo_capacity);

        apply_vehicle_config(world, p, param, p->db_profile.equipped_mods, MAX_EQUIPPED_MODS);
        db_save_player_progress(&p->db_profile);
        hangar_send_sync(p, "New chassis purchased and ready!");

    } else if (action == HANGAR_ACT_BUY_MODULE) {
        if (p->in_battle || p->db_profile.active_chassis_id == 0) { hangar_send_sync(p, "Buy a vehicle chassis first [F1-F5]!"); return; }
        const ModuleSpec *m = catalog_find_module(&world->catalog, param);
        if (!m) { hangar_send_sync(p, "Unknown module ID."); return; }
        if (p->db_profile.score_balance < m->cost) { hangar_send_sync(p, "Not enough points for this module!"); return; }

        int free_slot = -1;
        for (int i = 0; i < MAX_EQUIPPED_MODS; i++) {
            if (p->db_profile.equipped_mods[i] == 0) { free_slot = i; break; }
        }
        if (free_slot == -1) { hangar_send_sync(p, "All 6 module slots are full!"); return; }

        p->db_profile.score_balance -= m->cost;
        p->db_profile.equipped_mods[free_slot] = param;
        apply_vehicle_config(world, p, p->db_profile.active_chassis_id,
                             p->db_profile.equipped_mods, MAX_EQUIPPED_MODS);
        db_save_player_progress(&p->db_profile);
        hangar_send_sync(p, "Module installed!");

    } else if (action == HANGAR_ACT_UNEQUIP_SLOT) {
        if (p->in_battle || param >= MAX_EQUIPPED_MODS) return;
        uint16_t mod_id = p->db_profile.equipped_mods[param];
        if (mod_id == 0) return;

        const ModuleSpec *m = catalog_find_module(&world->catalog, mod_id);
        if (m) p->db_profile.score_balance += (m->cost * 80) / 100;
        p->db_profile.equipped_mods[param] = 0;

        apply_vehicle_config(world, p, p->db_profile.active_chassis_id,
                             p->db_profile.equipped_mods, MAX_EQUIPPED_MODS);
        db_save_player_progress(&p->db_profile);
        hangar_send_sync(p, "Module unequipped (80% value refunded).");

    } else if (action == HANGAR_ACT_TUNE_AMMO) {
        if (p->in_battle || p->db_profile.active_chassis_id == 0) return;
        const ChassisSpec *ch = catalog_find_chassis(&world->catalog, p->db_profile.active_chassis_id);
        if (!ch || ch->ammo_capacity == 0) return;

        uint32_t cur_total = p->cfg_ammo_ap + p->cfg_ammo_he + p->cfg_ammo_smoke;
        if (param == 1 && cur_total + 5 <= ch->ammo_capacity) p->cfg_ammo_ap += 5;
        else if (param == 2 && cur_total + 5 <= ch->ammo_capacity) p->cfg_ammo_he += 5;
        else if (param == 3 && cur_total + 3 <= ch->ammo_capacity) p->cfg_ammo_smoke += 3;
        else if (param == 4 && p->cfg_ammo_ap >= 5) p->cfg_ammo_ap -= 5;
        else if (param == 5 && p->cfg_ammo_he >= 5) p->cfg_ammo_he -= 5;
        else if (param == 6 && p->cfg_ammo_smoke >= 3) p->cfg_ammo_smoke -= 3;

        p->ammo_ap = p->cfg_ammo_ap;
        p->ammo_he = p->cfg_ammo_he;
        p->ammo_smoke = p->cfg_ammo_smoke;
        hangar_send_sync(p, "Ammo rack updated (fewer shells = lower detonation risk)!");

    } else if (action == HANGAR_ACT_ENTER_BATTLE) {
        if (p->db_profile.active_chassis_id == 0) { hangar_send_sync(p, "DENIED: Select and buy a vehicle first [F1-F5]!"); return; }
        if (p->condition_pct < MIN_BATTLE_CONDITION_PCT) { hangar_send_sync(p, "DENIED: Hull condition < 20%! Wait for repair."); return; }
        p->in_battle = true;
        p->has_reported = false;
        p->is_bogged_down = false;
        p->pos = map_pick_base_spawn(&world->world_map, p->team_id, &world->battle_seed);
        p->hull_yaw = (p->team_id == TEAM_ALPHA) ? world->world_map.spawn_alpha_yaw : world->world_map.spawn_bravo_yaw;
        p->turret_yaw = p->hull_yaw;
        crew_init_healthy(&p->crew);

        p->ammo_ap = p->cfg_ammo_ap;
        p->ammo_he = p->cfg_ammo_he;
        p->ammo_smoke = p->cfg_ammo_smoke;
        p->ammo_mg = 600;
        p->smoke_grenades = p->tank_stats.smoke_grenade_cap;

        logger_log(LOG_INFO, "'%s' deployed into BATTLE at Base (%d m, %d m)!",
                   p->db_profile.callsign, p->pos.x / METER_MM, p->pos.y / METER_MM);
        hangar_send_sync(p, "Deployed to rear base!");

        PacketPositionCorrection spawn_pkt = {
            .type = PACKET_POSITION_CORRECTION,
            .valid_pos = p->pos,
            .status_flags = 0
        };
        enet_peer_send(p->peer, 0, enet_packet_create(&spawn_pkt, sizeof(spawn_pkt), ENET_PACKET_FLAG_RELIABLE));

    } else if (action == HANGAR_ACT_RETURN_HANGAR) {
        if (!p->in_battle) return;
        bool on_base = map_is_in_friendly_base(&world->world_map, p->team_id, p->pos);
        uint32_t earned = p->session_score;
        if (!on_base && earned > 0) earned = (earned * 75) / 100;

        p->in_battle = false;
        p->has_reported = false;
        p->db_profile.score_balance += earned;
        p->db_profile.crew_xp += earned / 2;
        p->db_profile.vehicle_condition = p->condition_pct;
        p->session_score = 0;
        db_save_player_progress(&p->db_profile);

        hangar_send_sync(p, on_base ? "Returned safely to friendly base (100% reward)!"
                                    : "Field evacuation (-25% penalty). Returned to Hangar.");
    }
}

void hangar_handle_base_resupply(ServerWorld *world, ServerPlayer *p) {
    if (!p->is_connected || !p->in_battle || p->crew.posts[POST_COMMANDER].health == 0) return;
    if (p->speed_mm_s > 150 || p->speed_mm_s < -150) return;

    if (!map_is_in_friendly_base(&world->world_map, p->team_id, p->pos)) {
        hangar_send_sync(p, "Drive into your team's rear BASE zone to resupply!");
        return;
    }

    p->condition_pct = 100;
    crew_init_healthy(&p->crew);
    p->ammo_ap = p->cfg_ammo_ap;
    p->ammo_he = p->cfg_ammo_he;
    p->ammo_smoke = p->cfg_ammo_smoke;
    p->ammo_mg = 600;
    p->smoke_grenades = p->tank_stats.smoke_grenade_cap;
    p->fuel_liters = p->max_fuel_liters;

    logger_log(LOG_INFO, "P%u (%s) resupplied and repaired at friendly rear base!",
               p->player_id, p->db_profile.callsign);
    hangar_send_sync(p, "BASE RESUPPLY: Full Ammo, Fuel & Hull Repaired!");
}
