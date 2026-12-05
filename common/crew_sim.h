/**
 * @file crew_sim.h
 * @brief Модель экипажа танка: посты, здоровье, контузия и взаимозаменяемость.
 */

#ifndef IRONCORE_CREW_SIM_H
#define IRONCORE_CREW_SIM_H

#include <stdint.h>
#include <stdbool.h>

/** @brief Боевые посты экипажа */
typedef enum {
    POST_COMMANDER = 0, // Командир (обзор, координация, целеуказание)
    POST_GUNNER    = 1, // Наводчик (скорость наведения орудия и точность)
    POST_LOADER    = 2, // Заряжающий (скорость перезарядки орудия)
    POST_DRIVER    = 3, // Механик-водитель (разгон, маневренность, проходимость)
    POST_COUNT     = 4
} CrewPostId;

/** @brief Состояние отдельного члена экипажа */
typedef struct {
    uint8_t health;     // Здоровье (0 = выведен из строя, 100 = здоров)
    uint8_t efficiency; // Итоговая боеспособность поста (0..100%)
} CrewMemberState;

/** @brief Состояние всего экипажа машины */
typedef struct {
    CrewMemberState posts[POST_COUNT];
    uint8_t concussion_pct;      // Общая контузия экипажа (0..100%)
    bool is_field_repairing;     // Идет ли полевой ремонт / перевязка (клавиша H)
    uint32_t repair_progress_ms;
    uint32_t repair_target_ms;
} TankCrewState;

/** @brief Инициализация полностью здорового экипажа */
static inline void crew_init_healthy(TankCrewState *c) {
    for (int i = 0; i < POST_COUNT; i++) {
        c->posts[i].health = 100;
        c->posts[i].efficiency = 100;
    }
    c->concussion_pct = 0;
    c->is_field_repairing = false;
    c->repair_progress_ms = 0;
    c->repair_target_ms = 0;
}

/** @brief Пересчет эффективности постов с учетом ранений, контузии и дублирования функций */
static inline void crew_recalculate_efficiency(TankCrewState *c) {
    uint8_t conc_penalty = (c->concussion_pct * 60) / 100;

    for (int i = 0; i < POST_COUNT; i++) {
        if (c->posts[i].health == 0) {
            // Если наводчик или заряжающий выбит, командир или соседний член экипажа подменяет его с штрафом
            bool has_backup = (c->posts[POST_COMMANDER].health > 20);
            c->posts[i].efficiency = (i != POST_COMMANDER && has_backup) ? 45 : 15;
        } else {
            int32_t eff = (int32_t)c->posts[i].health - (int32_t)conc_penalty;
            if (eff < 20) eff = 20;
            c->posts[i].efficiency = (uint8_t)eff;
        }
    }
}

/** @brief Применить урон по посту экипажа и контузию от ударной волны */
static inline void crew_apply_hit(TankCrewState *c, uint8_t post_id, uint8_t dmg, uint8_t concussion) {
    if (post_id < POST_COUNT && dmg > 0) {
        c->posts[post_id].health = (c->posts[post_id].health > dmg) ? (c->posts[post_id].health - dmg) : 0;
    }
    if (concussion > 0) {
        uint16_t nc = c->concussion_pct + concussion;
        c->concussion_pct = (nc > 100) ? 100 : (uint8_t)nc;
    }
    crew_recalculate_efficiency(c);
}

/** @brief Постепенное восстановление от контузии со временем (тик симуляции) */
static inline void crew_tick_recovery(TankCrewState *c, uint32_t dt_ms) {
    static uint32_t accum_ms = 0;
    accum_ms += dt_ms;
    if (accum_ms >= 1000) {
        uint32_t sec = accum_ms / 1000;
        accum_ms %= 1000;
        if (c->concussion_pct > 0) {
            uint8_t heal = (uint8_t)(sec * 4);
            c->concussion_pct = (c->concussion_pct > heal) ? (c->concussion_pct - heal) : 0;
            crew_recalculate_efficiency(c);
        }
    }
}

#endif // IRONCORE_CREW_SIM_H
