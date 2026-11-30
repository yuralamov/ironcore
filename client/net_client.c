#include <stdio.h>
#include <string.h>
#include "client_state.h"

bool net_init(ClientApp *app, const char *server_ip) {
    if (enet_initialize() != 0) {
        fprintf(stderr, "[NET] Failed to initialize ENet.\n");
        return false;
    }

    app->host = enet_host_create(NULL, 1, 2, 0, 0);
    if (!app->host) {
        fprintf(stderr, "[NET] Failed to create ENet host.\n");
        enet_deinitialize();
        return false;
    }

    ENetAddress address = {0};
    enet_address_set_host(&address, server_ip);
    address.port = SERVER_PORT;

    app->peer = enet_host_connect(app->host, &address, 2, 0);
    if (!app->peer) {
        fprintf(stderr, "[NET] Failed to connect to peer.\n");
        enet_host_destroy(app->host);
        enet_deinitialize();
        return false;
    }

    app->my_id = 255;
    return true;
}

void net_update(ClientApp *app, uint32_t now_ms) {
    ENetEvent event;
    while (enet_host_service(app->host, &event, 0) > 0) {
        switch (event.type) {
            case ENET_EVENT_TYPE_CONNECT:
                app->connected = true;
                printf("[NET] Connected to server!\n");
                break;

            case ENET_EVENT_TYPE_RECEIVE:
                if (event.packet->dataLength >= 1) {
                    uint8_t type = event.packet->data[0];

                    if (type == PACKET_WELCOME && event.packet->dataLength == sizeof(PacketWelcome)) {
                        PacketWelcome *w = (PacketWelcome *)event.packet->data;
                        app->my_id = w->player_id;
                        app->my_team = w->team_id;
                        printf("[NET] Welcome! ID: %u, Team: %u\n", app->my_id, app->my_team);
                    } else if (type == PACKET_INTEL_UPDATE && event.packet->dataLength >= 6) {
                        PacketIntelUpdate *intel = (PacketIntelUpdate *)event.packet->data;
                        for (uint8_t i = 0; i < intel->contact_count; i++) {
                            IntelContact *c = &intel->contacts[i];
                            TrackedContact *tc = &app->tracked[c->player_id];
                            tc->active = true;
                            tc->player_id = c->player_id;
                            tc->team_id = c->team_id;
                            tc->source = c->source;
                            tc->pos = c->pos;
                            tc->hull_yaw = c->hull_yaw;
                            tc->turret_yaw = c->turret_yaw;
                            tc->fuel_pct = c->fuel_pct;
                            tc->condition_pct = c->condition_pct;
                            tc->last_seen_ms = now_ms;
                        }
                    }
                }
                enet_packet_destroy(event.packet);
                break;

            case ENET_EVENT_TYPE_DISCONNECT:
                app->connected = false;
                printf("[NET] Disconnected from server.\n");
                break;

            default:
                break;
        }
    }

    // Отправка отчета о состоянии своего танка (30 Гц)
    if (app->connected && (now_ms - app->last_net_time >= (1000 / TICK_RATE))) {
        app->last_net_time = now_ms;
        app->client_tick++;

        uint8_t flags = 0;
        if (app->commander_exposed) flags |= STATE_FLAG_COMMANDER_EXPOSED;
        if (app->engine_running)    flags |= STATE_FLAG_ENGINE_RUNNING;
        if (app->camo_net)          flags |= STATE_FLAG_CAMO_NET_ACTIVE;

        PacketStateReport rep = {
            .type = PACKET_STATE_REPORT,
            .client_tick = app->client_tick,
            .pos = app->pos,
            .hull_yaw = app->hull_yaw,
            .turret_yaw = app->turret_yaw,
            .speed_mm_s = app->speed_mm_s,
            .state_flags = flags,
            .fuel_liters = (uint16_t)(app->fuel_ml / 1000)
        };
        enet_peer_send(app->peer, 1, enet_packet_create(&rep, sizeof(rep), ENET_PACKET_FLAG_UNSEQUENCED));
    }
}

void net_shutdown(ClientApp *app) {
    if (app->connected && app->peer) {
        enet_peer_disconnect_now(app->peer, 0);
    }
    if (app->host) {
        enet_host_destroy(app->host);
    }
    enet_deinitialize();
}
