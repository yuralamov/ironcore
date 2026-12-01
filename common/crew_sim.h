#ifndef IRONCORE_CREW_SIM_H
#define IRONCORE_CREW_SIM_H

#include <stdint.h>
#include <stdbool.h>
#include "game_types.h"
#include "fixed_math.h"

typedef struct {
    CrewPostState posts[POST_COUNT];
    uint8_t concussion_pct;       // Общая фугасная контузия (0..100)
    bool is_field_repairing;      // Идет ли сейчас полевой ремонт/перевязка (только при speed == 0)
    uint16_t repair_progress_ms;  // Накопленный прогресс ремонта
    uint16_t repair_target_ms;    // Требуемое время ремонта
} TankCrewState;

// Инициализация здорового экипажа на старте боя
static inline void crew_init_healthy(TankCrewState *crew) {
    for (int i = 0; i < POST_COUNT; i++) {
        crew->posts[i].health = 100;
        crew->posts[i].efficiency = 100;
        crew->posts[i].is_reassigned = false;
    }
    crew->concussion_pct = 0;
    crew->is_field_repairing = false;
    crew->repair_progress_ms = 0;
    crew->repair_target_ms = 0;
}

// Пересчет текущей эффективности каждого поста (0..100%) с учетом ранений, совмещения и контузии
static inline void crew_recalculate_efficiency(TankCrewState *crew) {
    // 1. Проверяем, кто жив (командир должен быть жив, иначе бой окончен)
    int alive_count = 0;
    int dead_non_cmd = 0;
    for (int i = 0; i < POST_COUNT; i++) {
        if (crew->posts[i].health > 0) {
            alive_count++;
        } else if (i != POST_COMMANDER) {
            dead_non_cmd++;
        }
    }

    // Если кто-то из экипажа (кроме командира) выбит, выжившие делят его функции (совмещение)
    bool has_reassignment = (dead_non_cmd > 0 && alive_count > 0);

    for (int i = 0; i < POST_COUNT; i++) {
        CrewPostState *p = &crew->posts[i];
        if (p->health == 0) {
            // Если пост выбит, но есть живые члены экипажа — включается совмещение (50% базы)
            if (has_reassignment && i != POST_COMMANDER) {
                p->is_reassigned = true;
                p->efficiency = 50;
            } else {
                p->is_reassigned = false;
                p->efficiency = 0;
            }
        } else {
            p->is_reassigned = false;
            // Базовая эффективность зависит от здоровья поста (от 40% при тяжелом ранении до 100%)
            uint32_t eff = 40 + ((uint32_t)p->health * 60) / 100;
            // Если приходится совмещать выбывшего товарища — штраф 25%
            if (has_reassignment) {
                eff = (eff * 75) / 100;
            }
            p->efficiency = (uint8_t)eff;
        }

        // Общая контузия дополнительно режет эффективность всех постов
        if (crew->concussion_pct > 0 && p->efficiency > 0) {
            uint32_t penalty = (p->efficiency * crew->concussion_pct) / 150;
            p->efficiency = (p->efficiency > penalty) ? (p->efficiency - (uint8_t)penalty) : 15;
        }
    }
}

// Применение урона и контузии по экипажу при попадании
static inline void crew_apply_hit(TankCrewState *crew, uint8_t target_post, uint8_t post_dmg, uint8_t concussion) {
    if (concussion > 0) {
        uint16_t c = (uint16_t)crew->concussion_pct + concussion;
        crew->concussion_pct = (c > 100) ? 100 : (uint8_t)c;
    }
    if (post_dmg > 0 && target_post < POST_COUNT) {
        CrewPostState *p = &crew->posts[target_post];
        p->health = (p->health > post_dmg) ? (p->health - post_dmg) : 0;
    }
    // Любое попадание сбивает текущий полевой ремонт
    crew->is_field_repairing = false;
    crew->repair_progress_ms = 0;
    crew_recalculate_efficiency(crew);
}

// Задержка реакции командира в миллисекундах (0 мс у здорового, до 1200 мс у раненого/контуженного)
static inline uint32_t crew_get_command_delay_ms(const TankCrewState *crew) {
    uint8_t cmd_eff = crew->posts[POST_COMMANDER].efficiency;
    if (cmd_eff >= 95) return 0;
    return (uint32_t)(100 - cmd_eff) * 12;
}

#endif // IRONCORE_CREW_SIM_H
