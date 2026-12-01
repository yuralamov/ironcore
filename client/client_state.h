#ifndef IRONCORE_CLIENT_STATE_H
#define IRONCORE_CLIENT_STATE_H

#include <stdint.h>
#include <stdbool.h>
#include <enet/enet.h>
#include "../common/protocol.h"
#include "../common/fixed_math.h"
#include "../common/map_data.h"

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

    // Тактическая память (видимые цели + призраки)
    BattleMap map;
    TrackedContact tracked[MAX_PLAYERS];
} ClientApp;

// Функции сетевого модуля (net_client.c)
bool net_init(ClientApp *app, const char *server_ip);
void net_update(ClientApp *app, uint32_t now_ms);
void net_shutdown(ClientApp *app);

// Функции графического модуля (render_board.c)
void render_tactical_board(ClientApp *app, uint32_t now_ms);

#endif // IRONCORE_CLIENT_STATE_H
