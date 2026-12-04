#include <stdio.h>
#include <string.h>
#include <time.h>
#include <sqlite3.h>
#include "db_interface.h"

#ifdef USE_POSTGRES
#include <libpq-fe.h>
#endif

static DbDriverType active_driver = 0;
static sqlite3 *sqlite_conn = NULL;

#ifdef USE_POSTGRES
static PGconn *pg_conn = NULL;
#endif

// --- Внутренняя реализация для SQLite ---
static bool sqlite_init_schema(void) {
    const char *sql =
        "CREATE TABLE IF NOT EXISTS players ("
        "  account_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  callsign TEXT UNIQUE NOT NULL,"
        "  score_balance INTEGER NOT NULL DEFAULT 1500,"
        "  crew_xp INTEGER NOT NULL DEFAULT 0,"
        "  cmd_lvl INTEGER NOT NULL DEFAULT 1,"
        "  gunner_lvl INTEGER NOT NULL DEFAULT 1,"
        "  loader_lvl INTEGER NOT NULL DEFAULT 1,"
        "  driver_lvl INTEGER NOT NULL DEFAULT 1,"
        "  active_chassis_id INTEGER NOT NULL DEFAULT 1,"
        "  mod0 INTEGER DEFAULT 0, mod1 INTEGER DEFAULT 0, mod2 INTEGER DEFAULT 0,"
        "  mod3 INTEGER DEFAULT 0, mod4 INTEGER DEFAULT 0, mod5 INTEGER DEFAULT 0,"
        "  vehicle_condition INTEGER NOT NULL DEFAULT 100,"
        "  crew_med_status INTEGER NOT NULL DEFAULT 100,"
        "  last_update_unix INTEGER NOT NULL DEFAULT 0,"
        "  created_at_unix INTEGER NOT NULL DEFAULT 0"
        ");";
    char *err = NULL;
    if (sqlite3_exec(sqlite_conn, sql, NULL, NULL, &err) != SQLITE_OK) {
        fprintf(stderr, "[DB:SQLite] Schema error: %s\n", err);
        sqlite3_free(err);
        return false;
    }
    return true;
}

// --- Унифицированные точки входа ---

bool db_connect(DbDriverType driver, const char *conn_string) {
    active_driver = driver;

    if (driver == DB_DRIVER_SQLITE) {
        if (sqlite3_open(conn_string, &sqlite_conn) != SQLITE_OK) {
            fprintf(stderr, "[DB:SQLite] Cannot open %s: %s\n", conn_string, sqlite3_errmsg(sqlite_conn));
            return false;
        }
        printf("[DB] Connected using SQLite backend (%s)\n", conn_string);
        return sqlite_init_schema();
    }

    if (driver == DB_DRIVER_POSTGRES) {
#ifdef USE_POSTGRES
        pg_conn = PQconnectdb(conn_string);
        if (PQstatus(pg_conn) != CONNECTION_OK) {
            fprintf(stderr, "[DB:Postgres] Connection failed: %s\n", PQerrorMessage(pg_conn));
            return false;
        }
        printf("[DB] Connected using PostgreSQL backend\n");
        return true;
#else
        fprintf(stderr, "[DB] PostgreSQL driver not compiled in (rebuild with -DUSE_POSTGRES -lpq)\n");
        return false;
#endif
    }

    return false;
}

void db_disconnect(void) {
    if (active_driver == DB_DRIVER_SQLITE && sqlite_conn) {
        sqlite3_close(sqlite_conn);
        sqlite_conn = NULL;
    }
#ifdef USE_POSTGRES
    if (active_driver == DB_DRIVER_POSTGRES && pg_conn) {
        PQfinish(pg_conn);
        pg_conn = NULL;
    }
#endif
    printf("[DB] Disconnected cleanly.\n");
}

// Расчет бесплатного ремонта и лечения в ангаре за время отсутствия игрока и Фора новичка
static void apply_offline_recovery(PlayerDbRecord *rec) {
    uint64_t now = (uint64_t)time(NULL);
    if (rec->last_update_unix == 0 || now <= rec->last_update_unix) {
        rec->last_update_unix = now;
        return;
    }

    uint64_t elapsed_sec = now - rec->last_update_unix;
    // Фора новичка: первые 6 часов (21600 сек) полное восстановление с 0% до 100% за 5 минут (1% за 3 сек)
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

bool db_load_or_create_player(const char *callsign, PlayerDbRecord *out_rec) {
    if (!callsign || !out_rec) return false;
    memset(out_rec, 0, sizeof(PlayerDbRecord));
    snprintf(out_rec->callsign, sizeof(out_rec->callsign), "%s", callsign);

    if (active_driver == DB_DRIVER_SQLITE && sqlite_conn) {
        const char *sel_sql =
            "SELECT account_id, score_balance, crew_xp, cmd_lvl, gunner_lvl, loader_lvl, driver_lvl, "
            "active_chassis_id, mod0, mod1, mod2, mod3, mod4, mod5, vehicle_condition, crew_med_status, last_update_unix "
            "FROM players WHERE callsign = ?;";

        sqlite3_stmt *stmt = NULL;
        if (sqlite3_prepare_v2(sqlite_conn, sel_sql, -1, &stmt, NULL) != SQLITE_OK) return false;
        sqlite3_bind_text(stmt, 1, callsign, -1, SQLITE_STATIC);

        if (sqlite3_step(stmt) == SQLITE_ROW) {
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
            out_rec->last_update_unix  = (uint64_t)sqlite3_column_int64(stmt, 16);
            sqlite3_finalize(stmt);

            apply_offline_recovery(out_rec);
            db_save_player_progress(out_rec);
            return true;
        }
        sqlite3_finalize(stmt);

        // Игрок не найден — создаем новый профиль
        uint64_t now = (uint64_t)time(NULL);
        const char *ins_sql =
            "INSERT INTO players (callsign, score_balance, active_chassis_id, vehicle_condition, crew_med_status, last_update_unix) "
            "VALUES (?, 1500, 1, 100, 100, ?);";

        if (sqlite3_prepare_v2(sqlite_conn, ins_sql, -1, &stmt, NULL) != SQLITE_OK) return false;
        sqlite3_bind_text(stmt, 1, callsign, -1, SQLITE_STATIC);
        sqlite3_bind_int64(stmt, 2, (sqlite3_int64)now);

        bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
        sqlite3_finalize(stmt);

        if (ok) {
            out_rec->account_id        = (uint32_t)sqlite3_last_insert_rowid(sqlite_conn);
            out_rec->score_balance     = 1500;
            out_rec->cmd_lvl = out_rec->gunner_lvl = out_rec->loader_lvl = out_rec->driver_lvl = 1;
            out_rec->active_chassis_id = 1;
            out_rec->vehicle_condition = 100;
            out_rec->crew_med_status   = 100;
            out_rec->last_update_unix  = now;
            printf("[DB] Created new profile '%s' (ID: %u, Start Score: 1500)\n", callsign, out_rec->account_id);
        }
        return ok;
    }

    return false;
}

bool db_save_player_progress(const PlayerDbRecord *rec) {
    if (!rec) return false;

    if (active_driver == DB_DRIVER_SQLITE && sqlite_conn) {
        const char *upd_sql =
            "UPDATE players SET score_balance=?, crew_xp=?, cmd_lvl=?, gunner_lvl=?, loader_lvl=?, driver_lvl=?, "
            "active_chassis_id=?, mod0=?, mod1=?, mod2=?, mod3=?, mod4=?, mod5=?, "
            "vehicle_condition=?, crew_med_status=?, last_update_unix=? WHERE callsign=?;";

        sqlite3_stmt *stmt = NULL;
        if (sqlite3_prepare_v2(sqlite_conn, upd_sql, -1, &stmt, NULL) != SQLITE_OK) return false;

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
        sqlite3_bind_text(stmt, 17, rec->callsign, -1, SQLITE_STATIC);

        bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
        sqlite3_finalize(stmt);
        return ok;
    }

    return false;
}

