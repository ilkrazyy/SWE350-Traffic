/*
 * Kainoa Yee | SWE-350 | Milestone 4 | December 13, 2026
 * Console and CSV event history. Design reference: Milestone 1 FR10.
 */
#ifndef LOGGER_H
#define LOGGER_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "traffic.h"

typedef struct {
    FILE *file;
    uint64_t started_ms;
    bool simulate;
    bool file_failed;
} Logger;

int logger_open(Logger *logger, const char *path, bool simulate, uint64_t now_ms);
void logger_event(Logger *logger, const char *event, const Traffic *traffic,
                  uint32_t switches, uint64_t now_ms);
#define CSV_HEADER "elapsed_ms,mode,event,state,switches,leds,countdown,demo,pending,raw_keys,normalized_pressed\n"
void logger_raw(Logger *logger, uint64_t now_ms, uint32_t switches, uint32_t keys,
                uint32_t pressed, const TrafficOutput *output);
int logger_close(Logger *logger);

#endif
