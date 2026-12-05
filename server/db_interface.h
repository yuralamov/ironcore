/**
 * @file db_interface.h
 * @brief Абстрактный интерфейс персистентного хранилища профилей игроков (SQLite / PostgreSQL).
 */

#ifndef IRONCORE_DB_INTERFACE_H
#define IRONCORE_DB_INTERFACE_H

#include <stdint.h>
#include <stdbool.h>
#include "../common/protocol.h"

typedef enum {
    DB_DRIVER_SQLITE   = 1,
    DB_DRIVER_POSTGRES = 2
} DbDriverType;

/** @brief Запись профиля игрока, сохраняемая между игровыми сессиями */
typedef struct {
    uint32_t account_id;
    char callsign[32];
    uint32_t score_balance;
    uint32_t crew_xp;
    uint8_t cmd_lvl;
    uint8_t gunner_lvl;
    uint8_t loader_lvl;
    uint8_t driver_lvl;
    uint16_t active_chassis_id;
    uint16_t equipped_mods[MAX_EQUIPPED_MODS];
    uint8_t vehicle_condition;
    uint8_t crew_med_status;
    uint64_t created_at_unix;
    uint64_t last_update_unix;
} PlayerDbRecord;

bool db_connect(DbDriverType driver, const char *conn_str);
bool db_load_or_create_player(const char *callsign, PlayerDbRecord *out_rec);
bool db_save_player_progress(const PlayerDbRecord *rec);
void db_disconnect(void);

#endif // IRONCORE_DB_INTERFACE_H
