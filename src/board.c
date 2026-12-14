/*
 * Kainoa Yee | SWE-350 | Milestone 4 | December 13, 2026
 * Memory-mapped FPGA I/O plus an explicit host simulation input stub.
 * References: fpga/DE10_Standard_Computer.dts and Linux mmap(2).
 */
#include "board.h"
#include "board_config.h"
#include "config.h"
#include "key_device.h"
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

/**
 * Check alignment and bounds before creating any register pointers.
 * Returns true only when every configured register fits in the mapped window and is
 * word aligned.
 */
static bool map_is_valid(void)
{
    const uint32_t offsets[] = {BOARD_LEDR_OFFSET, BOARD_HEX_LOW_OFFSET,
        BOARD_HEX_HIGH_OFFSET, BOARD_SWITCH_OFFSET, BOARD_KEY_OFFSET};
    size_t i;
    for (i = 0; i < sizeof(offsets) / sizeof(offsets[0]); ++i) {
        if (offsets[i] % sizeof(uint32_t) != 0 ||
            (uint64_t)offsets[i] + sizeof(uint32_t) > BOARD_MAP_SPAN) {
            return false;
        }
    }
    return true;
}

/**
 * Open the selected FPGA window only after the operator confirms the configured image map.
 * Initializes board from options. Returns zero on success or -1 with errno after
 * releasing partial allocations.
 */
int board_open(Board *board, const BoardOptions *options)
{
    long page_size;
    unsigned char *base;
    int saved_errno;
    memset(board, 0, sizeof(*board));
    board->memory_fd = -1;
    board->key_fd = -1;
    board->options = *options;
    if (options->simulate) {
        return 0; // Simulation never opens /dev/mem.
    }
    if (!options->map_confirmed || !map_is_valid()) {
        errno = EINVAL;
        return -1;
    }
    // A bootloader may leave no firmware property. Reject a known mismatch.
    {
        FILE *live = fopen(BOARD_FIRMWARE_PATH, "rb");
        if (live != NULL) {
            char image[FIRMWARE_NAME_SIZE] = {0};
            size_t bytes = fread(image, 1, sizeof(image) - 1, live);
            fclose(live);
            if (bytes == 0 || strcmp(image, BOARD_IMAGE) != 0) {
                fprintf(stderr, "FPGA mismatch: expected %s, found %s\n", BOARD_IMAGE, image);
                errno = EINVAL;
                return -1;
            }
        } else if (errno != ENOENT) {
            return -1;
        }
    }
    page_size = sysconf(_SC_PAGESIZE);
    if (page_size <= 0 || BOARD_PHYSICAL_BASE % (uint64_t)page_size != 0) {
        errno = EINVAL;
        return -1;
    }
    // Open the requested driver first. Missing driver support aborts startup.
    if (options->use_key_driver) {
        board->key_fd = open(KEY_DEVICE_PATH, O_RDONLY | O_CLOEXEC);
        if (board->key_fd == -1) {
            return -1;
        }
    }
    board->mapping_length = BOARD_MAP_SPAN;
    board->memory_fd = open("/dev/mem", O_RDWR | O_SYNC);
    if (board->memory_fd == -1) {
        goto open_failed;
    }
    board->mapping = mmap(NULL, board->mapping_length, PROT_READ | PROT_WRITE,
                          MAP_SHARED, board->memory_fd, (off_t)BOARD_PHYSICAL_BASE);
    if (board->mapping == MAP_FAILED) {
        board->mapping = NULL;
        goto open_failed;
    }
    base = board->mapping;
    board->leds = (volatile uint32_t *)(base + BOARD_LEDR_OFFSET);
    board->switches = (volatile uint32_t *)(base + BOARD_SWITCH_OFFSET);
    if (!options->use_key_driver) {
        board->keys = (volatile uint32_t *)(base + BOARD_KEY_OFFSET);
    }
    if (options->use_hex) {
        board->hex_low = (volatile uint32_t *)(base + BOARD_HEX_LOW_OFFSET);
        board->hex_high = (volatile uint32_t *)(base + BOARD_HEX_HIGH_OFFSET);
    }
    return 0;

open_failed:
    saved_errno = errno;
    (void)board_close(board);
    errno = saved_errno;
    return -1;
}

/**
 * SIMULATION STUB: return synthetic inputs, never physical board measurements.
 * Pseudocode: release expired fake key pulses; copy fake switches and key bits;
 * convert the fake pressed bits to the configured raw polarity; return them.
 * This function is selected only by --simulate. The hardware path is separate.
 * Uses board pulse deadlines and now_ms. Returns a by-value snapshot with the
 * selected electrical polarity.
 */
static BoardInputs read_simulated_inputs(Board *board, uint64_t now_ms)
{
    BoardInputs input;
    unsigned int i;
    for (i = 0; i < CONTROL_KEY_COUNT; ++i) {
        if (now_ms >= board->sim_release_ms[i]) {
            board->sim_pressed &= ~(UINT32_C(1) << i);
        }
    }
    input.switches = board->sim_switches;
    input.pressed = board->sim_pressed;
    input.raw_keys = board->options.keys_active_high ? input.pressed :
        (~input.pressed & KEY_ALL_MASK);
    return input;
}

/**
 * Read one snapshot and normalize the raw key bits using the selected polarity.
 * Samples board at now_ms into input. Returns zero on success or -1 on a failed or
 * short device read.
 */
int board_read(Board *board, uint64_t now_ms, BoardInputs *input)
{
    if (board->options.simulate) {
        *input = read_simulated_inputs(board, now_ms);
        return 0;
    }

    if (board->options.use_key_driver) {
        unsigned char sample;
        ssize_t count;

        // The character driver returns one raw register byte per read.
        do {
            count = read(board->key_fd, &sample, sizeof(sample));
        } while (count == -1 && errno == EINTR);
        if (count != sizeof(sample)) {
            if (count >= 0) errno = EIO;
            return -1;
        }
        input->raw_keys = sample & KEY_ALL_MASK;
    } else {
        input->raw_keys = *board->keys & KEY_ALL_MASK;
    }
    input->switches = *board->switches & SWITCH_MASK;
    input->pressed = board->options.keys_active_high ? input->raw_keys :
        (~input->raw_keys & KEY_ALL_MASK);
    return 0;
}

/**
 * Look up the seven segments for one digit, then apply register polarity.
 * Converts digit using active_high polarity. Returns a seven-bit mask or the blank
 * pattern for an invalid digit.
 */
uint32_t board_encode_digit(unsigned int digit, bool active_high)
{
    static const uint32_t digits[DECIMAL_RADIX] = HEX_DIGIT_PATTERNS;
    uint32_t pattern = digit < DECIMAL_RADIX ? digits[digit] : 0;
    return active_high ? pattern : (~pattern & HEX_SEGMENT_MASK);
}

/**
 * Pack HEX3 through HEX0; only the two rightmost digits display a countdown.
 * Encodes countdown using active_high polarity. Returns a four-byte word with two
 * blank upper digits.
 */
uint32_t board_encode_hex(int countdown, bool active_high)
{
    uint32_t blank = active_high ? 0 : HEX_SEGMENT_MASK;
    uint32_t ones = blank;
    uint32_t tens = blank;
    if (countdown == COUNTDOWN_DASHES) {
        ones = active_high ? HEX_DASH_PATTERN : (~HEX_DASH_PATTERN & HEX_SEGMENT_MASK);
        tens = ones;
    } else if (countdown >= 0 && countdown <= HEX_DIGIT_MAX) {
        ones = board_encode_digit((unsigned int)countdown % DECIMAL_RADIX, active_high);
        tens = board_encode_digit((unsigned int)countdown / DECIMAL_RADIX, active_high);
    }
    return (blank << HEX_THOUSANDS_SHIFT) | (blank << HEX_HUNDREDS_SHIFT) | (tens << HEX_TENS_SHIFT) | ones;
}

/**
 * Write complete output words only when the visible output has changed.
 * Sends output to board. Returns false when the cached pattern is unchanged, true
 * when the cache was updated.
 */
bool board_write(Board *board, const TrafficOutput *output)
{
    uint32_t blank = board->options.hex_active_high ? 0 : HEX_SEGMENT_MASK;
    if (board->output_valid && board->last_output.leds == output->leds &&
        board->last_output.countdown == output->countdown) {
        return false;
    }
    if (!board->options.simulate) {
        *board->leds = output->leds & LED_ALL_MASK;
        if (board->options.use_hex) {
            *board->hex_low = board_encode_hex(output->countdown, board->options.hex_active_high);
            *board->hex_high = (blank << HEX_TENS_SHIFT) | blank;
        }
    }
    board->last_output = *output;
    board->output_valid = true;
    return true;
}

/**
 * Release only resources that were opened successfully.
 * Invalidates board handles and pointers. Returns zero on success or -1 if any close
 * or unmap fails.
 */
int board_close(Board *board)
{
    int result = 0;
    if (board->mapping != NULL) {
        if (munmap(board->mapping, board->mapping_length) == -1) {
            result = -1;
        }
        board->mapping = NULL;
    }
    if (board->memory_fd != -1) {
        if (close(board->memory_fd) == -1) {
            result = -1;
        }
        board->memory_fd = -1;
    }
    if (board->key_fd != -1) {
        if (close(board->key_fd) == -1) result = -1;
        board->key_fd = -1;
    }
    board->leds = NULL;
    board->switches = NULL;
    board->keys = NULL;
    board->hex_low = NULL;
    board->hex_high = NULL;
    return result;
}

/**
 * Change fake switch values only in the explicit simulation backend.
 * If board is simulated, set or clear switch bits selected by mask according to
 * enabled.
 */
void board_sim_set_switch(Board *board, uint32_t mask, bool enabled)
{
    if (board->options.simulate) {
        if (enabled) {
            board->sim_switches |= mask & SWITCH_MASK;
        } else {
            board->sim_switches &= ~(mask & SWITCH_MASK);
        }
    }
}

/**
 * Schedule a fake button pulse long enough to pass the normal debounce filter.
 * If board is simulated, schedule each key in mask for release at now_ms plus
 * SIM_PRESS_MS.
 */
void board_sim_press(Board *board, uint32_t mask, uint64_t now_ms)
{
    unsigned int i;
    if (!board->options.simulate) {
        return;
    }
    for (i = 0; i < CONTROL_KEY_COUNT; ++i) {
        if ((mask & (UINT32_C(1) << i)) != 0) {
            board->sim_pressed |= UINT32_C(1) << i;
            board->sim_release_ms[i] = now_ms + SIM_PRESS_MS;
        }
    }
}

/**
 * Print the configured addresses without opening or writing physical memory.
 * Takes no arguments. Prints compiled addresses without opening the hardware.
 */
void board_print_map(void)
{
    printf("Map: " BOARD_IMAGE " FPGA overlay register layout\n");
    printf("  LEDR     0x%08" PRIx64 "\n", (uint64_t)(BOARD_PHYSICAL_BASE + BOARD_LEDR_OFFSET));
    printf("  HEX3-0   0x%08" PRIx64 "\n", (uint64_t)(BOARD_PHYSICAL_BASE + BOARD_HEX_LOW_OFFSET));
    printf("  HEX5-4   0x%08" PRIx64 "\n", (uint64_t)(BOARD_PHYSICAL_BASE + BOARD_HEX_HIGH_OFFSET));
    printf("  SWITCHES 0x%08" PRIx64 "\n", (uint64_t)(BOARD_PHYSICAL_BASE + BOARD_SWITCH_OFFSET));
    printf("  KEYS     0x%08" PRIx64 "\n", (uint64_t)(BOARD_PHYSICAL_BASE + BOARD_KEY_OFFSET));
}
