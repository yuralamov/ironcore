/**
 * @file db_driver.c
 * @brief Драйвер персистентной БД игроков (PostgreSQL libpq / SQLite3) с защитой от SQL-инъекций.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "db_interface.h"

#ifdef USE_POSTGRES
#include <libpq-fe.h>
static PGconn *pg_conn = NULL;
#else
#include <sqlite3.h>
static sqlite3 *sqlite_db = NULL;
#endif

static bool init_schema(void) {
#ifdef USE_POSTGRES
    const char *sql =
        "CREATE TABLE IF NOT EXISTS players ("
        "  player_id SERIAL PRIMARY KEY,"
        "  callsign VARCHAR(32) UNIQUE NOT NULL,"
        "  score_balance INTEGER NOT NULL DEFAULT 1800,"
        "  crew_xp INTEGER NOT NULL DEFAULT 0,"
        "  active_chassis_id SMALLINT NOT NULL DEFAULT 0,"
        "  mod_slot_0 SMALLINT NOT NULL DEFAULT 0,"
        "  mod_slot_1 SMALLINT NOT NULL DEFAULT 0,"
        "  mod_slot_2 SMALLINT NOT NULL DEFAULT 0,"
        "  mod_slot_3 SMALLINT NOT NULL DEFAULT 0,"
        "  mod_slot_4 SMALLINT NOT NULL DEFAULT 0,"
        "  mod_slot_5 SMALLINT NOT NULL DEFAULT 0,"
        "  vehicle_condition SMALLINT NOT NULL DEFAULT 100,"
        "  crew_med_status SMALLINT NOT NULL DEFAULT 100,"
        "  created_at BIGINT NOT NULL DEFAULT 0,"
        "  last_logout_ts BIGINT NOT NULL DEFAULT 0"
        ");";
    PGresult *res = PQexec(pg_conn, sql);
    if (PQresultStatus(res) != PGRES_COMMAND_OK) {
        fprintf(stderr, "[DB-PG] Schema init failed: %s\n", PQerrorMessage(pg_conn));
        PQclear(res);
        return false;
    }
    PQclear(res);
    return true;
#else
    const char *sql =
        "CREATE TABLE IF NOT EXISTS players ("
        "  player_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  callsign TEXT UNIQUE NOT NULL,"
        "  score_balance INTEGER NOT NULL DEFAULT 1800,"
        "  crew_xp INTEGER NOT NULL DEFAULT 0,"
        "  active_chassis_id INTEGER NOT NULL DEFAULT 0,"
        "  mod_slot_0 INTEGER NOT NULL DEFAULT 0,"
        "  mod_slot_1 INTEGER NOT NULL DEFAULT 0,"
        "  mod_slot_2 INTEGER NOT NULL DEFAULT 0,"
        "  mod_slot_3 INTEGER NOT NULL DEFAULT 0,"
        "  mod_slot_4 INTEGER NOT NULL DEFAULT 0,"
        "  mod_slot_5 INTEGER NOT NULL DEFAULT 0,"
        "  vehicle_condition INTEGER NOT NULL DEFAULT 100,"
        "  crew_med_status INTEGER NOT NULL DEFAULT 100,"
        "  created_at INTEGER NOT NULL DEFAULT 0,"
        "  last_logout_ts INTEGER NOT NULL DEFAULT 0"
        ");";
    char *err = NULL;
    if (sqlite3_exec(sqlite_db, sql, NULL, NULL, &err) != SQLITE_OK) {
        fprintf(stderr, "[DB-SQLITE] Schema error: %s\n", err);
        sqlite3_free(err);
        return false;
    }
    return true;
#endif
}

bool db_connect(DbDriverType driver, const char *conn_str) {
    (void)driver;
#ifdef USE_POSTGRES
    pg_conn = PQconnectdb(conn_str);
    if (PQstatus(pg_conn) != CONNECTION_OK) {
        fprintf(stderr, "[DB-PG] Connection failed: %s\n", PQerrorMessage(pg_conn));
        PQfinish(pg_conn);
        pg_conn = NULL;
        return false;
    }
    printf("[DB] Connected to PostgreSQL cluster (%s)\n", PQhost(pg_conn));
    return init_schema();
#else
    if (sqlite3_open(conn_str, &sqlite_db) != SQLITE_OK) {
        fprintf(stderr, "[DB-SQLITE] Cannot open %s: %s\n", conn_str, sqlite3_errmsg(sqlite_db));
        return false;
    }
    printf("[DB] Connected using SQLite backend (%s)\n", conn_str);
    return init_schema();
#endif
}

void db_disconnect(void) {
#ifdef USE_POSTGRES
    if (pg_conn) {
        PQfinish(pg_conn);
        pg_conn = NULL;
        printf("[DB] PostgreSQL disconnected cleanly.\n");
    }
#else
    if (sqlite_db) {
        sqlite3_close(sqlite_db);
        sqlite_db = NULL;
        printf("[DB] SQLite disconnected cleanly.\n");
    }
#endif
}

static void apply_offline_repair(PlayerDbRecord *out, int64_t now_ts, int64_t created_at, int64_t last_logout) {
    if (last_logout > 0 && now_ts > last_logout) {
        int64_t offline_sec = now_ts - last_logout;
        bool is_rookie = (created_at > 0 && (now_ts - created_at) < 21600);
        int64_t sec_per_pct = is_rookie ? 3 : 10;
        uint32_t healed = (uint32_t)(offline_sec / sec_per_pct);
        if (healed > 0) {
            uint32_t cond = (uint32_t)out->vehicle_condition + healed;
            out->vehicle_condition = (cond > 100) ? 100 : (uint8_t)cond;
            uint32_t med = (uint32_t)out->crew_med_status + healed * 2;
            out->crew_med_status = (med > 100) ? 100 : (uint8_t)med;
        }
    }
}

bool db_load_or_create_player(const char *callsign, PlayerDbRecord *out) {
    memset(out, 0, sizeof(PlayerDbRecord));
    snprintf(out->callsign, sizeof(out->callsign), "%s", callsign);
    int64_t now_ts = (int64_t)time(NULL);

#ifdef USE_POSTGRES
    if (!pg_conn) return false;
    const char *params[1] = { callsign };
    const char *sel =
        "SELECT player_id, score_balance, crew_xp, active_chassis_id, "
        "mod_slot_0, mod_slot_1, mod_slot_2, mod_slot_3, mod_slot_4, mod_slot_5, "
        "vehicle_condition, crew_med_status, created_at, last_logout_ts "
        "FROM players WHERE callsign = $1;";

    PGresult *res = PQexecParams(pg_conn, sel, 1, NULL, params, NULL, NULL, 0);
    if (PQresultStatus(res) == PGRES_TUPLES_OK && PQntuples(res) > 0) {
        out->player_id         = (uint32_t)strtoul(PQgetvalue(res, 0, 0), NULL, 10);
        out->score_balance     = (uint32_t)strtoul(PQgetvalue(res, 0, 1), NULL, 10);
        out->crew_xp           = (uint32_t)strtoul(PQgetvalue(res, 0, 2), NULL, 10);
        out->active_chassis_id = (uint16_t)atoi(PQgetvalue(res, 0, 3));
        for (int i = 0; i < 6; i++) out->equipped_mods[i] = (uint16_t)atoi(PQgetvalue(res, 0, 4 + i));
        out->vehicle_condition = (uint8_t)atoi(PQgetvalue(res, 0, 10));
        out->crew_med_status   = (uint8_t)atoi(PQgetvalue(res, 0, 11));
        int64_t created_at     = strtoll(PQgetvalue(res, 0, 12), NULL, 10);
        int64_t last_logout    = strtoll(PQgetvalue(res, 0, 13), NULL, 10);
        PQclear(res);
        apply_offline_repair(out, now_ts, created_at, last_logout);
        return true;
    }
    PQclear(res);

    char ts_buf[32];
    snprintf(ts_buf, sizeof(ts_buf), "%lld", (long long)now_ts);
    const char *ins_params[2] = { callsign, ts_buf };
    const char *ins =
        "INSERT INTO players (callsign, score_balance, active_chassis_id, created_at, last_logout_ts) "
        "VALUES ($1, 1800, 0, $2, $2) RETURNING player_id;";
    res = PQexecParams(pg_conn, ins, 2, NULL, ins_params, NULL, NULL, 0);
    if (PQresultStatus(res) != PGRES_TUPLES_OK) {
        fprintf(stderr, "[DB-PG] Insert player failed: %s\n", PQerrorMessage(pg_conn));
        PQclear(res);
        return false;
    }
    out->player_id = (uint32_t)strtoul(PQgetvalue(res, 0, 0), NULL, 10);
    out->score_balance = 1800;
    out->active_chassis_id = 0;
    out->vehicle_condition = 100;
    out->crew_med_status = 100;
    PQclear(res);
    printf("[DB-PG] Created new recruit '%s' (ID: %u, Start Budget: 1800 pts)\n", callsign, out->player_id);
    return true;
#else
    if (!sqlite_db) return false;
    sqlite3_stmt *stmt = NULL;
    const char *sel =
        "SELECT player_id, score_balance, crew_xp, active_chassis_id, "
        "mod_slot_0, mod_slot_1, mod_slot_2, mod_slot_3, mod_slot_4, mod_slot_5, "
        "vehicle_condition, crew_med_status, created_at, last_logout_ts "
        "FROM players WHERE callsign = ?;";
    if (sqlite3_prepare_v2(sqlite_db, sel, -1, &stmt, NULL) != SQLITE_OK) return false;
    sqlite3_bind_text(stmt, 1, callsign, -1, SQLITE_STATIC);

    if (sqlite3_step(stmt) == SQLITE_ROW) {
        out->player_id         = (uint32_t)sqlite3_column_int64(stmt, 0);
        out->score_balance     = (uint32_t)sqlite3_column_int64(stmt, 1);
        out->crew_xp           = (uint32_t)sqlite3_column_int64(stmt, 2);
        out->active_chassis_id = (uint16_t)sqlite3_column_int(stmt, 3);
        for (int i = 0; i < 6; i++) out->equipped_mods[i] = (uint16_t)sqlite3_column_int(stmt, 4 + i);
        out->vehicle_condition = (uint8_t)sqlite3_column_int(stmt, 10);
        out->crew_med_status   = (uint8_t)sqlite3_column_int(stmt, 11);
        int64_t created_at     = sqlite3_column_int64(stmt, 12);
        int64_t last_logout    = sqlite3_column_int64(stmt, 13);
        sqlite3_finalize(stmt);
        apply_offline_repair(out, now_ts, created_at, last_logout);
        return true;
    }
    sqlite3_finalize(stmt);

    const char *ins = "INSERT INTO players (callsign, score_balance, active_chassis_id, created_at, last_logout_ts) VALUES (?, 1800, 0, ?, ?);";
    if (sqlite3_prepare_v2(sqlite_db, ins, -1, &stmt, NULL) != SQLITE_OK) return false;
    sqlite3_bind_text(stmt, 1, callsign, -1, SQLITE_STATIC);
    sqlite3_bind_int64(stmt, 2, now_ts);
    sqlite3_bind_int64(stmt, 3, now_ts);
    bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    if (!ok) return false;

    out->player_id = (uint32_t)sqlite3_last_insert_rowid(sqlite_db);
    out->score_balance = 1800;
    out->active_chassis_id = 0;
    out->vehicle_condition = 100;
    out->crew_med_status = 100;
    return true;
#endif
}

bool db_save_player_progress(const PlayerDbRecord *rec) {
    int64_t now_ts = (int64_t)time(NULL);
#ifdef USE_POSTGRES
    if (!pg_conn) return false;
    char b[12][32];
    snprintf(b[0],  32, "%u", rec->score_balance);
    snprintf(b[1],  32, "%u", rec->crew_xp);
    snprintf(b[2],  32, "%u", rec->active_chassis_id);
    for (int i = 0; i < 6; i++) snprintf(b[3 + i], 32, "%u", rec->equipped_mods[i]);
    snprintf(b[9],  32, "%u", rec->vehicle_condition);
    snprintf(b[10], 32, "%u", rec->crew_med_status);
    snprintf(b[11], 32, "%lld", (long long)now_ts);

    const char *params[13] = {
        b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7], b[8], b[9], b[10], b[11], rec->callsign
    };
    const char *upd =
        "UPDATE players SET score_balance=$1, crew_xp=$2, active_chassis_id=$3, "
        "mod_slot_0=$4, mod_slot_1=$5, mod_slot_2=$6, mod_slot_3=$7, mod_slot_4=$8, mod_slot_5=$9, "
        "vehicle_condition=$10, crew_med_status=$11, last_logout_ts=$12 WHERE callsign=$13;";
    PGresult *res = PQexecParams(pg_conn, upd, 13, NULL, params, NULL, NULL, 0);
    bool ok = (PQresultStatus(res) == PGRES_COMMAND_OK);
    PQclear(res);
    return ok;
#else
    if (!sqlite_db) return false;
    sqlite3_stmt *stmt = NULL;
    const char *upd =
        "UPDATE players SET score_balance=?, crew_xp=?, active_chassis_id=?, "
        "mod_slot_0=?, mod_slot_1=?, mod_slot_2=?, mod_slot_3=?, mod_slot_4=?, mod_slot_5=?, "
        "vehicle_condition=?, crew_med_status=?, last_logout_ts=? WHERE callsign=?;";
    if (sqlite3_prepare_v2(sqlite_db, upd, -1, &stmt, NULL) != SQLITE_OK) return false;
    sqlite3_bind_int64(stmt, 1, rec->score_balance);
    sqlite3_bind_int64(stmt, 2, rec->crew_xp);
    sqlite3_bind_int(stmt,   3, rec->active_chassis_id);
    for (int i = 0; i < 6; i++) sqlite3_bind_int(stmt, 4 + i, rec->equipped_mods[i]);
    sqlite3_bind_int(stmt,   10, rec->vehicle_condition);
    sqlite3_bind_int(stmt,   11, rec->crew_med_status);
    sqlite3_bind_int64(stmt, 12, now_ts);
    sqlite3_bind_text(stmt,  13, rec->callsign, -1, SQLITE_STATIC);
    bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    return ok;
#endif
}
