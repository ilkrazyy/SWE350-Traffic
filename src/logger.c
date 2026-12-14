/*
 * Kainoa Yee | SWE-350 | Milestone 4 | December 13, 2026
 * Console and CSV logging with an explicit simulation or hardware label.
 * Design reference: Milestone 1 FR10. Uses standard C stdio file functions.
 */
#include "logger.h"
#include "config.h"
#include <errno.h>
#include <inttypes.h>
#include <string.h>

/**
 * Disable a failed CSV stream while preserving console output.
 * Closes the failed stream in logger and sets its failure flag. Console output
 * remains available.
 */
static void disable_file(Logger *logger)
{
    int saved_errno = errno;
    fprintf(stderr, "CSV logging disabled: %s\n", strerror(saved_errno ? saved_errno : EIO));
    if (logger->file != NULL) {
        fclose(logger->file);
        logger->file = NULL;
    }
    logger->file_failed = true;
}

/**
 * Open an append-only history and add a header when the file is empty.
 * Opens path in logger with simulate mode and now_ms origin. Returns zero or -1 if
 * only console logging is available.
 */
int logger_open(Logger *logger, const char *path, bool simulate, uint64_t now_ms)
{
    long length;
    memset(logger, 0, sizeof(*logger));
    logger->started_ms = now_ms;
    logger->simulate = simulate;
    logger->file = fopen(path, "a+");
    if (logger->file == NULL) {
        disable_file(logger);
        return -1;
    }
    if (fseek(logger->file, 0, SEEK_END) != 0 || (length = ftell(logger->file)) < 0) {
        disable_file(logger);
        return -1;
    }
    // Keep earlier nine-column logs intact when a filename is reused.
    if (length > 0) {
        char header[sizeof(CSV_HEADER)];
        rewind(logger->file);
        if (!fgets(header, sizeof(header), logger->file) || strcmp(header, CSV_HEADER) ||
            fseek(logger->file, 0, SEEK_END) != 0) {
            fprintf(stderr, "Incompatible CSV. Choose a new --log filename.\n");
            errno = EINVAL;
            disable_file(logger);
            return -1;
        }
    }
    if (length == 0 && (fputs(CSV_HEADER, logger->file) == EOF || fflush(logger->file) != 0)) {
        disable_file(logger);
        return -1;
    }
    return 0;
}

/**
 * Save a bounded event record; continuous countdown updates are not file events.
 * Writes event, traffic and switches to logger using elapsed time derived from
 * now_ms.
 */
void logger_event(Logger *logger, const char *event, const Traffic *traffic,
                  uint32_t switches, uint64_t now_ms)
{
    TrafficOutput output = traffic_output(traffic, now_ms);
    uint64_t elapsed = now_ms >= logger->started_ms ? now_ms - logger->started_ms : 0;
    const char *mode = logger->simulate ? "SIMULATION" : "HARDWARE";
    printf("[%s %6" PRIu64 " ms] %-16s %-10s SW=0x%03" PRIx32
           " LED=0x%03" PRIx32 " time=%d pending=%u\n", mode, elapsed, event,
           traffic_state_name(traffic->state), switches, output.leds, output.countdown,
           traffic->pending ? 1u : 0u);
    if (logger->file != NULL &&
        (fprintf(logger->file, "%" PRIu64 ",%s,%s,%s,0x%03" PRIx32 ",0x%03" PRIx32
                 ",%d,%u,%u,,\n", elapsed, mode, event, traffic_state_name(traffic->state),
                 switches, output.leds, output.countdown, traffic->phase_demo ? 1u : 0u,
                 traffic->pending ? 1u : 0u) < 0 || fflush(logger->file) != 0)) {
        disable_file(logger);
    }
}

/**
 * Close the history and report a late flush failure to the caller.
 * Closes the stream in logger. Returns zero if closed or absent, and the fclose
 * error code on failure.
 */
int logger_close(Logger *logger)
{
    int result = 0;
    if (logger->file != NULL) {
        result = fclose(logger->file);
        logger->file = NULL;
        if (result != 0) {
            logger->file_failed = true;
        }
    }
    return result;
}

/**
 * Store a changed I/O snapshot with the same column count as a state event.
 * Saves switches, keys, pressed and output at now_ms to logger. Disables the stream
 * if writing fails.
 */
void logger_raw(Logger *logger, uint64_t now_ms, uint32_t switches, uint32_t keys,
                uint32_t pressed, const TrafficOutput *output)
{
    // Diagnostic mode holds idle outputs. Raw key fields apply only to these rows.
    if (logger->file && (fprintf(logger->file, "%" PRIu64 ",%s,RAW,IDLE,0x%03" PRIx32
            ",0x%03" PRIx32 ",%d,0,0,0x%" PRIx32 ",0x%" PRIx32 "\n",
            now_ms - logger->started_ms, logger->simulate ? "SIMULATION" : "HARDWARE",
            switches, output->leds, output->countdown, keys, pressed) < 0 ||
            fflush(logger->file) != 0))
        disable_file(logger);
}
