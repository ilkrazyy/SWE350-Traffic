/*
 * Kainoa Yee | SWE-350 | Milestone 4 | December 13, 2026
 * One press event after 30 ms of stable input; holding a button adds no events.
 * Design reference: Milestone 1 application logic design.
 */
#include "buttons.h"
#include "config.h"

/**
 * Seed the current level so a button held during startup is not a new press.
 * Seeds buttons from the normalized pressed mask at now_ms. Held keys must first be
 * released.
 */
void buttons_init(Buttons *buttons, uint32_t pressed, uint64_t now_ms)
{
    unsigned int i;
    for (i = 0; i < CONTROL_KEY_COUNT; ++i) {
        buttons->keys[i].stable = (pressed & (UINT32_C(1) << i)) != 0;
        buttons->keys[i].candidate = buttons->keys[i].stable;
        buttons->keys[i].changed_ms = now_ms;
    }
}

/**
 * Filter each button separately and return only newly accepted press edges.
 * Updates buttons using pressed at now_ms. Returns a bit mask of newly stable
 * presses only.
 */
uint32_t buttons_update(Buttons *buttons, uint32_t pressed, uint64_t now_ms)
{
    uint32_t events = 0;
    unsigned int i;
    for (i = 0; i < CONTROL_KEY_COUNT; ++i) {
        Button *button = &buttons->keys[i];
        bool level = (pressed & (UINT32_C(1) << i)) != 0;
        if (level != button->candidate) {
            button->candidate = level;
            button->changed_ms = now_ms;
        } else if (level != button->stable && now_ms >= button->changed_ms &&
                   now_ms - button->changed_ms >= DEBOUNCE_MS) {
            button->stable = level;
            if (level) {
                events |= UINT32_C(1) << i; // Release edges only rearm the next press.
            }
        }
    }
    return events;
}
