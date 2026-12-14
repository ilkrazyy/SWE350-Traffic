/*
 * Kainoa Yee | SWE-350 | Milestone 4 | December 13, 2026
 * Deterministic host tests. Times and register words here are simulated inputs.
 * References: Milestone 1 acceptance criteria and the release test plan.
 */
#include "board.h"
#include "board_config.h"
#include "buttons.h"
#include "config.h"
#include "logger.h"
#include "traffic.h"
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static unsigned int failures = 0;
static unsigned int checks = 0;
static unsigned int groups = 0;

/* Report failures without depending on assert or a particular build mode. */
static void check(bool condition, const char *expression, int line)
{
    ++checks;
    if (!condition) {
        ++failures;
        fprintf(stderr, "FAIL line %d: %s\n", line, expression);
    }
}
#define CHECK(expression) check((expression), #expression, __LINE__)

/* Supply already debounced input events directly to the state machine. */
static uint32_t step(Traffic *traffic, uint32_t switches, uint32_t keys, uint64_t now)
{
    TrafficInputs inputs = {switches, keys};
    return traffic_step(traffic, &inputs, now);
}

/* Start a normal green phase at time 2000 for several boundary tests. */
static Traffic green_start(void)
{
    Traffic traffic;
    traffic_init(&traffic, 0);
    (void)step(&traffic, SW_RUN, 0, 0);
    (void)step(&traffic, SW_RUN, 0, 2000);
    return traffic;
}

/* Verify the initial physical-output meanings and idle display. */
static void startup(void)
{
    Traffic t;
    TrafficOutput out;
    traffic_init(&t, 0);
    out = traffic_output(&t, 0);
    CHECK(t.state == STATE_IDLE && !t.pending);
    CHECK(out.leds == (LED_RED | LED_DONT_WALK));
    CHECK(out.countdown == COUNTDOWN_DASHES);
}

/* Check both sides of the enable and all-red time boundary. */
static void enable_boundary(void)
{
    Traffic t;
    traffic_init(&t, 0);
    CHECK((step(&t, SW_RUN, 0, 10) & EVENT_STATE) != 0);
    CHECK(t.state == STATE_ALL_RED && t.duration_ms == 2000);
    (void)step(&t, SW_RUN, 0, 2009);
    CHECK(t.state == STATE_ALL_RED);
    (void)step(&t, SW_RUN, 0, 2010);
    CHECK(t.state == STATE_GREEN && t.duration_ms == 10000);
}

/* Follow a complete normal cycle with no stored pedestrian request. */
static void normal_cycle(void)
{
    Traffic t = green_start();
    (void)step(&t, SW_RUN, 0, 11999); CHECK(t.state == STATE_GREEN);
    (void)step(&t, SW_RUN, 0, 12000); CHECK(t.state == STATE_YELLOW);
    (void)step(&t, SW_RUN, 0, 14999); CHECK(t.state == STATE_YELLOW);
    (void)step(&t, SW_RUN, 0, 15000); CHECK(t.state == STATE_ALL_RED);
    (void)step(&t, SW_RUN, 0, 17000); CHECK(t.state == STATE_GREEN);
}

/* A new request waits through the rest of green and yellow. */
static void request_waits(void)
{
    Traffic t = green_start();
    CHECK((step(&t, SW_RUN, KEY_REQUEST, 3000) & EVENT_REQUEST) != 0);
    CHECK(t.pending && t.state == STATE_GREEN);
    CHECK((traffic_output(&t, 3000).leds & LED_PENDING) != 0);
    (void)step(&t, SW_RUN, 0, 12000);
    CHECK(t.state == STATE_YELLOW && t.pending);
    (void)step(&t, SW_RUN, 0, 15000);
    CHECK(t.state == STATE_ALL_RED && t.pending);
    (void)step(&t, SW_RUN, 0, 17000);
    CHECK(t.state == STATE_WALK && !t.pending);
}

/* Repeated presses cannot enqueue several crossings. */
static void duplicate_request(void)
{
    Traffic t = green_start();
    (void)step(&t, SW_RUN, KEY_REQUEST, 3000);
    CHECK((step(&t, SW_RUN, KEY_REQUEST, 4000) & EVENT_IGNORED) != 0);
    CHECK(t.pending);
}

/* Process a request at the all-red deadline before making the branch decision. */
static void red_deadline_request(void)
{
    Traffic t;
    traffic_init(&t, 0);
    (void)step(&t, SW_RUN, 0, 0);
    (void)step(&t, SW_RUN, KEY_REQUEST, 2000);
    CHECK(t.state == STATE_WALK && !t.pending);
}

/* Hold red throughout both pedestrian intervals and return to green afterward. */
static void crossing_cycle(void)
{
    Traffic t;
    traffic_init(&t, 0);
    (void)step(&t, SW_RUN, 0, 0);
    (void)step(&t, SW_RUN, KEY_REQUEST, 500);
    (void)step(&t, SW_RUN, 0, 2000);
    CHECK(traffic_output(&t, 2000).leds == (LED_RED | LED_WALK));
    (void)step(&t, SW_RUN, 0, 8999); CHECK(t.state == STATE_WALK);
    (void)step(&t, SW_RUN, 0, 9000); CHECK(t.state == STATE_CLEARANCE);
    CHECK(traffic_output(&t, 9000).leds == (LED_RED | LED_DONT_WALK));
    (void)step(&t, SW_RUN, 0, 12000); CHECK(t.state == STATE_GREEN);
}

/* Ignore new presses while a crossing is already being served. */
static void crossing_press_ignored(void)
{
    Traffic t;
    traffic_init(&t, 0);
    t.state = STATE_WALK; t.duration_ms = 7000;
    CHECK((step(&t, SW_RUN, KEY_REQUEST, 100) & EVENT_IGNORED) != 0);
    CHECK(!t.pending);
    t.state = STATE_CLEARANCE; t.duration_ms = 3000;
    CHECK((step(&t, SW_RUN, KEY_REQUEST, 200) & EVENT_IGNORED) != 0);
    CHECK(!t.pending);
}

/* Check emergency priority from every ordinary phase, including pending work. */
static void emergency_all_states(void)
{
    int state;
    for (state = STATE_IDLE; state <= STATE_CLEARANCE; ++state) {
        Traffic t;
        TrafficOutput out;
        traffic_init(&t, 0); t.state = (TrafficState)state; t.pending = true;
        (void)step(&t, SW_EMERGENCY, KEY_RESET | KEY_REQUEST, 10);
        out = traffic_output(&t, 10);
        CHECK(t.state == STATE_EMERGENCY && !t.pending);
        CHECK(out.leds == (LED_RED | LED_DONT_WALK | LED_ALERT));
        CHECK(out.countdown == COUNTDOWN_DASHES);
    }
}

/* Restart through all red after emergency, or remain stopped when SW0 is off. */
static void emergency_release(void)
{
    Traffic t = green_start();
    (void)step(&t, SW_RUN | SW_EMERGENCY, 0, 3000);
    (void)step(&t, SW_RUN | SW_EMERGENCY, KEY_RESET, 10000);
    CHECK(t.state == STATE_EMERGENCY);
    (void)step(&t, SW_RUN, 0, 10010);
    CHECK(t.state == STATE_ALL_RED && t.entered_ms == 10010);
    (void)step(&t, SW_EMERGENCY, 0, 11000);
    (void)step(&t, 0, 0, 11010);
    CHECK(t.state == STATE_IDLE);
}

/* Stop clears requests and removes every moving or walk output. */
static void stop_all_states(void)
{
    int state;
    for (state = STATE_IDLE; state <= STATE_CLEARANCE; ++state) {
        Traffic t;
        traffic_init(&t, 0); t.state = (TrafficState)state; t.pending = true;
        (void)step(&t, 0, KEY_RESET | KEY_REQUEST, 10);
        CHECK(t.state == STATE_IDLE && !t.pending);
        CHECK(traffic_output(&t, 10).leds == (LED_RED | LED_DONT_WALK));
    }
}

/* Reset in enabled operation always begins a complete new all-red interval. */
static void reset_all_states(void)
{
    int state;
    for (state = STATE_ALL_RED; state <= STATE_CLEARANCE; ++state) {
        Traffic t;
        traffic_init(&t, 0); t.state = (TrafficState)state; t.pending = true;
        CHECK((step(&t, SW_RUN, KEY_RESET, 100) & EVENT_RESET) != 0);
        CHECK(t.state == STATE_ALL_RED && !t.pending && t.entered_ms == 100);
    }
}

/* Reset takes priority when both button events arrive together. */
static void reset_beats_request(void)
{
    Traffic t = green_start();
    uint32_t events = step(&t, SW_RUN, KEY_RESET | KEY_REQUEST, 3000);
    CHECK((events & EVENT_RESET) != 0 && (events & EVENT_REQUEST) == 0);
    CHECK(!t.pending && t.state == STATE_ALL_RED);
}

/* A speed switch changes the next phase rather than cutting the current phase. */
static void demo_at_entry(void)
{
    Traffic t;
    traffic_init(&t, 0);
    (void)step(&t, SW_RUN, 0, 0);
    (void)step(&t, SW_RUN | SW_DEMO, 0, 1000);
    CHECK(t.duration_ms == 2000 && !t.phase_demo);
    (void)step(&t, SW_RUN | SW_DEMO, 0, 2000);
    CHECK(t.state == STATE_GREEN && t.duration_ms == 2000 && t.phase_demo);
    (void)step(&t, SW_RUN, 0, 2500);
    CHECK(t.duration_ms == 2000 && t.phase_demo);
    (void)step(&t, SW_RUN, 0, 4000);
    CHECK(t.state == STATE_YELLOW && t.duration_ms == 3000 && !t.phase_demo);
}

/* Check the ceiling rule at exact and fractional second boundaries. */
static void countdown_rounding(void)
{
    Traffic t = green_start();
    CHECK(traffic_output(&t, 2000).countdown == 10);
    CHECK(traffic_output(&t, 2001).countdown == 10);
    CHECK(traffic_output(&t, 3000).countdown == 9);
    CHECK(traffic_output(&t, 11999).countdown == 1);
    CHECK(traffic_output(&t, 12000).countdown == 0);
}

/* A late wake-up advances once and gives the next phase its complete interval. */
static void late_poll(void)
{
    Traffic t = green_start();
    CHECK((step(&t, SW_RUN, 0, 1000000) & EVENT_LATE) != 0);
    CHECK(t.state == STATE_YELLOW && t.entered_ms == 1000000);
    (void)step(&t, SW_RUN, 0, 1000000); CHECK(t.state == STATE_YELLOW);
    (void)step(&t, SW_RUN, 0, 1002999); CHECK(t.state == STATE_YELLOW);
}

/* Keep elapsed-time arithmetic correct after the 32-bit millisecond range. */
static void long_running_time(void)
{
    Traffic t;
    uint64_t base = UINT64_C(5000000000);
    traffic_init(&t, base);
    (void)step(&t, SW_RUN, 0, base);
    (void)step(&t, SW_RUN, 0, base + 2000);
    CHECK(t.state == STATE_GREEN);
    CHECK(traffic_output(&t, base + 3000).countdown == 9);
}

/* Terminal error and shutdown states cannot be restarted by input switches. */
static void terminal_states(void)
{
    Traffic t = green_start();
    traffic_fault(&t, 3000);
    (void)step(&t, SW_RUN, KEY_RESET, 4000);
    CHECK(t.state == STATE_FAULT);
    CHECK(traffic_output(&t, 4000).countdown == COUNTDOWN_BLANK);
    traffic_shutdown(&t, 5000);
    (void)step(&t, SW_RUN | SW_EMERGENCY, KEY_RESET, 6000);
    CHECK(t.state == STATE_SHUTDOWN);
    CHECK(traffic_output(&t, 6000).leds == (LED_RED | LED_DONT_WALK));
    t.state = (TrafficState)999;
    (void)step(&t, SW_RUN, 0, 7000);
    CHECK(t.state == STATE_FAULT);
}

/* Reject bouncing edges and produce just one event while a key remains held. */
static void debounce_and_hold(void)
{
    Buttons b;
    buttons_init(&b, 0, 0);
    CHECK(buttons_update(&b, KEY_REQUEST, 10) == 0);
    CHECK(buttons_update(&b, 0, 20) == 0);
    CHECK(buttons_update(&b, KEY_REQUEST, 25) == 0);
    CHECK(buttons_update(&b, KEY_REQUEST, 54) == 0);
    CHECK(buttons_update(&b, KEY_REQUEST, 55) == KEY_REQUEST);
    CHECK(buttons_update(&b, KEY_REQUEST, 500) == 0);
    CHECK(buttons_update(&b, 0, 510) == 0);
    CHECK(buttons_update(&b, 0, 540) == 0);
    CHECK(buttons_update(&b, KEY_REQUEST | KEY_RESET, 550) == 0);
    CHECK(buttons_update(&b, KEY_REQUEST | KEY_RESET, 580) == (KEY_REQUEST | KEY_RESET));
}

/* A key already held during initialization must be released before reuse. */
static void held_on_startup(void)
{
    Buttons b;
    buttons_init(&b, KEY_REQUEST, 0);
    CHECK(buttons_update(&b, KEY_REQUEST, 100) == 0);
    (void)buttons_update(&b, 0, 110);
    (void)buttons_update(&b, 0, 140);
    (void)buttons_update(&b, KEY_REQUEST, 150);
    CHECK(buttons_update(&b, KEY_REQUEST, 180) == KEY_REQUEST);
}

/* Check the documented fake-input stub and automatic release of a fake press. */
static void simulation_stub(void)
{
    Board b;
    BoardInputs input;
    BoardOptions options = {.simulate = true, .use_hex = true,
                            .keys_active_high = true, .hex_active_high = true};
    CHECK(board_open(&b, &options) == 0 && b.mapping == NULL && b.memory_fd == -1);
    board_sim_set_switch(&b, SW_RUN | SW_DEMO, true);
    board_sim_press(&b, KEY_REQUEST, 10);
    CHECK(board_read(&b, 50, &input) == 0 && input.pressed == KEY_REQUEST);
    CHECK(board_read(&b, 110, &input) == 0 && input.pressed == 0);
    CHECK(board_read(&b, 110, &input) == 0 && input.switches == (SW_RUN | SW_DEMO));
    board_sim_set_switch(&b, SW_RUN, false);
    CHECK(board_read(&b, 120, &input) == 0 && input.switches == SW_DEMO);
    CHECK(board_close(&b) == 0 && board_close(&b) == 0);
}

/* Verify packing, dashes, blanking, and the alternate segment polarity. */
static void segment_encoding(void)
{
    CHECK(board_encode_digit(0, true) == 0x3f);
    CHECK(board_encode_digit(1, true) == 0x06);
    CHECK(board_encode_digit(8, true) == 0x7f);
    CHECK(board_encode_digit(20, true) == 0);
    CHECK(board_encode_digit(0, false) == 0x40);
    CHECK(board_encode_hex(10, true) == 0x063f);
    CHECK(board_encode_hex(COUNTDOWN_DASHES, true) == 0x4040);
    CHECK(board_encode_hex(COUNTDOWN_BLANK, true) == 0);
    CHECK(board_encode_hex(COUNTDOWN_BLANK, false) == 0x7f7f7f7f);
    CHECK(board_encode_hex(100, true) == 0);
}

/* Use ordinary stack words as fake registers to check read and write encoding. */
static void fake_registers(void)
{
    Board b;
    BoardInputs input;
    uint32_t leds = 0, switches = SW_RUN, keys = KEY_REQUEST;
    uint32_t hex_low = UINT32_MAX, hex_high = UINT32_MAX;
    TrafficOutput out = {LED_RED | LED_WALK, 7};
    memset(&b, 0, sizeof(b));
    b.memory_fd = -1; b.options.use_hex = true;
    b.options.hex_active_high = true; b.options.keys_active_high = true;
    b.leds = &leds; b.switches = &switches; b.keys = &keys;
    b.hex_low = &hex_low; b.hex_high = &hex_high;
    CHECK(board_read(&b, 0, &input) == 0 && input.pressed == KEY_REQUEST);
    CHECK(board_read(&b, 0, &input) == 0 && input.switches == SW_RUN);
    CHECK(board_write(&b, &out));
    CHECK(leds == (LED_RED | LED_WALK) && hex_low == 0x3f07 && hex_high == 0);
    CHECK(!board_write(&b, &out));
    b.options.use_hex = false; out.countdown = 5;
    CHECK(board_write(&b, &out) && hex_low == 0x3f07);
    b.options.keys_active_high = false; keys = 0x0e;
    CHECK(board_read(&b, 0, &input) == 0 && input.pressed == KEY_REQUEST);
}

/* Exercise the snapshot ABI with a pipe and an ordinary word for the switch PIO. */
static void driver_snapshots(void)
{
    const unsigned char samples[] = {0xf1, 0x02, 0x0d};
    uint32_t switches = SW_RUN | SW_DEMO;
    int stream[2];
    Board b = {.memory_fd = -1, .key_fd = -1, .switches = &switches,
               .options = {.use_key_driver = true, .keys_active_high = true}};
    BoardInputs input;

    if (pipe(stream) == -1) {
        CHECK(false);
        return;
    }
    b.key_fd = stream[0];
    CHECK(write(stream[1], samples, sizeof(samples)) == sizeof(samples));
    CHECK(close(stream[1]) == 0);
    CHECK(board_read(&b, 0, &input) == 0 &&
          input.switches == (SW_RUN | SW_DEMO) &&
          input.raw_keys == KEY_REQUEST && input.pressed == KEY_REQUEST);
    CHECK(board_read(&b, 10, &input) == 0 && input.pressed == KEY_RESET);
    b.options.keys_active_high = false;
    CHECK(board_read(&b, 20, &input) == 0 && input.raw_keys == 0x0d &&
          input.pressed == KEY_RESET);
    CHECK(board_read(&b, 30, &input) == -1 && errno == EIO);
    CHECK(board_close(&b) == 0 && b.key_fd == -1);
    CHECK(board_close(&b) == 0);
    CHECK(board_read(&b, 40, &input) == -1 && errno == EBADF);
}

/* Refuse unconfirmed hardware use without trying to open /dev/mem. */
static void hardware_gate(void)
{
    Board b;
    BoardOptions options = {.use_hex = true, .keys_active_high = true, .hex_active_high = true};
    errno = 0;
    CHECK(board_open(&b, &options) == -1 && errno == EINVAL);
    CHECK(b.memory_fd == -1 && b.mapping == NULL);
    CHECK(board_close(&b) == 0);
}

/* Write an actual temporary CSV and check its header, mode, and shutdown row. */
static void csv_history(void)
{
    char path[] = "/tmp/de10_history_XXXXXX";
    char content[2048];
    int fd = mkstemp(path);
    FILE *file;
    Logger logger;
    Traffic t;
    size_t length;
    CHECK(fd != -1);
    if (fd == -1) return;
    close(fd);
    traffic_init(&t, 100);
    CHECK(logger_open(&logger, path, true, 100) == 0);
    logger_event(&logger, "START", &t, 0, 100);
    traffic_shutdown(&t, 200);
    logger_event(&logger, "SHUTDOWN", &t, 0, 200);
    CHECK(logger_close(&logger) == 0);
    file = fopen(path, "r"); CHECK(file != NULL);
    if (file != NULL) {
        length = fread(content, 1, sizeof(content) - 1, file); content[length] = '\0';
        CHECK(strstr(content, "elapsed_ms,mode,event,state") != NULL);
        CHECK(strstr(content, "SIMULATION,START,IDLE") != NULL);
        CHECK(strstr(content, "100,SIMULATION,SHUTDOWN,SHUTDOWN,0x000,0x044,-2") != NULL);
        fclose(file);
    }
    unlink(path);
}

/* A missing parent directory disables CSV output without disabling the engine. */
static void csv_failure(void)
{
    Logger logger;
    Traffic t;
    char directory[] = "/tmp/de10_missing_XXXXXX";
    char path[256];
    char *created = mkdtemp(directory);
    CHECK(created != NULL);
    if (created == NULL) return;
    snprintf(path, sizeof(path), "%s/missing/log.csv", directory);
    CHECK(logger_open(&logger, path, true, 0) == -1);
    CHECK(logger.file == NULL && logger.file_failed);
    traffic_init(&t, 0);
    logger_event(&logger, "START", &t, 0, 0);
    CHECK(logger_close(&logger) == 0);
    rmdir(directory);
}

/* Check output invariants over many deterministic combinations of inputs. */
static void mixed_input_invariants(void)
{
    Traffic t;
    uint32_t random_state = 123456789u;
    uint64_t now;
    traffic_init(&t, 0);
    for (now = 0; now < UINT64_C(1000000); now += 10) {
        TrafficOutput out;
        uint32_t sw;
        random_state = random_state * UINT32_C(1664525) + UINT32_C(1013904223);
        sw = ((random_state >> 20) & 7u) | SW_RUN;
        (void)step(&t, sw, (random_state >> 8) & KEY_USED_MASK, now);
        out = traffic_output(&t, now);
        CHECK((out.leds & LED_GREEN) == 0 || (out.leds & (LED_YELLOW | LED_RED | LED_WALK)) == 0);
        CHECK((out.leds & LED_YELLOW) == 0 || (out.leds & (LED_GREEN | LED_RED | LED_WALK)) == 0);
        CHECK((out.leds & LED_WALK) == 0 || (out.leds & LED_RED) != 0);
        CHECK(((out.leds & LED_DONT_WALK) == 0) == (t.state == STATE_WALK));
        CHECK(out.countdown >= COUNTDOWN_DASHES && out.countdown <= 10);
    }
}

/* Run one named group and print a compact result for the submission evidence. */
static void run(const char *name, void (*test)(void))
{
    unsigned int before = failures;
    ++groups;
    test();
    printf("%s %02u %s\n", before == failures ? "PASS" : "FAIL", groups, name);
}

/* Execute deterministic tests without accessing real FPGA memory. */
int main(void)
{
    run("Startup outputs", startup);
    run("Enable and timer boundary", enable_boundary);
    run("Normal cycle", normal_cycle);
    run("Request waits for red", request_waits);
    run("Duplicate request", duplicate_request);
    run("Request at red deadline", red_deadline_request);
    run("Walk and clearance", crossing_cycle);
    run("Presses during crossing", crossing_press_ignored);
    run("Emergency from every phase", emergency_all_states);
    run("Emergency release", emergency_release);
    run("Stop from every phase", stop_all_states);
    run("Reset from every phase", reset_all_states);
    run("Simultaneous reset and request", reset_beats_request);
    run("Demo sampled on phase entry", demo_at_entry);
    run("Countdown rounding", countdown_rounding);
    run("Late loop keeps full next phase", late_poll);
    run("Long-running clock", long_running_time);
    run("Fault and shutdown", terminal_states);
    run("Debounce and held buttons", debounce_and_hold);
    run("Held button on startup", held_on_startup);
    run("Simulation input stub", simulation_stub);
    run("Seven-segment packing", segment_encoding);
    run("Fake register integration", fake_registers);
    run("Driver snapshot ABI and failures", driver_snapshots);
    run("Hardware confirmation gate", hardware_gate);
    run("CSV history", csv_history);
    run("CSV failure fallback", csv_failure);
    run("Mixed-input output invariants", mixed_input_invariants);
    printf("SUMMARY: %u groups, %u checks, %u failures. HOST TESTS; no physical board used.\n",
           groups, checks, failures);
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
