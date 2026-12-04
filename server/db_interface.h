#ifndef IRONCORE_DB_INTERFACE_H
#define IRONCORE_DB_INTERFACE_H

#include <stdint.h>
#include <stdbool.h>
#include "../common/protocol.h"

// Поддерживаемые драйверы СУБД (переключаются в конфиге/флагах сборки)
typedef enum {
    DB_DRIVER_SQLITE   = 1,
    DB_DRIVER_POSTGRES = 2
} DbDriverType;

// Постоянный профиль игрока и его активного танка из БД
typedef struct {
    uint32_t account_id;
    char callsign[32];
    uint32_t score_balance;       // Очки достижений (для покупки шасси и модулей)
    uint32_t crew_xp;             // Опыт бессмертного экипажа
    uint8_t cmd_lvl;
    uint8_t gunner_lvl;
    uint8_t loader_lvl;
    uint8_t driver_lvl;
    uint16_t active_chassis_id;
    uint16_t equipped_mods[MAX_EQUIPPED_MODS];
    uint8_t vehicle_condition;    // 0..100% технической исправности
    uint8_t crew_med_status;      // 0..100% здоровья экипажа в ангаре
    uint64_t last_update_unix;    // Метка времени для расчета бесплатного ремонта/лечения по времени
    uint64_t created_at_unix;     // 
} PlayerDbRecord;

// Унифицированный API для сервера (серверу безразлично, какая СУБД под капотом)
bool db_connect(DbDriverType driver, const char *conn_string);
void db_disconnect(void);

// Загрузить профиль игрока по позывному (если нет — создать нового)
bool db_load_or_create_player(const char *callsign, PlayerDbRecord *out_rec);

// Зафиксировать итоги боя / эвакуации (начисленные очки, опыт, износ танка и ранения экипажа)
bool db_save_player_progress(const PlayerDbRecord *rec);

#endif // IRONCORE_DB_INTERFACE_H
