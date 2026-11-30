#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <signal.h>
#include <enet/enet.h>
#include "../common/protocol.h"
#include "../common/fixed_math.h"

static volatile bool is_running = true;

void handle_sigint(int sig) {
    (void)sig;
    is_running = false;
}

// Запуск: ./ironcore_client [IP] [X_m] [Y_m] [Turret_deg] [Exposed_0_or_1]
int main(int argc, char **argv) {
    signal(SIGINT, handle_sigint);

    const char *server_ip = (argc > 1) ? argv[1] : SERVER_DEFAULT_IP;
    int32_t start_x_m = (argc > 2) ? atoi(argv[2]) : 0;
    int32_t start_y_m = (argc > 3) ? atoi(argv[3]) : 0;
    int32_t turret_deg = (argc > 4) ? atoi(argv[4]) : 0;
    bool exposed = (argc > 5) ? (atoi(argv[5]) != 0) : false;

    if (enet_initialize() != 0) return EXIT_FAILURE;

    ENetHost *client = enet_host_create(NULL, 1, 2, 0, 0);
    if (!client) {
        enet_deinitialize();
        return EXIT_FAILURE;
    }

    ENetAddress address = {0};
    enet_address_set_host(&address, server_ip);
    address.port = SERVER_PORT;

    printf("[CLIENT] Connecting to %s:%d (Pos: %d,%d m | Yaw: %d deg | Exposed: %d)...\n",
           server_ip, SERVER_PORT, start_x_m, start_y_m, turret_deg, exposed);

    ENetPeer *peer = enet_host_connect(client, &address, 2, 0);
    if (!peer) {
        enet_host_destroy(client);
        enet_deinitialize();
        return EXIT_FAILURE;
    }

    ENetEvent event;
    bool connected = false;
    uint8_t my_id = 255;
    uint8_t my_team = 0;
    uint32_t client_tick = 0;
    uint32_t last_report_time = 0;
    uint32_t last_print_time = 0;

    while (is_running) {
        while (enet_host_service(client, &event, 10) > 0) {
            switch (event.type) {
                case ENET_EVENT_TYPE_CONNECT:
                    printf("[CLIENT] Connected!\n");
                    connected = true;
                    break;

                case ENET_EVENT_TYPE_RECEIVE:
                    if (event.packet->dataLength >= 1) {
                        uint8_t type = event.packet->data[0];

                        if (type == PACKET_WELCOME && event.packet->dataLength == sizeof(PacketWelcome)) {
                            PacketWelcome *w = (PacketWelcome *)event.packet->data;
                            my_id = w->player_id;
                            my_team = w->team_id;
                            printf("[CLIENT] Welcome! ID: %u | Team: %u | Seed: 0x%X\n",
                                   my_id, my_team, w->battle_seed);
                        } else if (type == PACKET_INTEL_UPDATE && event.packet->dataLength >= 6) {
                            PacketIntelUpdate *intel = (PacketIntelUpdate *)event.packet->data;
                            uint32_t now = enet_time_get();
                            if (now - last_print_time >= 1000) {
                                last_print_time = now;
                                printf("[INTEL Tick %u] Contacts: %u\n", intel->server_tick, intel->contact_count);
                                for (uint8_t i = 0; i < intel->contact_count; i++) {
                                    IntelContact *c = &intel->contacts[i];
                                    const char *rel = (c->team_id == my_team) ? "ALLY" : "ENEMY";
                                    const char *src = (c->source == CONTACT_DIRECT_VISION) ? "VISION" : "RADIO";
                                    printf("  -> [%s] ID:%u via %s at (%d, %d) m\n",
                                           rel, c->player_id, src, c->pos.x / METER_MM, c->pos.y / METER_MM);
                                }
                            }
                        }
                    }
                    enet_packet_destroy(event.packet);
                    break;

                case ENET_EVENT_TYPE_DISCONNECT:
                    printf("[CLIENT] Disconnected.\n");
                    connected = false;
                    is_running = false;
                    break;

                default: break;
            }
        }

        uint32_t now = enet_time_get();
        if (connected && (now - last_report_time >= (1000 / TICK_RATE))) {
            last_report_time = now;
            client_tick++;

            PacketStateReport rep = {
                .type = PACKET_STATE_REPORT,
                .client_tick = client_tick,
                .pos = { .x = start_x_m * METER_MM, .y = start_y_m * METER_MM },
                .hull_yaw = deg_to_angle(turret_deg),
                .turret_yaw = deg_to_angle(turret_deg),
                .speed_mm_s = 0,
                .state_flags = exposed ? STATE_FLAG_COMMANDER_EXPOSED : 0,
                .fuel_liters = 460
            };
            enet_peer_send(peer, 1, enet_packet_create(&rep, sizeof(rep), ENET_PACKET_FLAG_UNSEQUENCED));
        }
    }

    if (connected) enet_peer_disconnect_now(peer, 0);
    enet_host_destroy(client);
    enet_deinitialize();
    printf("[CLIENT] Exited cleanly.\n");
    return EXIT_SUCCESS;
}
