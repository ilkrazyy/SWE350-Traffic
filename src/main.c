/*
 * Kainoa Yee | SWE-350 | Milestone 4 | December 13, 2026
 * Application loop, command-line options, and simulation console.
 * References: Milestone 1 proposal; Linux clock_gettime(2), sigaction(2), poll(2).
 * Production hardware mode reads the FPGA; simulation mode uses documented fake inputs.
 */
#include "board.h"
#include "lcd.h"
#include "board_config.h"
#include "buttons.h"
#include "config.h"
#include "logger.h"
#include "key_device.h"
#include "traffic.h"
#include <errno.h>
#include <inttypes.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    BoardOptions board;
    const char *log_path;
    uint64_t run_ms;
    bool io_check;
    bool lcd;
    bool show_map;
    bool help;
} Options;

static volatile sig_atomic_t stop_requested = 0;

/**
 * Ask the normal loop to stop; do not call stdio or touch registers in a handler.
 * signal_number is supplied by Linux. Sets the shared stop flag without doing I/O.
 */
static void request_stop(int signal_number)
{
    (void)signal_number;
    stop_requested = 1;
}

/**
 * Handle normal terminal and process termination signals with the same cleanup.
 * Returns zero on success or -1 with errno if a signal registration fails.
 */
static int install_signals(void)
{
    struct sigaction action;
    memset(&action, 0, sizeof(action));
    action.sa_handler = request_stop;
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGTERM, &action, NULL) == -1 ||
        sigaction(SIGHUP, &action, NULL) == -1) {
        return -1;
    }
    action.sa_handler = SIG_IGN;
    return sigaction(SIGPIPE, &action, NULL);
}

/**
 * Read monotonic milliseconds into an output parameter and keep errors visible.
 * Writes elapsed CLOCK_MONOTONIC time to now_ms. Returns zero or -1 on clock
 * failure.
 */
static int clock_ms(uint64_t *now_ms)
{
    struct timespec value;
    if (clock_gettime(CLOCK_MONOTONIC, &value) == -1) {
        return -1;
    }
    *now_ms = (uint64_t)value.tv_sec * MS_PER_SECOND + (uint64_t)value.tv_nsec / NS_PER_MS;
    return 0;
}

/**
 * Describe both backends without automatically accessing hardware.
 * Uses program as the invocation name. Writes help to stdout.
 */
static void print_usage(const char *program)
{
    printf("Usage: %s --simulate | --hardware --map-confirmed [options]\n", program);
    printf("  --show-map           print configured addresses and exit without I/O\n");
    printf("  --key-driver         read keys through " KEY_DEVICE_PATH " (hardware only)\n");
    printf("  --io-check           hold idle outputs and print raw input changes\n");
    printf("  --log FILE           append event history (default " DEFAULT_LOG_PATH ")\n");
    printf("  --seconds N          stop after N seconds (1 through %lu)\n", MAX_RUN_SECONDS);
    printf("  --lcd                DE10-Standard LCD phase and pedestrian prompt (preview in simulation)\n");
    printf("  --no-hex             skip HEX registers for an image without HEX PIO\n");
    printf("  --keys-active-low    use 0 for a pressed key register bit\n");
    printf("  --hex-active-low     use 0 for a lit segment\n");
    printf("  --hex-active-high    use 1 for a lit segment (standard image default)\n");
    printf("  --help               print this help\n");
}

/**
 * Validate options before a hardware mapping or output write can take place.
 * Reads argc entries from argv and fills options. Returns zero for valid input or -1
 * for a usage error.
 */
static int parse_options(int argc, char **argv, Options *options)
{
    int i;
    unsigned int modes = 0;
    memset(options, 0, sizeof(*options));
    options->board.use_hex = true;
    options->board.keys_active_high = BOARD_KEYS_ACTIVE_HIGH != 0;
    options->board.hex_active_high = BOARD_HEX_ACTIVE_HIGH != 0;
    options->log_path = DEFAULT_LOG_PATH;
    for (i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--simulate") == 0 || strcmp(argv[i], "--hardware") == 0) {
            options->board.simulate = strcmp(argv[i], "--simulate") == 0;
            ++modes;
        } else if (strcmp(argv[i], "--map-confirmed") == 0) {
            options->board.map_confirmed = true;
        } else if (strcmp(argv[i], "--key-driver") == 0) {
            options->board.use_key_driver = true;
        } else if (strcmp(argv[i], "--io-check") == 0) {
            options->io_check = true;
        } else if (strcmp(argv[i], "--show-map") == 0) {
            options->show_map = true;
        } else if (strcmp(argv[i], "--lcd") == 0) {
            options->lcd = true;
        } else if (strcmp(argv[i], "--no-hex") == 0) {
            options->board.use_hex = false;
        } else if (strcmp(argv[i], "--keys-active-low") == 0) {
            options->board.keys_active_high = false;
        } else if (strcmp(argv[i], "--hex-active-low") == 0) {
            options->board.hex_active_high = false;
        } else if (strcmp(argv[i], "--hex-active-high") == 0) {
            options->board.hex_active_high = true;
        } else if (strcmp(argv[i], "--help") == 0) {
            options->help = true;
        } else if (strcmp(argv[i], "--log") == 0 && i + 1 < argc) {
            options->log_path = argv[++i];
        } else if (strcmp(argv[i], "--seconds") == 0 && i + 1 < argc) {
            char *end;
            unsigned long seconds;
            const char *value = argv[++i];
            errno = 0;
            if (*value < '0' || *value > '9') {
                return -1;
            }
            seconds = strtoul(value, &end, DECIMAL_RADIX);
            if (errno != 0 || *end != '\0' || seconds == 0 || seconds > MAX_RUN_SECONDS) {
                return -1;
            }
            options->run_ms = (uint64_t)seconds * MS_PER_SECOND;
        } else {
            return -1;
        }
    }
    if (options->help || options->show_map) {
        return 0;
    }
    if (modes != 1 || (options->board.simulate && options->board.use_key_driver) ||
        (!options->board.simulate && !options->board.map_confirmed)) {
        return -1;
    }
    return 0;
}

/**
 * List the fake controls; physical board mode does not consume these commands.
 * Takes no input and writes the list of simulated controls to stdout.
 */
static void print_simulation_help(void)
{
    printf("SIMULATION INPUT STUB: these commands supply fake switch and button values.\n");
    printf("Commands: run, stop, request, reset, demo on, demo off,\n");
    printf("          emergency on, emergency off, status, help, quit\n");
}

/**
 * Apply one line to the fake controls and use the real state machine afterward.
 * Applies line to board at now_ms. Sets quit or show_status when requested.
 */
static void simulation_command(Board *board, const char *line, uint64_t now_ms,
                               bool *quit, bool *show_status)
{
    if (strcmp(line, "run") == 0) {
        board_sim_set_switch(board, SW_RUN, true);
    } else if (strcmp(line, "stop") == 0) {
        board_sim_set_switch(board, SW_RUN, false);
    } else if (strcmp(line, "request") == 0) {
        board_sim_press(board, KEY_REQUEST, now_ms);
    } else if (strcmp(line, "reset") == 0) {
        board_sim_press(board, KEY_RESET, now_ms);
    } else if (strcmp(line, "demo on") == 0 || strcmp(line, "demo off") == 0) {
        board_sim_set_switch(board, SW_DEMO, strcmp(line, "demo on") == 0);
    } else if (strcmp(line, "emergency on") == 0 || strcmp(line, "emergency off") == 0) {
        board_sim_set_switch(board, SW_EMERGENCY, strcmp(line, "emergency on") == 0);
    } else if (strcmp(line, "status") == 0) {
        *show_status = true;
    } else if (strcmp(line, "quit") == 0) {
        *quit = true;
    } else if (strcmp(line, "help") == 0) {
        print_simulation_help();
    } else if (*line != '\0') {
        printf("Unknown simulation command. Type help.\n");
    }
}

/**
 * Read available bytes only, so a partial input line never blocks the timer.
 * Updates board at now_ms and flags quit or show_status. Returns zero for idle or
 * progress and -1 on I/O error.
 */
static int poll_simulation_console(Board *board, uint64_t now_ms, bool *quit,
                                    bool *show_status)
{
    static char line[CONSOLE_LINE_SIZE];
    static size_t used = 0;
    static bool too_long = false;
    struct pollfd input = {STDIN_FILENO, POLLIN, 0};
    char buffer[CONSOLE_LINE_SIZE];
    ssize_t count;
    ssize_t i;
    int ready = poll(&input, 1, 0);
    if (ready == -1) {
        return errno == EINTR ? 0 : -1;
    }
    if (ready == 0) {
        return 0;
    }
    if ((input.revents & (POLLIN | POLLHUP)) == 0) {
        errno = EIO;
        return -1;
    }
    count = read(STDIN_FILENO, buffer, sizeof(buffer));
    if (count == 0) {
        *quit = true;
        return 0;
    }
    if (count < 0) {
        return errno == EINTR ? 0 : -1;
    }
    for (i = 0; i < count; ++i) {
        if (buffer[i] == '\n') {
            if (!too_long) {
                line[used] = '\0';
                simulation_command(board, line, now_ms, quit, show_status);
            } else {
                printf("Simulation command is too long.\n");
            }
            used = 0;
            too_long = false;
        } else if (buffer[i] != '\r' && !too_long) {
            if (used + 1 < sizeof(line)) {
                line[used++] = buffer[i];
            } else {
                too_long = true;
            }
        }
    }
    return 0;
}

/**
 * Show the same semantic outputs that are sent to the FPGA registers.
 * Formats the current traffic state and output snapshot without changing either one.
 */
static void print_status(const Traffic *traffic, const TrafficOutput *output)
{
    printf("STATUS %-10s LEDR=0x%03" PRIx32 " countdown=%d phase=%s pending=%u\n",
           traffic_state_name(traffic->state), output->leds, output->countdown,
           traffic->phase_demo ? "DEMO" : "NORMAL", traffic->pending ? 1u : 0u);
}

/**
 * Record each reason for a change without writing a CSV line on every poll.
 * Sends each bit in events to logger with the matching traffic snapshot, switches
 * and now_ms timestamp.
 */
static void record_events(Logger *logger, uint32_t events, const Traffic *traffic,
                          uint32_t switches, uint64_t now_ms)
{
    if ((events & EVENT_REQUEST) != 0) logger_event(logger, "REQUEST", traffic, switches, now_ms);
    if ((events & EVENT_RESET) != 0) logger_event(logger, "RESET", traffic, switches, now_ms);
    if ((events & EVENT_IGNORED) != 0) logger_event(logger, "REQUEST_IGNORED", traffic, switches, now_ms);
    if ((events & EVENT_LATE) != 0) logger_event(logger, "LATE_TRANSITION", traffic, switches, now_ms);
    if ((events & EVENT_STATE) != 0) logger_event(logger, "STATE", traffic, switches, now_ms);
}

/**
 * Run one input and output loop, then leave the documented shutdown pattern.
 * Parses argc and argv. Returns EXIT_SUCCESS for a clean exit, USAGE_ERROR for bad
 * arguments or EXIT_FAILURE on a runtime error.
 */
int main(int argc, char **argv)
{
    Options options;
    Board board;
    Buttons buttons;
    Traffic traffic;
    Logger logger;
    BoardInputs input = {0, 0, 0};
    BoardInputs previous_input = {UINT32_MAX, UINT32_MAX, UINT32_MAX};
    TrafficOutput output;
    uint64_t now_ms;
    uint64_t started_ms;
    bool quit = false;
    int result = EXIT_SUCCESS;
    const char *failure = NULL;

    setvbuf(stdout, NULL, _IOLBF, 0);
    if (parse_options(argc, argv, &options) != 0) {
        fprintf(stderr, "Invalid options. Hardware mode requires --map-confirmed; --key-driver requires hardware mode.\n");
        print_usage(argv[0]);
        return USAGE_ERROR;
    }
    if (options.help) {
        print_usage(argv[0]);
        return EXIT_SUCCESS;
    }
    if (options.show_map) {
        board_print_map();
        return EXIT_SUCCESS;
    }
    if (install_signals() == -1 || clock_ms(&now_ms) == -1) {
        perror("Application startup");
        return EXIT_FAILURE;
    }
    started_ms = now_ms;
    traffic_init(&traffic, now_ms);
    (void)logger_open(&logger, options.log_path, options.board.simulate, now_ms);
    if (board_open(&board, &options.board) == -1) {
        perror(options.board.use_key_driver ? "Opening " KEY_DEVICE_PATH " or FPGA mapping" : "Board mapping");
        traffic_fault(&traffic, now_ms);
        logger_event(&logger, "MAP_ERROR", &traffic, 0, now_ms);
        (void)logger_close(&logger);
        return EXIT_FAILURE;
    }

    printf("DE10 Traffic Signal Simulator Release 3 | %s\n",
           options.board.simulate ? "SIMULATION - NO PHYSICAL I/O" : "HARDWARE - ARM HPS");
    printf("Keys register: active-%s; HEX register: active-%s; HEX output: %s\n",
           options.board.keys_active_high ? "high" : "low",
           options.board.hex_active_high ? "high" : "low", options.board.use_hex ? "enabled" : "disabled");
    if (options.board.simulate) {
        print_simulation_help();
    } else {
        printf("Key source: %s\n", options.board.use_key_driver ? KEY_DEVICE_PATH : "memory-mapped KEY PIO");
    }
    if (options.io_check) printf("I/O CHECK: keeping idle outputs. Move SW0-SW2 and press KEY0/KEY1.\n");
    // Apply the idle output before reading any controls, then seed debounce.
    output = traffic_output(&traffic, now_ms);
    (void)board_write(&board, &output);
    if (options.lcd && lcd_start(board.memory_fd, options.board.simulate) != 0)
        perror("LCD unavailable, continuing with LED and HEX");
    lcd_update(&traffic);
    if (board_read(&board, now_ms, &input) == -1) {
        failure = "INPUT_ERROR";
    } else {
        buttons_init(&buttons, input.pressed, now_ms);
        logger_event(&logger, "START", &traffic, input.switches, now_ms);
    }

    while (failure == NULL && !stop_requested && !quit) {
        bool show_status = false;
        struct timespec delay = {0, (long)(POLL_MS * NS_PER_MS)};
        if (clock_ms(&now_ms) == -1) {
            failure = "CLOCK_ERROR";
            break;
        }
        if (options.run_ms != 0 && now_ms - started_ms >= options.run_ms) break;
        if (options.board.simulate &&
            poll_simulation_console(&board, now_ms, &quit, &show_status) == -1) {
            failure = "CONSOLE_ERROR";
            break;
        }
        if (quit || stop_requested) break;
        if (board_read(&board, now_ms, &input) == -1) {
            failure = "INPUT_ERROR";
            break;
        }
        if (options.io_check) {
            if (input.switches != previous_input.switches || input.raw_keys != previous_input.raw_keys) {
                printf("RAW switches=0x%03" PRIx32 " keys=0x%x normalized_pressed=0x%x\n",
                       input.switches, input.raw_keys, input.pressed);
                // Preserve the raw inputs that previously appeared only on screen.
                logger_raw(&logger, now_ms, input.switches, input.raw_keys, input.pressed, &output);
                previous_input = input;
            }
        } else {
            TrafficInputs normalized;
            uint32_t events;
            normalized.switches = input.switches;
            normalized.key_events = buttons_update(&buttons, input.pressed, now_ms);
            events = traffic_step(&traffic, &normalized, now_ms);
            output = traffic_output(&traffic, now_ms);
            if (board_write(&board, &output)) show_status = true;
            lcd_update(&traffic);
            record_events(&logger, events, &traffic, input.switches, now_ms);
            if (traffic.state == STATE_FAULT) {
                failure = "STATE_ERROR";
                break;
            }
        }
        if (show_status) print_status(&traffic, &output);
        if (nanosleep(&delay, NULL) == -1 && errno != EINTR) {
            failure = "SLEEP_ERROR";
            break;
        }
    }

    if (failure != NULL) {
        perror(failure);
        traffic_fault(&traffic, now_ms);
        result = EXIT_FAILURE;
    } else {
        traffic_shutdown(&traffic, now_ms);
    }
    output = traffic_output(&traffic, now_ms);
    (void)board_write(&board, &output);
    logger_event(&logger, failure ? failure : "SHUTDOWN", &traffic, input.switches, now_ms);
    lcd_stop();
    if (board_close(&board) == -1) {
        perror("Board cleanup");
        result = EXIT_FAILURE;
    }
    if (logger_close(&logger) != 0) fprintf(stderr, "CSV close failed.\n");
    return result;
}
