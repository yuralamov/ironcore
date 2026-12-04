#ifndef IRONCORE_CLIENT_STATE_H
#define IRONCORE_CLIENT_STATE_H

#include <stdint.h>
#include <stdbool.h>
#include <enet/enet.h>
#include "../common/protocol.h"
#include "../common/fixed_math.h"
#include "../common/map_data.h"
#include "../common/ballistics.h"
#include "../common/crew_sim.h"
#include "../common/physics_collision.h"
#include "../common/environment.h"
#include "../common/catalog.h"
#include "config_loader.h"

#define SCREEN_W 1200
#define SCREEN_H 800
#define PIXELS_PER_METER 1.0f

typedef struct {
    bool active;
    uint8_t player_id;
    uint8_t team_id;
    uint8_t source;
    Vec2i pos;
    int32_t hull_yaw;
    int32_t turret_yaw;
    uint8_t fuel_pct;
    uint8_t condition_pct;
    uint32_t last_seen_ms;
    uint8_t vehicle_class;
} TrackedContact;

typedef struct {
    // Сеть
    ENetHost *host;
    ENetPeer *peer;
    bool connected;
    uint8_t my_id;
    uint8_t my_team;
    uint32_t client_tick;
    uint32_t last_net_time;

    // Состояние своего танка
    Vec2i pos;
    int32_t hull_yaw;
    int32_t turret_yaw;
    int32_t speed_mm_s;
    bool commander_exposed;
    bool engine_running;
    bool camo_net;
    uint32_t fuel_ml;
    uint32_t session_score;

    // Тактическая память (видимые цели + призраки)
    BattleMap map;
    TrackedContact tracked[MAX_PLAYERS];
    
    // Боевое состояние (стрельба и контузия)
    uint8_t selected_shell;     // SHELL_AP или SHELL_HE
    uint32_t last_shot_ms;      // Время последнего выстрела (для перезарядки)
    uint8_t condition_pct;      // Исправность своего танка (0..100%)
    TankCrewState crew;         // Уровень контузии экипажа (0..100%)
    bool is_destroyed;          // true, если танк уничтожен
    bool engine_damaged; // Критическое повреждение двигателя/трансмиссии
    bool fuel_leaking;   // Пробит топливный бак (утечка топлива)
    bool is_bogged_down;

    // Тумблеры питания модулей
    bool thermal_active; // Включен ли тепловизор (клавиша T)
    bool radio_active;   // Включена ли радиостанция / SatCom (клавиша U)

    // Визуальный эффект последнего попадания на карте
    bool has_impact_fx;
    Vec2i last_impact_pos;
    uint32_t last_impact_ms;
    char combat_status_msg[64]; // Текст последнего события для HUD (размер массива 64!)
    
    // Выбранная при запуске конфигурация (отправляется на сервер при входе)
    uint16_t req_chassis_id;
    uint16_t req_mods[MAX_EQUIPPED_MODS];

    // Реальные расчетные ТТХ машины, полученные от сервера в PacketWelcome
    int32_t max_speed_mm_s;
    uint32_t vision_range_mm;
    uint32_t radio_range_mm;
    uint16_t max_fuel_l;
    uint32_t vehicle_value;
    uint8_t warn_flags; // Бит 0: перегруз подвески, Бит 1: нехватка энергии генератора
    uint32_t bank_score;
    uint8_t vehicle_class;    // Класс машины (1..6)
    uint8_t drive_type;       // Тип движителя (1=Гусеницы, 2=Колеса, 3=Полугусеницы)
    uint16_t ammo_ap;         // Остаток бронебойных снарядов
    uint16_t ammo_he;         // Остаток осколочно-фугасных снарядов
    uint16_t battery_ah;      // Паспортная емкость АКБ (А·ч)
    float battery_charge_pct; // Текущий заряд АКБ (0.0 .. 100.0%)

    uint16_t ammo_mg;         // Запас пулеметных патронов

    // Запас дымовых снарядов, гранат и список активных облаков дыма с сервера
    uint16_t ammo_smoke;                    // Запас дымовых снарядов (клавиша 3)
    uint8_t smoke_grenades;                 // Остаток гранат в модуле дыма (клавиша X)
    uint8_t smoke_count;                    // Сколько активных завес на карте
    SmokeCloudNet smokes[MAX_SMOKE_CLOUDS]; // Облака дыма от сервера
    
    // Профиль и состояние Ангара
    char callsign[32];
    bool in_battle;
    uint32_t crew_xp;
    uint16_t active_chassis_id;
    uint16_t equipped_mods[MAX_EQUIPPED_MODS];
    uint8_t crew_med_status;
    char hangar_msg[64];
    
    // Поля атмосферы
    WorldEnvironment env;
    
    // Конфиг клиента
    ClientConfig cfg;
} ClientApp;

// Функции сетевого модуля (net_client.c)
bool net_init(ClientApp *app, const char *server_ip);
void net_update(ClientApp *app, uint32_t now_ms);
void net_shutdown(ClientApp *app);

// Функция графического модуля (render_board.c)
void render_tactical_board(ClientApp *app, uint32_t now_ms);

// Функция отправки выстрела
void net_send_shoot(ClientApp *app, uint32_t now_ms);

// Функция управления и физики танка (tank_control.c)
void tank_update_physics(ClientApp *app, float dt, uint32_t now_ms);

// Функция помощи союзнику
void net_send_assist_repair(ClientApp *app, uint8_t ally_id);

// Функция самолечения
void net_send_self_repair(ClientApp *app);

// Функция ангара
void net_send_hangar_action(ClientApp *app, uint8_t action, uint16_t param);
void render_hangar_screen(ClientApp *app);

// Функция лебедки
void net_send_winch_pull(ClientApp *app);

// Функция запуска дымовой гранаты
void net_send_smoke_launch(ClientApp *app);

// Функция стрельбы из пулемета
void net_send_mg_burst(ClientApp *app);

#endif // IRONCORE_CLIENT_STATE_H
