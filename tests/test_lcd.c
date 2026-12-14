/* SWE-350 | DE10 LCD phase checks. No physical I/O.
 * Validate pedestrian priority, bitmap bounds and HEX countdown alignment.
 * Run with a filename argument to export six raw 128 x 64 page buffers.
 */
#include "lcd.h"
#include "board.h"
#include "config.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define REQUIRE(expr) do { if (!(expr)) { fprintf(stderr, "LCD failed line %d\n", __LINE__); return EXIT_FAILURE; } } while (0)

/* Check every phase, including malformed pending flags. Return a test exit code. */
int main(int argc, char **argv)
{
    static const TrafficState phases[] = {STATE_GREEN, STATE_YELLOW, STATE_ALL_RED,
        STATE_WALK, STATE_CLEARANCE, STATE_EMERGENCY};
    LcdFrame frame;
    Traffic t;
    TrafficInputs input = {SW_RUN, 0};
    unsigned int i, q;
    FILE *file = argc == 2 ? fopen(argv[1], "wb") : NULL;
    REQUIRE(argc != 2 || file);
    for (i = 0; i < (unsigned int)STATE_COUNT; ++i) {
        for (q = 0; q < 2U; ++q) {
            LcdMessage m = lcd_message((TrafficState)i, q != 0);
            REQUIRE((strcmp(m.instruction, "CROSS NOW") == 0) == (i == STATE_WALK));
            lcd_render(frame, m);
            REQUIRE(memchr(frame[4], 4, LCD_WIDTH) != NULL);
        }
    }
    traffic_init(&t, 0);
    (void)traffic_step(&t, &input, 0);
    (void)traffic_step(&t, &input, 2000);
    REQUIRE(t.state == STATE_GREEN && traffic_output(&t, 2000).countdown == 10);
    input.key_events = KEY_REQUEST;
    (void)traffic_step(&t, &input, 2500);
    REQUIRE(!strcmp(lcd_message(t.state, t.pending).instruction, "WAIT"));
    input.key_events = 0;
    (void)traffic_step(&t, &input, 12000);
    (void)traffic_step(&t, &input, 15000);
    (void)traffic_step(&t, &input, 17000);
    REQUIRE(t.state == STATE_WALK && traffic_output(&t, 17000).countdown == 7);
    REQUIRE(board_encode_hex(traffic_output(&t, 17000).countdown, true) == 0x3f07);
    (void)traffic_step(&t, &input, 24000);
    REQUIRE(!strcmp(lcd_message(t.state, t.pending).instruction, "FINISH ONLY"));
    REQUIRE(traffic_output(&t, 24000).countdown == 3);
    if (file) {
        for (i = 0; i < sizeof(phases) / sizeof(phases[0]); ++i) {
            lcd_render(frame, lcd_message(phases[i], false));
            REQUIRE(fwrite(frame, sizeof(frame), 1, file) == 1);
        }
        REQUIRE(fclose(file) == 0);
    }
    puts("PASS LCD phase labels, crossing priority and HEX countdown");
    return EXIT_SUCCESS;
}
