/**
 * @file movement_validator.c
 * @brief Серверный валидатор перемещения: античит скорости/коллизий, проверка ОПВТ в глубокой воде и лебедка.
 */

#include <stdio.h>
#include <string.h>
#include "server_state.h"
#include "logger.h"
#include "../common/physics_collision.h"

static void send_pos_correction(ServerPlayer *p, const char *reason) {
    if (!p->peer) return;
    PacketPositionCorrection pkt = {
        .type = PACKET_POSITION_CORRECTION,
        .valid_pos = p->pos,
        .status_flags = p->state_flags
    };
    snprintf(pkt.reason, sizeof(pkt.reason), "%s", reason);
    enet_peer_send(p->peer, 0, enet_packet_create(&pkt, sizeof(pkt), ENET_PACKET_FLAG_RELIABLE));
}

void movement_validate_report(ServerWorld *world, ServerPlayer *p, const PacketStateReport *rep, uint32_t now_ms) {
    if (!p->is_connected || !p->in_battle || p->crew.posts[POST_COMMANDER].health == 0) return;

    if (!p->has_reported) {
        if (!map_check_collision(&world->world_map, rep->pos, TANK_RADIUS_MM)) {
            p->pos = rep->pos;
            p->hull_yaw = angle_norm(rep->hull_yaw);
            p->turret_yaw = angle_norm(rep->turret_yaw);
            p->speed_mm_s = rep->speed_mm_s;
            p->state_flags = rep->state_flags;
            p->fuel_liters = rep->fuel_liters;
            p->has_reported = true;
            p->last_report_ms = now_ms;
        }
        return;
    }

    uint32_t dt_ms = now_ms - p->last_report_ms;
    if (dt_ms == 0) dt_ms = 1;
    if (dt_ms > 2000) dt_ms = 2000;
    p->last_report_ms = now_ms;

    if (p->is_bogged_down) {
        if (vec2i_dist_sq(p->pos, rep->pos) > (uint64_t)1000 * 1000) {
            send_pos_correction(p, "STUCK IN SWAMP! Use Winch [G] or Ally [F]");
        }
        p->hull_yaw = angle_norm(rep->hull_yaw);
        p->turret_yaw = angle_norm(rep->turret_yaw);
        p->speed_mm_s = 0;
        p->state_flags = rep->state_flags | STATE_FLAG_BOGGED_DOWN;
        return;
    }

    uint32_t dist_moved_mm = vec2i_dist(p->pos, rep->pos);
    uint64_t max_allowed_mm = (((uint64_t)p->tank_stats.max_speed_mm_s * 125) / 100) * dt_ms / 1000 + 2500;

    if (dist_moved_mm > max_allowed_mm) {
        logger_log(LOG_ANTICHEAT, "Speedhack/Teleport P%u (%s): moved %u mm in %u ms (max %llu mm)",
                   p->player_id, p->db_profile.callsign, dist_moved_mm, dt_ms, (unsigned long long)max_allowed_mm);
        send_pos_correction(p, "ANTICHEAT: Speed/Position mismatch");
        return;
    }

    if (map_check_collision(&world->world_map, rep->pos, TANK_RADIUS_MM)) {
        logger_log(LOG_ANTICHEAT, "Wall-clip attempt P%u (%s) at (%d, %d)",
                   p->player_id, p->db_profile.callsign, rep->pos.x / METER_MM, rep->pos.y / METER_MM);
        send_pos_correction(p, "COLLISION: Solid obstacle");
        return;
    }

    p->pos = rep->pos;
    p->hull_yaw = angle_norm(rep->hull_yaw);
    p->turret_yaw = angle_norm(rep->turret_yaw);
    p->speed_mm_s = rep->speed_mm_s;
    p->state_flags = rep->state_flags;
    p->fuel_liters = rep->fuel_liters;

    SurfaceType surf = map_get_surface_at(&world->world_map, p->pos);

    if (surf == SURFACE_DEEP_WATER && !p->tank_stats.has_snorkel) {
        logger_log(LOG_COMBAT, "P%u (%s) DROWNED in deep water without OPVT snorkel!",
                   p->player_id, p->db_profile.callsign);
        combat_spawn_wreck(world, p->pos, p->hull_yaw, p->vehicle_class);
        p->condition_pct = 0;
        p->crew.posts[POST_COMMANDER].health = 0;
        p->speed_mm_s = 0;

        PacketCombatEvent ev = {
            .type = PACKET_COMBAT_EVENT,
            .shooter_id = p->player_id,
            .target_id = p->player_id,
            .outcome = HIT_NON_PENETRATION,
            .impact_pos = p->pos,
            .internal_damage = 100,
            .target_destroyed = true
        };
        if (p->peer) {
            enet_peer_send(p->peer, 0, enet_packet_create(&ev, sizeof(ev), ENET_PACKET_FLAG_RELIABLE));
        }
        return;
    }

    if (surf == SURFACE_SWAMP && dist_moved_mm > 150) {
        uint32_t bog_chance = p->tank_stats.is_overweight ? 200 : 80;
        if ((xorshift32(&world->battle_seed) % 1000) < bog_chance) {
            p->is_bogged_down = true;
            p->speed_mm_s = 0;
            p->state_flags |= STATE_FLAG_BOGGED_DOWN;
            logger_log(LOG_INFO, "P%u (%s) got bogged down in swamp!", p->player_id, p->db_profile.callsign);
            send_pos_correction(p, "BOGGED IN SWAMP! Press [G] Winch or Ally [F]");
        }
    }
}

void movement_handle_winch_pull(ServerWorld *world, ServerPlayer *p) {
    if (!p->is_connected || !p->in_battle || !p->is_bogged_down) return;

    bool near_tree = (map_get_cover_bonus(&world->world_map, p->pos) > 0);
    if (!p->tank_stats.has_winch && !near_tree) {
        send_pos_correction(p, "NO WINCH OR ANCHOR TREE! Call ally [F]");
        return;
    }

    p->is_bogged_down = false;
    p->state_flags &= ~STATE_FLAG_BOGGED_DOWN;
    p->pos.x -= (2500 * fixed_cos(p->hull_yaw)) >> TRIG_SHIFT;
    p->pos.y -= (2500 * fixed_sin(p->hull_yaw)) >> TRIG_SHIFT;

    logger_log(LOG_INFO, "P%u (%s) pulled out of swamp using winch.", p->player_id, p->db_profile.callsign);
    send_pos_correction(p, "WINCH: Pulled out of swamp!");
}
