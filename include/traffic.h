/*
 * Kainoa Yee | SWE-350 | Milestone 4 | December 13, 2026
 * State machine interface. Design reference: Milestone 1, FR1 through FR11.
 */
#ifndef TRAFFIC_H
#define TRAFFIC_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    STATE_IDLE, STATE_ALL_RED, STATE_GREEN, STATE_YELLOW, STATE_WALK,
    STATE_CLEARANCE, STATE_EMERGENCY, STATE_FAULT, STATE_SHUTDOWN, STATE_COUNT
} TrafficState;

typedef struct {
    TrafficState state;
    uint64_t entered_ms;
    uint64_t duration_ms;
    bool pending;
    bool phase_demo;
} Traffic;

typedef struct {
    uint32_t switches;
    uint32_t key_events;
} TrafficInputs;

typedef struct {
    uint32_t leds;
    int countdown;
} TrafficOutput;

#define EVENT_STATE   (UINT32_C(1) << 0)
#define EVENT_REQUEST (UINT32_C(1) << 1)
#define EVENT_RESET   (UINT32_C(1) << 2)
#define EVENT_IGNORED (UINT32_C(1) << 3)
#define EVENT_LATE    (UINT32_C(1) << 4)

void traffic_init(Traffic *traffic, uint64_t now_ms);
uint32_t traffic_step(Traffic *traffic, const TrafficInputs *inputs, uint64_t now_ms);
TrafficOutput traffic_output(const Traffic *traffic, uint64_t now_ms);
void traffic_fault(Traffic *traffic, uint64_t now_ms);
void traffic_shutdown(Traffic *traffic, uint64_t now_ms);
const char *traffic_state_name(TrafficState state);

#endif
