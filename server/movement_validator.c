#include <stdio.h>
#include "server_state.h"
#include "logger.h"

static void send_pos_correction(ServerPlayer *p, const char *reason) {
    if (!p || !p->is_connected || !p->peer) return;
    PacketPositionCorrection pkt = {0};
    pkt.type = PACKET_POSITION_CORRECTION;
    pkt.valid_pos = p->pos;
    pkt.status_flags = p->state_flags;
    if (reason) {
        snprintf(pkt.reason, sizeof(pkt.reason), "%s", reason);
    }
    enet_peer_send(p->peer, 0, enet_packet_create(&pkt, sizeof(pkt), ENET_PACKET_FLAG_RELIABLE));
}

bool movement_validate_report(ServerWorld *world, ServerPlayer *p, const PacketStateReport *rep, uint32_t now_ms) {
    if (!p || !p->is_connected || !p->in_battle) return false;
    if (p->crew.posts[POST_COMMANDER].health == 0 || p->condition_pct == 0) return false;

    // Первый отчет при спавне принимаем как точку отсчета (если не в стене и не в глубокой воде)
    if (!p->has_reported) {
        if (map_check_collision(&world->world_map, rep->pos, TANK_RADIUS_MM)) {
            logger_log(LOG_ANTICHEAT, "P%u (%s) tried to spawn inside obstacle at (%d, %d)",
                       p->player_id, p->db_profile.callsign, rep->pos.x, rep->pos.y);
            return false;
        }
        p->has_reported = true;
        p->pos = rep->pos;
        p->hull_yaw = angle_norm(rep->hull_yaw);
        p->turret_yaw = angle_norm(rep->turret_yaw);
        p->speed_mm_s = rep->speed_mm_s;
        p->state_flags = rep->state_flags & ~STATE_FLAG_BOGGED_DOWN;
        p->fuel_liters = rep->fuel_liters;
        p->last_report_ms = now_ms;
        return true;
    }

    // Если танк увяз в болоте — запрещаем сдвиг с места до вытягивания лебедкой!
    if (p->is_bogged_down) {
        if (vec2i_dist_sq(p->pos, rep->pos) > (uint64_t)1500 * 1500) {
            send_pos_correction(p, "BOGGED DOWN! Press [G] for Winch or call Ally [F]");
        }
        p->turret_yaw = angle_norm(rep->turret_yaw);
        p->speed_mm_s = 0;
        p->last_report_ms = now_ms;
        return false;
    }

    uint32_t dt_ms = (now_ms > p->last_report_ms) ? (now_ms - p->last_report_ms) : 33;
    if (dt_ms > 1000) dt_ms = 1000; // Ограничиваем окно при микролаге сети
    p->last_report_ms = now_ms;

    // 1. Античит: проверка максимальной физически возможной дистанции за dt_ms
    uint32_t dist_moved_mm = vec2i_dist(p->pos, rep->pos);
    // Допуск +35% на пинг/джиттер и спуски с горы
    uint64_t max_allowed_mm = ((uint64_t)p->tank_stats.max_speed_mm_s * 135 * dt_ms) / 100000 + 2500;

    if (dist_moved_mm > max_allowed_mm) {
        logger_log(LOG_ANTICHEAT, "Speedhack/Teleport detected on P%u (%s): moved %u mm in %u ms (max %llu mm)",
                   p->player_id, p->db_profile.callsign, dist_moved_mm, dt_ms, (unsigned long long)max_allowed_mm);
        send_pos_correction(p, "ANTICHEAT: Speed limit exceeded!");
        return false;
    }

    // 2. Античит: проверка проезда сквозь стены/здания
    if (!map_has_line_of_sight(&world->world_map, p->pos, rep->pos) ||
        map_check_collision(&world->world_map, rep->pos, TANK_RADIUS_MM)) {
        send_pos_correction(p, "Collision blocked by server");
        return false;
    }

    // Принимаем валидное перемещение
    p->pos = rep->pos;
    p->hull_yaw = angle_norm(rep->hull_yaw);
    p->turret_yaw = angle_norm(rep->turret_yaw);
    p->speed_mm_s = rep->speed_mm_s;
    p->state_flags = (rep->state_flags & ~STATE_FLAG_BOGGED_DOWN);
    p->fuel_liters = rep->fuel_liters;

    // 3. Проверка грунта под гусеницами: глубокая вода и болото
    SurfaceType surf = map_get_surface_at(&world->world_map, p->pos);

    if (surf == SURFACE_DEEP_WATER && !p->tank_stats.has_snorkel) {
        // Затопление двигателя без ОПВТ!
        p->condition_pct = 0;
        p->crew.posts[POST_COMMANDER].health = 0;
        logger_log(LOG_COMBAT, "P%u (%s) drowned in deep water without OPVT snorkel!",
                   p->player_id, p->db_profile.callsign);

        PacketCombatEvent ev = {
            .type = PACKET_COMBAT_EVENT,
            .shooter_id = p->player_id,
            .target_id = p->player_id,
            .outcome = HIT_NON_PENETRATION,
            .impact_pos = p->pos,
            .target_destroyed = true
        };
        enet_peer_send(p->peer, 0, enet_packet_create(&ev, sizeof(ev), ENET_PACKET_FLAG_RELIABLE));
        return false;
    }

    if (surf == SURFACE_SWAMP && dist_moved_mm > 200) {
        // Вероятность увязнуть в болоте на каждом тике (~1.5% для обычного танка, ~4% для перегруженного)
        uint32_t bog_chance = p->tank_stats.is_overweight ? 40 : 15; // из 1000
        if ((xorshift32(&world->battle_seed) % 1000) < bog_chance) {
            p->is_bogged_down = true;
            p->speed_mm_s = 0;
            p->state_flags |= STATE_FLAG_BOGGED_DOWN;
            logger_log(LOG_INFO, "P%u (%s) got bogged down in swamp!", p->player_id, p->db_profile.callsign);
            send_pos_correction(p, "BOGGED IN SWAMP! Press [G] Winch or Ally [F]");
        }
    }

    return true;
}

void movement_handle_winch_pull(ServerWorld *world, ServerPlayer *p) {
    if (!p || !p->is_connected || !p->in_battle) return;
    if (!p->is_bogged_down) {
        send_pos_correction(p, "Vehicle is not stuck.");
        return;
    }

    // Проверяем: либо установлена лебедка (ID 8), либо рядом есть дерево/лес для зацепа тросом
    bool has_anchor = (map_get_cover_bonus(&world->world_map, p->pos) > 0);
    if (!p->tank_stats.has_winch && !has_anchor) {
        send_pos_correction(p, "NO WINCH & NO TREES NEARBY! Call Ally [F]!");
        return;
    }

    // Вытягиваем машину с пробуксовкой на 6 метров назад по курсу
    int32_t back_dir = angle_norm(p->hull_yaw + ANGLE_HALF);
    Vec2i pulled_pos = {
        .x = p->pos.x + ((6000 * fixed_cos(back_dir)) >> TRIG_SHIFT),
        .y = p->pos.y + ((6000 * fixed_sin(back_dir)) >> TRIG_SHIFT)
    };

    if (!map_check_collision(&world->world_map, pulled_pos, TANK_RADIUS_MM)) {
        p->pos = pulled_pos;
    }
    p->is_bogged_down = false;
    p->state_flags &= ~STATE_FLAG_BOGGED_DOWN;

    logger_log(LOG_INFO, "P%u (%s) winched out of swamp!", p->player_id, p->db_profile.callsign);
    send_pos_correction(p, "WINCH SUCCESS! Pulled out of mud.");
}
