#ifndef IRONCORE_PROTOCOL_H
#define IRONCORE_PROTOCOL_H

#include <stdint.h>
#include "fixed_math.h"

#define SERVER_DEFAULT_IP "192.168.0.150"
#define SERVER_PORT 7777
#define MAX_PLAYERS 16
#define TICK_RATE 30

// Команды (стороны конфликта)
typedef enum {
    TEAM_NONE = 0,
    TEAM_ALPHA = 1,
    TEAM_BRAVO = 2
} TeamId;

// Типы сетевых пакетов
typedef enum {
    PACKET_WELCOME = 1,   // Сервер -> Клиент: подтверждение входа, ID и команда
    PACKET_PING,          // Клиент -> Сервер: проверка связи / heartbeat
    PACKET_STATE_REPORT,  // Клиент -> Сервер: реперные координаты и состояние своего танка
    PACKET_INTEL_UPDATE   // Сервер -> Клиент: отфильтрованный список видимых целей и союзников на связи
} PacketType;

// Флаги состояния танка (битовая маска для экономии трафика)
#define STATE_FLAG_COMMANDER_EXPOSED (1 << 0) // Командир вылез из башни (+обзор, +риск)
#define STATE_FLAG_ENGINE_RUNNING    (1 << 1) // Двигатель заведен (+тепловая заметность, расход топлива)
#define STATE_FLAG_CAMO_NET_ACTIVE   (1 << 2) // Развернута масксеть (только при остановке)

#pragma pack(push, 1)

// 1. Приветствие от сервера при входе
typedef struct {
    uint8_t type;         // PACKET_WELCOME
    uint8_t player_id;    // Выданный сервером слот (0 .. MAX_PLAYERS-1)
    uint8_t team_id;      // Назначенная команда (TEAM_ALPHA / TEAM_BRAVO)
    uint32_t server_tick; // Текущий тик сервера
    uint32_t battle_seed; // Единый сид для детерминированного ГПСЧ боя
} PacketWelcome;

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
    CONTACT_RADIO_RELAY   = 2  // Передан союзником по радиосвязи
} ContactSource;

// Информация об одной обнаруженной машине (союзнике или враге)
typedef struct {
    uint8_t player_id;
    uint8_t team_id;      // TEAM_ALPHA / TEAM_BRAVO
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

#pragma pack(pop)

#endif // IRONCORE_PROTOCOL_H
