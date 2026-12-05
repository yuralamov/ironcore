/**
 * @file db_driver.c
 * @brief Реализация драйвера SQLite с поддержкой «форы новичка» (6 часов ускоренного ремонта).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sqlite3.h>
#include "db_interface.h"

static sqlite3 *sqlite_conn = NULL;

/** @brief Расчет офлайн-восстановления техники и экипажа в Ангаре */
static void apply_offline_recovery(PlayerDbRecord *rec) {
    uint64_t now = (uint64_t)time(NULL);
    if (rec->last_update_unix == 0 || now <= rec->last_update_unix) {
        rec->last_update_unix = now;
        return;
    }

    uint64_t elapsed_sec = now - rec->last_update_unix;
    // Фора новичка: первые 6 часов (21600 сек) после регистрации полный ремонт с 0 до 100% за 5 мин (1% за 3 сек)
    bool is_newbie_grace = (rec->created_at_unix > 0 && (now - rec->created_at_unix) < (6 * 3600));
    uint32_t sec_per_pct = is_newbie_grace ? 3 : 10;

    uint32_t cond_gain = (uint32_t)(elapsed_sec / sec_per_pct);
    if (cond_gain > 0) {
        uint32_t c = rec->vehicle_condition + cond_gain;
        rec->vehicle_condition = (c > 100) ? 100 : (uint8_t)c;
    }

    uint32_t med_gain = (uint32_t)(elapsed_sec / sec_per_pct);
    if (med_gain > 0) {
        uint32_t m = rec->crew_med_status + med_gain;
        rec->crew_med_status = (m > 100) ? 100 : (uint8_t)m;
    }

    rec->last_update_unix = now;
}

static bool sqlite_init_schema(void) {
    const char *sql =
        "CREATE TABLE IF NOT EXISTS players ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "callsign TEXT UNIQUE NOT NULL,"
        "score_balance INTEGER NOT NULL DEFAULT 1800,"
        "crew_xp INTEGER NOT NULL DEFAULT 0,"
        "cmd_lvl INTEGER NOT NULL DEFAULT 1,"
        "gunner_lvl INTEGER NOT NULL DEFAULT 1,"
        "loader_lvl INTEGER NOT NULL DEFAULT 1,"
        "driver_lvl INTEGER NOT NULL DEFAULT 1,"
        "active_chassis_id INTEGER NOT NULL DEFAULT 0,"
        "mod_0 INTEGER NOT NULL DEFAULT 0, mod_1 INTEGER NOT NULL DEFAULT 0,"
        "mod_2 INTEGER NOT NULL DEFAULT 0, mod_3 INTEGER NOT NULL DEFAULT 0,"
        "mod_4 INTEGER NOT NULL DEFAULT 0, mod_5 INTEGER NOT NULL DEFAULT 0,"
        "vehicle_condition INTEGER NOT NULL DEFAULT 100,"
        "crew_med_status INTEGER NOT NULL DEFAULT 100,"
        "created_at_unix INTEGER NOT NULL DEFAULT 0,"
        "last_update_unix INTEGER NOT NULL DEFAULT 0"
        ");";
    char *err = NULL;
    if (sqlite3_exec(sqlite_conn, sql, NULL, NULL, &err) != SQLITE_OK) {
        fprintf(stderr, "[DB] Schema error: %s\n", err);
        sqlite3_free(err);
        return false;
    }
    return true;
}

bool db_connect(DbDriverType driver, const char *conn_str) {
    if (driver != DB_DRIVER_SQLITE) return false;
    if (sqlite3_open(conn_str, &sqlite_conn) != SQLITE_OK) {
        fprintf(stderr, "[DB] Failed to open SQLite DB %s: %s\n", conn_str, sqlite3_errmsg(sqlite_conn));
        return false;
    }
    if (!sqlite_init_schema()) return false;
    printf("[DB] Connected using SQLite backend (%s)\n", conn_str);
    return true;
}

bool db_load_or_create_player(const char *callsign, PlayerDbRecord *out_rec) {
    memset(out_rec, 0, sizeof(PlayerDbRecord));
    snprintf(out_rec->callsign, sizeof(out_rec->callsign), "%s", callsign);

    const char *sel =
        "SELECT id, score_balance, crew_xp, cmd_lvl, gunner_lvl, loader_lvl, driver_lvl, "
        "active_chassis_id, mod_0, mod_1, mod_2, mod_3, mod_4, mod_5, "
        "vehicle_condition, crew_med_status, created_at_unix, last_update_unix "
        "FROM players WHERE callsign = ?;";

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(sqlite_conn, sel, -1, &stmt, NULL) != SQLITE_OK) return false;
    sqlite3_bind_text(stmt, 1, callsign, -1, SQLITE_STATIC);

    int rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) {
        out_rec->account_id        = (uint32_t)sqlite3_column_int(stmt, 0);
        out_rec->score_balance     = (uint32_t)sqlite3_column_int(stmt, 1);
        out_rec->crew_xp           = (uint32_t)sqlite3_column_int(stmt, 2);
        out_rec->cmd_lvl           = (uint8_t)sqlite3_column_int(stmt, 3);
        out_rec->gunner_lvl        = (uint8_t)sqlite3_column_int(stmt, 4);
        out_rec->loader_lvl        = (uint8_t)sqlite3_column_int(stmt, 5);
        out_rec->driver_lvl        = (uint8_t)sqlite3_column_int(stmt, 6);
        out_rec->active_chassis_id = (uint16_t)sqlite3_column_int(stmt, 7);
        for (int i = 0; i < MAX_EQUIPPED_MODS; i++) {
            out_rec->equipped_mods[i] = (uint16_t)sqlite3_column_int(stmt, 8 + i);
        }
        out_rec->vehicle_condition = (uint8_t)sqlite3_column_int(stmt, 14);
        out_rec->crew_med_status   = (uint8_t)sqlite3_column_int(stmt, 15);
        out_rec->created_at_unix   = (uint64_t)sqlite3_column_int64(stmt, 16);
        out_rec->last_update_unix  = (uint64_t)sqlite3_column_int64(stmt, 17);
        sqlite3_finalize(stmt);

        apply_offline_recovery(out_rec);
        db_save_player_progress(out_rec);
        return true;
    }
    sqlite3_finalize(stmt);

    // Создание нового профиля новичка: капитал 1800 pts, шасси не выбрано (0 = выбор в Ангаре)
    uint64_t now = (uint64_t)time(NULL);
    const char *ins =
        "INSERT INTO players (callsign, score_balance, active_chassis_id, created_at_unix, last_update_unix) "
        "VALUES (?, 1800, 0, ?, ?);";
    if (sqlite3_prepare_v2(sqlite_conn, ins, -1, &stmt, NULL) != SQLITE_OK) return false;
    sqlite3_bind_text(stmt, 1, callsign, -1, SQLITE_STATIC);
    sqlite3_bind_int64(stmt, 2, (sqlite3_int64)now);
    sqlite3_bind_int64(stmt, 3, (sqlite3_int64)now);

    bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);

    if (ok) {
        out_rec->account_id        = (uint32_t)sqlite3_last_insert_rowid(sqlite_conn);
        out_rec->score_balance     = 1800;
        out_rec->cmd_lvl = out_rec->gunner_lvl = out_rec->loader_lvl = out_rec->driver_lvl = 1;
        out_rec->active_chassis_id = 0;
        out_rec->vehicle_condition = 100;
        out_rec->crew_med_status   = 100;
        out_rec->created_at_unix   = now;
        out_rec->last_update_unix  = now;
        printf("[DB] Created new profile '%s' (ID: %u, Start Budget: 1800 pts)\n", callsign, out_rec->account_id);
    }
    return ok;
}

bool db_save_player_progress(const PlayerDbRecord *rec) {
    if (!sqlite_conn || rec->account_id == 0) return false;

    const char *upd =
        "UPDATE players SET score_balance=?, crew_xp=?, cmd_lvl=?, gunner_lvl=?, loader_lvl=?, driver_lvl=?, "
        "active_chassis_id=?, mod_0=?, mod_1=?, mod_2=?, mod_3=?, mod_4=?, mod_5=?, "
        "vehicle_condition=?, crew_med_status=?, last_update_unix=? WHERE id=?;";

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(sqlite_conn, upd, -1, &stmt, NULL) != SQLITE_OK) return false;

    sqlite3_bind_int(stmt, 1, (int)rec->score_balance);
    sqlite3_bind_int(stmt, 2, (int)rec->crew_xp);
    sqlite3_bind_int(stmt, 3, rec->cmd_lvl);
    sqlite3_bind_int(stmt, 4, rec->gunner_lvl);
    sqlite3_bind_int(stmt, 5, rec->loader_lvl);
    sqlite3_bind_int(stmt, 6, rec->driver_lvl);
    sqlite3_bind_int(stmt, 7, rec->active_chassis_id);
    for (int i = 0; i < MAX_EQUIPPED_MODS; i++) {
        sqlite3_bind_int(stmt, 8 + i, rec->equipped_mods[i]);
    }
    sqlite3_bind_int(stmt, 14, rec->vehicle_condition);
    sqlite3_bind_int(stmt, 15, rec->crew_med_status);
    sqlite3_bind_int64(stmt, 16, (sqlite3_int64)time(NULL));
    sqlite3_bind_int(stmt, 17, (int)rec->account_id);

    bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    return ok;
}

void db_disconnect(void) {
    if (sqlite_conn) {
        sqlite3_close(sqlite_conn);
        sqlite_conn = NULL;
        printf("[DB] Disconnected cleanly.\n");
    }
}
