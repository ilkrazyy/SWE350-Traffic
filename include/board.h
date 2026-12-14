/*
 * Kainoa Yee | SWE-350 | Milestone 4 | December 13, 2026
 * Hardware mapping and the explicitly selected simulation input stub.
 * References: Intel DE10-Standard Computer manual; Linux mmap(2).
 */
#ifndef BOARD_H
#define BOARD_H

#include "config.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "traffic.h"

typedef struct {
    uint32_t switches;
    uint32_t raw_keys;
    uint32_t pressed;
} BoardInputs;

typedef struct {
    bool simulate;
    bool map_confirmed;
    bool use_hex;
    bool keys_active_high;
    bool hex_active_high;
    bool use_key_driver;
} BoardOptions;

typedef struct {
    int memory_fd;
    int key_fd;
    void *mapping;
    size_t mapping_length;
    volatile uint32_t *leds;
    volatile uint32_t *switches;
    volatile uint32_t *keys;
    volatile uint32_t *hex_low;
    volatile uint32_t *hex_high;
    BoardOptions options;
    uint32_t sim_switches;
    uint32_t sim_pressed;
    uint64_t sim_release_ms[CONTROL_KEY_COUNT];
    bool output_valid;
    TrafficOutput last_output;
} Board;

int board_open(Board *board, const BoardOptions *options);
int board_read(Board *board, uint64_t now_ms, BoardInputs *input);
bool board_write(Board *board, const TrafficOutput *output);
int board_close(Board *board);
void board_sim_set_switch(Board *board, uint32_t mask, bool enabled);
void board_sim_press(Board *board, uint32_t mask, uint64_t now_ms);
uint32_t board_encode_digit(unsigned int digit, bool active_high);
uint32_t board_encode_hex(int countdown, bool active_high);
void board_print_map(void);

#endif
