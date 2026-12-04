#ifndef IRONCORE_PROTOCOL_H
#define IRONCORE_PROTOCOL_H

#include <stdint.h>
#include "fixed_math.h"
#include "game_types.h"

#define SERVER_DEFAULT_IP "192.168.0.150"
#define SERVER_PORT 7777
#define MAX_PLAYERS 16
#define TICK_RATE 30
#define MAX_EQUIPPED_MODS 6

// Команды (стороны конфликта)
typedef enum {
    TEAM_NONE = 0,
    TEAM_ALPHA = 1,
    TEAM_BRAVO = 2
} TeamId;

// Коды действий в ангаре
typedef enum {
    HANGAR_ACT_BUY_CHASSIS   = 1, // Купить и активировать шасси (param = chassis_id)
    HANGAR_ACT_BUY_MODULE    = 2, // Купить и установить модуль в свободный слот (param = module_id)
    HANGAR_ACT_UNEQUIP_SLOT  = 3, // Снять модуль из слота (param = slot_idx 0..5)
    HANGAR_ACT_ENTER_BATTLE  = 4, // Выехать из ангара в бой
    HANGAR_ACT_RETURN_HANGAR = 5  // Вернуться из боя в ангар (сохранить прогресс)
} HangarActionType;

// Типы сетевых пакетов
typedef enum {
    PACKET_WELCOME = 1,   // Сервер -> Клиент: подтверждение входа и собранные ТТХ машины
    PACKET_JOIN_CONFIG,   // Клиент -> Сервер: выбор шасси и модулей при входе (до внедрения БД)
    PACKET_PING,          // Клиент -> Сервер: проверка связи / heartbeat
    PACKET_STATE_REPORT,  // Клиент -> Сервер: реперные координаты и состояние своего танка
    PACKET_INTEL_UPDATE,  // Сервер -> Клиент: отфильтрованный список видимых целей и союзников на связи
    PACKET_SHOOT,         // Клиент -> Сервер: выстрел из орудия
    PACKET_COMBAT_EVENT,  // Сервер -> Клиент: результат попадания (рикошет, пробитие, контузия)
    PACKET_ASSIST_REPAIR, // Клиент -> Сервер: полевая помощь поврежденному союзнику рядом
    PACKET_REWARD_UPDATE, // Сервер -> Клиент: обновление очков достижений и опыта экипажа
    PACKET_REPAIR_NOTIFY, // Сервер -> Клиент: уведомление о полученной полевой помощи от союзника
    PACKET_SELF_REPAIR,   // Клиент -> Сервер: завершение цикла полевого ремонта (клавиша H)
    PACKET_LOGIN,         // Клиент -> Сервер: вход по позывному (callsign)
    PACKET_HANGAR_ACTION, // Клиент -> Сервер: действие в ангаре (купить/надеть/снять/в бой)
    PACKET_HANGAR_SYNC,   // Сервер -> Клиент: актуальное состояние ангара, банка и модулей
    PACKET_POSITION_CORRECTION, // Сервер -> Клиент: принудительный откат позиции (античит / коллизия)
    PACKET_WINCH_PULL,          // Клиент -> Сервер: использование лебедки для самовытягивания из болота
    PACKET_ENV_SYNC,      // Сервер -> Клиент: время суток, погода, ветер и влажность грунта
    PACKET_SMOKE_LAUNCH,  // Клиент -> Сервер: отстрел дымовой гранаты из навесного модуля (клавиша X)
    PACKET_SMOKE_SYNC     // Сервер -> Клиент: список активных дымовых завес на карте (с учетом сноса ветром)
} PacketType;

// Флаги состояния танка (битовая маска для экономии трафика)
#define STATE_FLAG_COMMANDER_EXPOSED (1 << 0) // Командир вылез из башни (+обзор, +риск)
#define STATE_FLAG_ENGINE_RUNNING    (1 << 1) // Двигатель заведен (+тепловая заметность, расход топлива)
#define STATE_FLAG_CAMO_NET_ACTIVE   (1 << 2) // Развернута масксеть (только при остановке)
#define STATE_FLAG_BOGGED_DOWN       (1 << 3) // Машина увязла в болоте / рву
#define STATE_FLAG_THERMAL_ON      (1 << 4) // Тепловизор включен (потребляет 450 Вт, дает обзор ночью/в дыму)
#define STATE_FLAG_RADIO_ON        (1 << 5) // Радиостанция / SatCom включены (выключено = режим радиомолчания)

// Флаги особых критических последствий попадания / столкновения
#define COMBAT_FLAG_AMMO_RACK   (1 << 0) // Детонация боеукладки (фатальный удар ББ)
#define COMBAT_FLAG_ENGINE_HIT  (1 << 1) // Поврежден двигатель / трансмиссия
#define COMBAT_FLAG_FUEL_LEAK   (1 << 2) // Пробиты топливные баки (утечка)
#define COMBAT_FLAG_RAMMING     (1 << 3) // Повреждение от тарана / столкновения

#pragma pack(push, 1)

// 1. Приветствие от сервера + итоговые расчетные ТТХ машины игрока
typedef struct {
    uint8_t type;         // PACKET_WELCOME
    uint8_t player_id;    // Выданный сервером слот (0 .. MAX_PLAYERS-1)
    uint8_t team_id;      // Назначенная команда (TEAM_ALPHA / TEAM_BRAVO)
    uint32_t server_tick; // Текущий тик сервера
    uint32_t battle_seed; // Единый сид для детерминированного ГПСЧ боя
    int32_t max_speed_mm_s;   // Реальная макс. скорость с учетом массы и двигателя
    uint32_t vision_range_mm; // Реальная дальность обзора (с учетом оптики и генератора)
    uint32_t radio_range_mm;  // Реальная дальность связи
    uint16_t fuel_capacity_l; // Емкость баков (литры)
    uint32_t total_value;     // Полная стоимость машины (для расчета награды)
    uint8_t warn_flags;       // Бит 0: перегруз подвески, Бит 1: нехватка энергии генератора
    uint32_t bank_score;      // Общий баланс очков достижений из БД!
    uint8_t condition_pct;    // Текущая исправность танка из БД (с учетом офлайн-ремонта)
    uint8_t vehicle_class;    // VehicleClass (1=ЛТ, 2=СТ, 3=ТТ, 4=САУ, 5=ЗСУ, 6=ПТО)
    uint8_t drive_type;       // DriveType (1=Гусеницы, 2=Колеса, 3=Полугусеницы)
    uint16_t ammo_capacity;   // Паспортный боекомплект снарядов (шт.)
    uint16_t battery_ah;      // Емкость АКБ (А·ч)
} PacketWelcome;

// 1.5. Запрос конфигурации машины при входе (Клиент -> Сервер, Reliable)
typedef struct {
    uint8_t type;                              // PACKET_JOIN_CONFIG
    uint16_t chassis_id;                       // ID шасси из chassis.csv
    uint16_t installed_mods[MAX_EQUIPPED_MODS]; // ID модулей из modules.csv (0 = пусто)
} PacketJoinConfig;

// 2. Пинг (heartbeat)
typedef struct {
    uint8_t type;         // PACKET_PING
    uint32_t client_time;
} PacketPing;

// 3. Отчет клиента о своем состоянии (Клиент -> Сервер)
typedef struct {
    uint8_t type;         // PACKET_STATE_REPORT
    uint32_t client_tick; // Тик клиента
    Vec2i pos;            // Координаты (x, y) в миллиметрах
    int32_t hull_yaw;     // Угол поворота корпуса (0 .. 4095)
    int32_t turret_yaw;   // Угол поворота башни / взгляда (0 .. 4095)
    int32_t speed_mm_s;   // Текущая скорость в мм/с
    uint8_t state_flags;  // Битовая маска (STATE_FLAG_*)
    uint16_t fuel_liters; // Остаток топлива в литрах
} PacketStateReport;

// Способ получения информации о контакте
typedef enum {
    CONTACT_DIRECT_VISION = 1, // Обнаружен собственными приборами / глазами
    CONTACT_RADIO_RELAY   = 2, // Передан союзником по радиосвязи
    CONTACT_AUDIO_PING    = 3  // Акустический пеленг (звук двигателя, движения или выстрела)
} ContactSource;

// Информация об одной обнаруженной машине (союзнике или враге)
typedef struct {
    uint8_t player_id;
    uint8_t team_id;      // TEAM_ALPHA / TEAM_BRAVO
    uint8_t vehicle_class;  // Класс машины для отрисовки тактического условного знака!
    uint8_t source;       // ContactSource (сам увидел или по рации)
    Vec2i pos;            // Координаты в миллиметрах
    int32_t hull_yaw;     // Угол корпуса (0 .. 4095)
    int32_t turret_yaw;   // Угол башни (0 .. 4095)
    uint8_t state_flags;  // Визуально заметные состояния (люк открыт, дымы и т.д.)
    uint8_t fuel_pct;     // Заполняется только для союзников на связи (0..100%)
    uint8_t condition_pct;// Исправность узлов (только для союзников на связи, 0..100%)
} IntelContact;

// 4. Сводка разведки от сервера (Сервер -> Клиент)
// Содержит ТОЛЬКО те машины, которые положены данному клиенту по правилам обзора и рации
typedef struct {
    uint8_t type;         // PACKET_INTEL_UPDATE
    uint32_t server_tick; // Текущий тик сервера
    uint8_t contact_count;// Количество видимых/на связи контактов (0 .. MAX_PLAYERS-1)
    IntelContact contacts[MAX_PLAYERS];
} PacketIntelUpdate;

// 5. Запрос на выстрел (Клиент -> Сервер, Reliable)
typedef struct {
    uint8_t type;         // PACKET_SHOOT
    uint8_t shell_type;   // SHELL_AP / SHELL_HE
    int32_t aim_yaw;      // Точное направление ствола в момент выстрела (0..4095)
} PacketShoot;

// 6. Боевое событие / попадание (Сервер -> Клиент, Reliable)
typedef struct {
    uint8_t type;             // PACKET_COMBAT_EVENT
    uint8_t shooter_id;       // Атакующий (или второй участник при таране)
    uint8_t target_id;        // Цель
    uint8_t shell_type;       // SHELL_AP / SHELL_HE (0 при таране)
    uint8_t outcome;          // HitOutcome
    uint8_t hit_zone;         // HitZone (лоб, борт, корма, башня)
    uint8_t combat_flags;     // Битовая маска COMBAT_FLAG_*
    Vec2i impact_pos;         // Координаты точки попадания / столкновения
    uint8_t concussion_power; // Сила контузии (0..100)
    uint8_t internal_damage;  // Урон узлам (0..100)
    uint8_t hit_post;         // Задетый пост экипажа (CrewPostType или 255)
    bool target_destroyed;    // true, если танк уничтожен
} PacketCombatEvent;

// 7. Запрос на оказание полевой помощи ближайшему союзнику (Клиент -> Сервер, Reliable)
typedef struct {
    uint8_t type;         // PACKET_ASSIST_REPAIR
    uint8_t ally_id;      // ID союзника рядом (< 15 м)
} PacketAssistRepair;

// 8. Начисление очков достижений и опыта (Сервер -> Клиент, Reliable)
typedef struct {
    uint8_t type;              // PACKET_REWARD_UPDATE
    uint32_t total_score;      // Накопленные очки достижений в текущей сессии
    uint32_t last_delta;       // Сколько начислено только что
    uint8_t reason;            // 1 = уничтожение врага (от стоимости), 2 = помощь союзнику
} PacketRewardUpdate;

// 9. Уведомление об оказанной союзником полевой помощи (Сервер -> Клиент, Reliable)
typedef struct {
    uint8_t type;             // PACKET_REPAIR_NOTIFY
    uint8_t helper_id;        // Кто помог
    uint8_t new_condition_pct;// Обновленная исправность корпуса (0..100%)
    uint8_t post_hp[POST_COUNT]; // Обновленное здоровье всех 4 постов экипажа
} PacketRepairNotify;

// 10. Уведомление сервера о завершении цикла полевого саморемонта (Клиент -> Сервер, Reliable)
typedef struct {
    uint8_t type;         // PACKET_SELF_REPAIR
} PacketSelfRepair;

// 11. Авторизация по позывному (Клиент -> Сервер, Reliable)
typedef struct {
    uint8_t type;         // PACKET_LOGIN
    char callsign[32];    // Позывной игрока
} PacketLogin;

// 12. Действие игрока в Ангаре (Клиент -> Сервер, Reliable)
typedef struct {
    uint8_t type;         // PACKET_HANGAR_ACTION
    uint8_t action;       // HangarActionType
    uint16_t param;       // ID шасси, ID модуля или номер слота
} PacketHangarAction;

// 13. Синхронизация состояния Ангара (Сервер -> Клиент, Reliable)
typedef struct {
    uint8_t type;                              // PACKET_HANGAR_SYNC
    char callsign[32];
    uint32_t bank_score;
    uint32_t crew_xp;
    uint16_t active_chassis_id;
    uint16_t equipped_mods[MAX_EQUIPPED_MODS];
    uint8_t vehicle_condition;
    uint8_t crew_med_status;
    bool in_battle;                            // true = в бою, false = в ангаре
    char status_msg[64];                       // Сообщение о результате сделки / допуска
    uint16_t ammo_ap;
    uint16_t ammo_he;
    uint16_t ammo_smoke;
    uint16_t ammo_mg;
    uint8_t smoke_grenades;
} PacketHangarSync;

// 14. Принудительная коррекция позиции от античита сервера (Сервер -> Клиент, Reliable)
typedef struct {
    uint8_t type;         // PACKET_POSITION_CORRECTION
    Vec2i valid_pos;      // Последние честные координаты
    uint8_t status_flags; // Принудительные флаги (например, STATE_FLAG_BOGGED_DOWN)
    char reason[48];      // Причина (например, "BOGGED IN SWAMP! Use Winch [G]")
} PacketPositionCorrection;

// 15. Запрос на самовытягивание лебедкой (Клиент -> Сервер, Reliable)
typedef struct {
    uint8_t type;         // PACKET_WINCH_PULL
} PacketWinchPull;

// 16. Синхронизация атмосферы и времени суток (Сервер -> Клиент, Unsequenced / Periodic)
typedef struct {
    uint8_t type;              // PACKET_ENV_SYNC
    uint32_t world_time_sec;   // Игровое время (0..86399 сек)
    uint8_t time_of_day;       // TimeOfDay (1=Утро, 2=День, 3=Вечер, 4=Ночь)
    uint8_t weather;           // WeatherType (1=Ясно, 2=Дождь, 3=Снег, 4=Туман)
    int32_t wind_dir_yaw;      // Направление ветра
    uint16_t wind_speed_mm_s;  // Скорость ветра (мм/с)
    uint8_t ground_wetness_pct;// Размокание грунта (0..100%)
} PacketEnvSync;

#define MAX_SMOKE_CLOUDS 16

typedef struct {
    Vec2i pos;            // Текущий центр облака (смещается ветром)
    uint16_t radius_mm;   // Текущий радиус облака (мм)
    uint8_t density_pct;  // Плотность дыма (100% -> 0% по мере рассеивания)
} SmokeCloudNet;

// 17. Запрос на отстрел дымовой гранаты из модуля (Клиент -> Сервер, Reliable)
typedef struct {
    uint8_t type;         // PACKET_SMOKE_LAUNCH
} PacketSmokeLaunch;

// 18. Синхронизация активных дымовых завес (Сервер -> Клиент, Unsequenced)
typedef struct {
    uint8_t type;         // PACKET_SMOKE_SYNC
    uint8_t cloud_count;
    SmokeCloudNet clouds[MAX_SMOKE_CLOUDS];
} PacketSmokeSync;

#pragma pack(pop)

#endif // IRONCORE_PROTOCOL_H
