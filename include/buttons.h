/*
 * Kainoa Yee | SWE-350 | Milestone 4 | December 13, 2026
 * Stable-state button filtering. Input bits are normalized to 1 when pressed.
 * Design reference: Milestone 1 input handling and reset requirements.
 */
#ifndef BUTTONS_H
#define BUTTONS_H

#include "config.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool stable;
    bool candidate;
    uint64_t changed_ms;
} Button;

typedef struct {
    Button keys[CONTROL_KEY_COUNT];
} Buttons;

void buttons_init(Buttons *buttons, uint32_t pressed, uint64_t now_ms);
uint32_t buttons_update(Buttons *buttons, uint32_t pressed, uint64_t now_ms);

#endif
