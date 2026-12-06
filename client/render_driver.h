/**
 * @file render_driver.h
 * @brief Абстрактный интерфейс графического драйвера клиента (2D планшет / 3D симулятор).
 */

#ifndef IRONCORE_RENDER_DRIVER_H
#define IRONCORE_RENDER_DRIVER_H

#include <stdint.h>
#include "client_state.h"

/** @brief Режимы отображения поля боя */
typedef enum {
    VIEW_MODE_2D_BOARD = 0, // Классический 2D тактический планшет
    VIEW_MODE_3D_WORLD = 1  // 3D-вид от камер командира, наводчика и 3-го лица
} RenderViewMode;

/** @brief Типы камер в 3D-режиме */
typedef enum {
    CAM_3D_THIRD_PERSON = 0, // Вид от 3-го лица по направлению башни (F1)
    CAM_3D_COMMANDER    = 1, // Камера командира: в башенке или в открытом люке (F2)
    CAM_3D_GUNNER_SIGHT = 2  // Прицел наводчика с баллистической сеткой (F3)
} Camera3DMode;

void render_driver_init(ClientApp *app);
void render_driver_draw_battle(ClientApp *app, uint32_t now_ms);
void render_driver_shutdown(void);

#endif // IRONCORE_RENDER_DRIVER_H
