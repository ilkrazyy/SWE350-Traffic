/*
 * Kainoa Yee | SWE-350 | Milestone 4 | December 13, 2026
 * Timed traffic and pedestrian states from the Milestone 1 proposal.
 * This module uses supplied time and inputs, so tests need no physical board.
 */
#include "traffic.h"
#include "config.h"

/**
 * Return the full duration selected when a timed phase begins.
 * Selects the duration for state using demo speed. Returns milliseconds or zero for
 * an untimed state.
 */
static uint64_t phase_duration(TrafficState state, bool demo)
{
    switch (state) {
    case STATE_ALL_RED: return demo ? ALL_RED_DEMO_MS : ALL_RED_NORMAL_MS;
    case STATE_GREEN: return demo ? GREEN_DEMO_MS : GREEN_NORMAL_MS;
    case STATE_YELLOW: return demo ? YELLOW_DEMO_MS : YELLOW_NORMAL_MS;
    case STATE_WALK: return demo ? WALK_DEMO_MS : WALK_NORMAL_MS;
    case STATE_CLEARANCE: return demo ? CLEARANCE_DEMO_MS : CLEARANCE_NORMAL_MS;
    default: return 0;
    }
}

/**
 * Enter one state and start its own timer instead of skipping overdue phases.
 * Updates traffic with state, demo speed and the now_ms phase start. WALK consumes
 * the pending request.
 */
static void enter_state(Traffic *traffic, TrafficState state, bool demo, uint64_t now_ms)
{
    traffic->state = state;
    traffic->entered_ms = now_ms;
    traffic->phase_demo = demo;
    traffic->duration_ms = phase_duration(state, demo);
    if (state == STATE_WALK) {
        traffic->pending = false; // The stored request is now being served.
    }
}

/**
 * Start with vehicle red and do not walk, even if SW0 is already on.
 * Resets traffic at now_ms to an idle state with an empty request queue.
 */
void traffic_init(Traffic *traffic, uint64_t now_ms)
{
    traffic->pending = false;
    enter_state(traffic, STATE_IDLE, false, now_ms);
}

/**
 * Apply overrides, latch a request, then advance at most one timed phase.
 * Updates traffic using inputs at now_ms. Returns the combined EVENT flags or zero
 * if no event occurred.
 */
uint32_t traffic_step(Traffic *traffic, const TrafficInputs *inputs, uint64_t now_ms)
{
    uint32_t events = 0;
    bool demo = (inputs->switches & SW_DEMO) != 0;
    TrafficState next;

    if ((unsigned int)traffic->state >= (unsigned int)STATE_COUNT) {
        traffic_fault(traffic, now_ms);
        return EVENT_STATE;
    }
    if (traffic->state == STATE_FAULT || traffic->state == STATE_SHUTDOWN) {
        return 0;
    }

    // Emergency wins over stop, reset, and pedestrian requests.
    if ((inputs->switches & SW_EMERGENCY) != 0) {
        traffic->pending = false;
        if (traffic->state != STATE_EMERGENCY) {
            enter_state(traffic, STATE_EMERGENCY, demo, now_ms);
            events |= EVENT_STATE;
        }
        return events;
    }
    if ((inputs->switches & SW_RUN) == 0) {
        traffic->pending = false;
        if (traffic->state != STATE_IDLE) {
            enter_state(traffic, STATE_IDLE, demo, now_ms);
            events |= EVENT_STATE;
        }
        return events;
    }
    if ((inputs->key_events & KEY_RESET) != 0 || traffic->state == STATE_IDLE ||
        traffic->state == STATE_EMERGENCY) {
        traffic->pending = false;
        enter_state(traffic, STATE_ALL_RED, demo, now_ms);
        return EVENT_STATE | (((inputs->key_events & KEY_RESET) != 0) ? EVENT_RESET : 0);
    }

    // A request can only be stored before the walk interval begins.
    if ((inputs->key_events & KEY_REQUEST) != 0) {
        if ((traffic->state == STATE_GREEN || traffic->state == STATE_YELLOW ||
             traffic->state == STATE_ALL_RED) && !traffic->pending) {
            traffic->pending = true;
            events |= EVENT_REQUEST;
        } else {
            events |= EVENT_IGNORED;
        }
    }

    if (traffic->duration_ms == 0 || now_ms < traffic->entered_ms ||
        now_ms - traffic->entered_ms < traffic->duration_ms) {
        return events;
    }
    if (now_ms - traffic->entered_ms - traffic->duration_ms > TIMING_TOLERANCE_MS) {
        events |= EVENT_LATE;
    }
    switch (traffic->state) {
    case STATE_ALL_RED: next = traffic->pending ? STATE_WALK : STATE_GREEN; break;
    case STATE_GREEN: next = STATE_YELLOW; break;
    case STATE_YELLOW: next = STATE_ALL_RED; break;
    case STATE_WALK: next = STATE_CLEARANCE; break;
    case STATE_CLEARANCE: next = STATE_GREEN; break;
    default: next = STATE_FAULT; break;
    }
    enter_state(traffic, next, demo, now_ms);
    return events | EVENT_STATE;
}

/**
 * Build a complete LED pattern and a countdown rounded up to whole seconds.
 * Reads traffic at now_ms. Returns LED bits and a countdown in seconds or a display
 * sentinel.
 */
TrafficOutput traffic_output(const Traffic *traffic, uint64_t now_ms)
{
    TrafficOutput output = {LED_RED | LED_DONT_WALK, COUNTDOWN_DASHES};
    uint64_t elapsed = now_ms >= traffic->entered_ms ? now_ms - traffic->entered_ms : 0;
    uint64_t remaining = elapsed < traffic->duration_ms ? traffic->duration_ms - elapsed : 0;

    switch (traffic->state) {
    case STATE_GREEN: output.leds = LED_GREEN | LED_DONT_WALK; break;
    case STATE_YELLOW: output.leds = LED_YELLOW | LED_DONT_WALK; break;
    case STATE_WALK: output.leds = LED_RED | LED_WALK; break;
    case STATE_EMERGENCY: output.leds |= LED_ALERT; break;
    case STATE_FAULT: output.leds |= LED_ALERT; output.countdown = COUNTDOWN_BLANK; break;
    case STATE_SHUTDOWN: output.countdown = COUNTDOWN_BLANK; break;
    case STATE_IDLE: case STATE_ALL_RED: case STATE_CLEARANCE: break;
    default: output.leds |= LED_ALERT; output.countdown = COUNTDOWN_BLANK; break;
    }
    if (traffic->pending && (traffic->state == STATE_GREEN || traffic->state == STATE_YELLOW ||
                             traffic->state == STATE_ALL_RED)) {
        output.leds |= LED_PENDING;
    }
    if (traffic->duration_ms != 0) {
        output.countdown = (int)((remaining + MS_PER_SECOND - 1) / MS_PER_SECOND);
    }
    return output;
}

/**
 * Hold the alert pattern after a detected application failure.
 * Clears pending traffic requests and latches the fault pattern at now_ms.
 */
void traffic_fault(Traffic *traffic, uint64_t now_ms)
{
    traffic->pending = false;
    enter_state(traffic, STATE_FAULT, false, now_ms);
}

/**
 * Leave red and do not walk on, and request a blank countdown before unmapping.
 * Clears traffic requests and enters the shutdown state at now_ms.
 */
void traffic_shutdown(Traffic *traffic, uint64_t now_ms)
{
    traffic->pending = false;
    enter_state(traffic, STATE_SHUTDOWN, false, now_ms);
}

/**
 * Give the terminal and CSV log the same readable state names.
 * Returns a static label for state, or INVALID for an out-of-range enumeration.
 */
const char *traffic_state_name(TrafficState state)
{
    static const char *const names[STATE_COUNT] = {
        "IDLE", "ALL_RED", "GREEN", "YELLOW", "WALK", "CLEARANCE",
        "EMERGENCY", "FAULT", "SHUTDOWN"
    };
    return (unsigned int)state < (unsigned int)STATE_COUNT ? names[state] : "INVALID";
}
