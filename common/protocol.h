/**
 * @file protocol.h
 * @brief Бинарный сетевой протокол клиент-серверного взаимодействия (ENet, little-endian, pack(1)).
 */

#ifndef IRONCORE_PROTOCOL_H
#define IRONCORE_PROTOCOL_H

#include <stdint.h>
#include <stdbool.h>
#include "fixed_math.h"
#include "game_types.h"

#define SERVER_PORT        7777
#define TICK_RATE          30
#define MAX_PLAYERS        32
#define MAX_EQUIPPED_MODS  6
#define MAX_SMOKE_CLOUDS   16
#define MAX_WRECKS         16

/** @brief Идентификаторы сетевых пакетов */
typedef enum {
    PACKET_WELCOME = 1,          // Сервер -> Клиент: ТТХ машины и параметры сессии
    PACKET_STATE_REPORT,         // Клиент -> Сервер: позиция, углы, скорость и флаги приборов
    PACKET_INTEL_UPDATE,         // Сервер -> Клиент: обнаруженные цели и акустические пеленги
    PACKET_SHOOT,                // Клиент -> Сервер: выстрел из орудия или пулемета
    PACKET_COMBAT_EVENT,         // Сервер -> Клиент: результат попадания, рикошета или тарана
    PACKET_ASSIST_REPAIR,        // Клиент -> Сервер: помощь/буксировка союзника (клавиша F)
    PACKET_REPAIR_NOTIFY,        // Сервер -> Клиент: уведомление о полученной помощи
    PACKET_SELF_REPAIR,          // Клиент -> Сервер: полевой ремонт силами экипажа (клавиша H)
    PACKET_REWARD_UPDATE,        // Сервер -> Клиент: начисление очков опыта/экономики
    PACKET_LOGIN,                // Клиент -> Сервер: вход по позывному
    PACKET_HANGAR_ACTION,        // Клиент -> Сервер: покупка шасси/модуля, настройка БК, выезд/возврат
    PACKET_HANGAR_SYNC,          // Сервер -> Клиент: полное состояние профиля и склада в Ангаре
    PACKET_POSITION_CORRECTION,  // Сервер -> Клиент: откат позиции античитом или застревание в болоте
    PACKET_WINCH_PULL,           // Клиент -> Сервер: самовытягивание лебедкой (клавиша G)
    PACKET_ENV_SYNC,             // Сервер -> Клиент: время суток, погода, ветер и влажность
    PACKET_SMOKE_LAUNCH,         // Клиент -> Сервер: отстрел дымовой гранаты (клавиша X)
    PACKET_SMOKE_SYNC,           // Сервер -> Клиент: координаты и плотность дымовых завес
    PACKET_WRECK_SYNC,           // Сервер -> Клиент: остовы подбитой техники на поле боя
    PACKET_BASE_RESUPPLY,        // Клиент -> Сервер: пополнение БК/топлива и ремонт на тыловой базе
    PACKET_TRACER_SYNC           // Трассеры своих и вражеских снарядов в 3D
} PacketType;

/** @brief Источник получения разведданных о цели */
typedef enum {
    CONTACT_DIRECT_VISION = 1,   // Прямое визуальное / тепловизионное наблюдение
    CONTACT_RADIO_RELAY   = 2,   // Целеуказание по радиоканалу от союзника
    CONTACT_AUDIO_PING    = 3    // Акустический пеленг (двигатель, гусеницы или выстрел)
} ContactSource;

/** @brief Действия игрока в Ангаре и на базе */
typedef enum {
    HANGAR_ACT_BUY_CHASSIS   = 1, // Покупка шасси (param = chassis_id)
    HANGAR_ACT_BUY_MODULE    = 2, // Покупка и установка модуля (param = module_id)
    HANGAR_ACT_UNEQUIP_SLOT  = 3, // Снятие модуля со слота (param = slot 0..5)
    HANGAR_ACT_ENTER_BATTLE  = 4, // Выезд из Ангара в боевую зону
    HANGAR_ACT_RETURN_HANGAR = 5, // Возврат в Ангар (с тыловой базы без штрафа, из поля со штрафом)
    HANGAR_ACT_TUNE_AMMO     = 6  // Настройка раскладки БК (1=+AP, 2=+HE, 3=+SMOKE, 4=-SMOKE)
} HangarActionType;

#define STATE_FLAG_COMMANDER_EXPOSED (1 << 0)
#define STATE_FLAG_ENGINE_RUNNING    (1 << 1)
#define STATE_FLAG_CAMO_NET_ACTIVE   (1 << 2)
#define STATE_FLAG_BOGGED_DOWN       (1 << 3)
#define STATE_FLAG_THERMAL_ON        (1 << 4)
#define STATE_FLAG_RADIO_ON          (1 << 5)

#define COMBAT_FLAG_ENGINE_HIT       (1 << 0)
#define COMBAT_FLAG_FUEL_LEAK        (1 << 1)
#define COMBAT_FLAG_AMMO_RACK        (1 << 2)
#define COMBAT_FLAG_RAMMING          (1 << 3)

#pragma pack(push, 1)

typedef struct {
    uint8_t type;
    uint8_t player_id;
    uint8_t team_id;
    uint32_t server_tick;
    uint32_t battle_seed;
    int32_t max_speed_mm_s;
    uint32_t vision_range_mm;
    uint32_t radio_range_mm;
    uint16_t fuel_capacity_l;
    uint32_t total_value;
    uint8_t warn_flags;
    uint32_t bank_score;
    uint8_t condition_pct;
    uint8_t vehicle_class;
    uint8_t drive_type;
    uint16_t ammo_capacity;
    uint16_t battery_ah;
    char map_bundle[64];
    uint8_t scenario_count;
    char scenario_ids[16][32];
    char scenario_names[16][64];
} PacketWelcome;

typedef struct {
    uint8_t type;
    uint32_t client_tick;
    Vec2i pos;
    int32_t hull_yaw;
    int32_t turret_yaw;
    int32_t speed_mm_s;
    uint8_t state_flags;
    uint16_t fuel_liters;
} PacketStateReport;

typedef struct {
    uint8_t player_id;
    uint8_t team_id;
    uint8_t vehicle_class;
    uint8_t source;
    Vec2i pos;
    int32_t hull_yaw;
    int32_t turret_yaw;
    uint8_t fuel_pct;
    uint8_t condition_pct;
} IntelContact;

typedef struct {
    uint8_t type;
    uint32_t server_tick;
    uint8_t contact_count;
    IntelContact contacts[MAX_PLAYERS];
} PacketIntelUpdate;

typedef struct {
    uint8_t type;
    uint8_t shell_type;
    int32_t aim_yaw;
    int32_t aim_pitch; // Угол возвышения/склонения ствола + тангаж подвески
} PacketShoot;

typedef struct {
    uint8_t type;
    uint8_t shooter_id;
    uint8_t target_id;
    uint8_t shell_type;
    uint8_t outcome;
    uint8_t hit_zone;
    uint8_t combat_flags;
    Vec2i impact_pos;
    uint8_t concussion_power;
    uint8_t internal_damage;
    uint8_t hit_post;
    bool target_destroyed;
} PacketCombatEvent;

typedef struct {
    uint8_t type;
    uint8_t ally_id;
} PacketAssistRepair;

typedef struct {
    uint8_t type;
    uint8_t helper_id;
    uint8_t new_condition_pct;
    uint8_t post_hp[4];
} PacketRepairNotify;

typedef struct {
    uint8_t type;
} PacketSelfRepair;

typedef struct {
    uint8_t type;
    uint32_t total_score;
    uint32_t last_delta;
    uint8_t reason;
} PacketRewardUpdate;

typedef struct {
    uint8_t type;
    char callsign[32];
} PacketLogin;

typedef struct {
    uint8_t type;
    uint8_t action;
    uint16_t param;
} PacketHangarAction;

typedef struct {
    uint8_t type;
    char callsign[32];
    uint32_t bank_score;
    uint32_t crew_xp;
    uint16_t active_chassis_id;
    uint16_t equipped_mods[MAX_EQUIPPED_MODS];
    uint8_t vehicle_condition;
    uint8_t crew_med_status;
    bool in_battle;
    uint16_t ammo_ap;
    uint16_t ammo_he;
    uint16_t ammo_smoke;
    uint16_t ammo_mg;
    uint8_t smoke_grenades;
    char status_msg[64];
} PacketHangarSync;

typedef struct {
    uint8_t type;
    Vec2i valid_pos;
    uint8_t status_flags;
    char reason[48];
} PacketPositionCorrection;

typedef struct {
    uint8_t type;
} PacketWinchPull;

typedef struct {
    uint8_t type;
    uint32_t world_time_sec;
    uint8_t time_of_day;
    uint8_t weather;
    int32_t wind_dir_yaw;
    uint16_t wind_speed_mm_s;
    uint8_t ground_wetness_pct;
} PacketEnvSync;

typedef struct {
    uint8_t type;
} PacketSmokeLaunch;

typedef struct {
    Vec2i pos;
    uint16_t radius_mm;
    uint8_t density_pct;
} SmokeCloudNet;

typedef struct {
    uint8_t type;
    uint8_t cloud_count;
    SmokeCloudNet clouds[MAX_SMOKE_CLOUDS];
} PacketSmokeSync;

typedef struct {
    Vec2i pos;
    int32_t hull_yaw;
    uint8_t vehicle_class;
} WreckNet;

typedef struct {
    uint8_t type;
    uint8_t wreck_count;
    WreckNet wrecks[MAX_WRECKS];
} PacketWreckSync;

typedef struct {
    uint8_t type;
} PacketBaseResupply;

#define MAX_TRACERS 32
typedef struct {
    Vec2i pos;
    int32_t z_mm;
    uint8_t shell_type;
} TracerNet;

typedef struct {
    uint8_t type;
    uint8_t tracer_count;
    TracerNet tracers[MAX_TRACERS];
} PacketTracerSync;

#pragma pack(pop)

#endif // IRONCORE_PROTOCOL_H
