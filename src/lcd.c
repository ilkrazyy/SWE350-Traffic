/* Kainoa Yee | SWE-350 | Milestone 4
 * DE10-Standard LCD renderer and optional Linux HPS adapter.
 * References: FPGA Academy DE10-Standard ARM Computer, sections 4.5 and 9.7,
 * fpga/reference/address_map_arm.h, Linux mmap(2). No FPGA overlay changes.
 */
#include "lcd.h"
#include "lcd_config.h"
#include <errno.h>
#include <glob.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

// Each row is a five-bit bitmap. A blank is represented by a space.
static const uint8_t alphabet[][GLYPH_HEIGHT] = {
    {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},
    {30,17,17,17,17,17,30},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},
    {14,17,16,23,17,17,15},{17,17,17,31,17,17,17},{31,4,4,4,4,4,31},
    {7,2,2,2,2,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
    {17,27,21,21,17,17,17},{17,25,25,21,19,19,17},{14,17,17,17,17,17,14},
    {30,17,17,30,16,16,16},{14,17,17,17,21,18,13},{30,17,17,30,20,18,17},
    {15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},
    {17,17,17,17,17,10,4},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},
    {17,17,10,4,4,4,4},{31,1,2,4,8,16,31}
};

/* Translate state and pending into two lines. Only WALK permits a new crossing. */
LcdMessage lcd_message(TrafficState state, bool pending)
{
    LcdMessage m = {"STOP", "DO NOT WALK", TITLE_SCALE};
    switch (state) {
    case STATE_GREEN: m.title = "GREEN"; break;
    case STATE_YELLOW: m.title = "YELLOW"; break;
    case STATE_ALL_RED: m.title = "RED"; break;
    case STATE_WALK: m.title = "WALK"; m.instruction = "CROSS NOW"; break;
    case STATE_CLEARANCE: m.title = "RED"; m.instruction = "FINISH ONLY"; break;
    case STATE_EMERGENCY: m.title = "EMERGENCY"; m.scale = MESSAGE_SCALE; break;
    case STATE_IDLE: m.title = "IDLE"; break;
    case STATE_SHUTDOWN: m.title = "OFF"; break;
    case STATE_FAULT: default: m.title = "FAULT"; break;
    }
    if (pending && (state == STATE_GREEN || state == STATE_YELLOW || state == STATE_ALL_RED))
        m.instruction = "WAIT";
    return m;
}

/* Center text in a horizontal band at y, reducing scale if needed to fit. */
static void draw_line(LcdFrame frame, const char *text, unsigned int y, unsigned int scale)
{
    unsigned int n = (unsigned int)strlen(text), x, i, row, col;
    unsigned int pitch = GLYPH_WIDTH + 1U, gap;
    if (!n || n > (LCD_WIDTH + 1U) / pitch || !scale) return;
    while (n * (GLYPH_WIDTH * scale + 1U) - 1U > LCD_WIDTH) --scale;
    gap = (n * pitch - 1U) * scale > LCD_WIDTH ? 1U : scale;
    pitch = GLYPH_WIDTH * scale + gap;
    if (y + GLYPH_HEIGHT * scale > LCD_HEIGHT) return;
    x = (LCD_WIDTH - (n * pitch - gap)) / 2U;
    for (i = 0; i < n; ++i, x += pitch) {
        if (text[i] < 'A' || text[i] > 'Z') continue;
        for (row = 0; row < GLYPH_HEIGHT * scale; ++row) {
            unsigned int bits = alphabet[text[i] - 'A'][row / scale];
            for (col = 0; col < GLYPH_WIDTH * scale; ++col) {
                if (bits & (1U << (GLYPH_WIDTH - 1U - col / scale)))
                    frame[(y + row) / 8U][x + col] |= (uint8_t)(1U << ((y + row) % 8U));
            }
        }
    }
}

/* Replace every pixel, including the margin around shorter labels. */
void lcd_render(LcdFrame pixels, LcdMessage message)
{
    unsigned int x;
    memset(pixels, 0, sizeof(LcdFrame));
    draw_line(pixels, message.title, (34U - GLYPH_HEIGHT * message.scale) / 2U, message.scale);
    for (x = 4; x < LCD_WIDTH - 4U; ++x) pixels[4][x] = 4U;
    draw_line(pixels, message.instruction, 42U, MESSAGE_SCALE);
}

static volatile uint32_t *gpio, *reset, *spi;
static bool active, fake, configured, was_reset, cached;
static TrafficState previous;
static bool queued;
static uint32_t old_data, old_dir, old_ctrl, old_div, old_mask, old_select;
#define REG(block, offset) ((block)[(offset) / sizeof(uint32_t)])

/* Change only the LCD bits of a shared GPIO or reset register. */
static void change(volatile uint32_t *reg, uint32_t mask, uint32_t value)
{
    *reg = (*reg & ~mask) | (value & mask);
    (void)*reg;
}

/* Bound the wait for an empty, idle transmitter. Return -1 on timeout. */
static int ready(void)
{
    unsigned int n;
    for (n = 0; n < SPI_POLL_LIMIT; ++n)
        if ((REG(spi, SPI_STATUS) & (SPI_EMPTY | SPI_BUSY)) == SPI_EMPTY) return 0;
    errno = ETIMEDOUT;
    return -1;
}

/* Send one byte and wait for completion before changing the command pin. */
static int transmit(uint8_t byte)
{
    REG(spi, SPI_DATA) = byte;
    return ready();
}

/* Write eight pages from frame. Stop immediately if the peripheral stalls. */
static int refresh(LcdFrame frame)
{
    unsigned int p, x;
    for (p = 0; p < LCD_PAGES; ++p) {
        change(gpio, PANEL_DATA, 0);
        if (transmit(LCD_PAGE_CMD | p) || transmit(LCD_COL_LOW) || transmit(LCD_COL_HIGH))
            return -1;
        change(gpio, PANEL_DATA, PANEL_DATA);
        for (x = 0; x < LCD_WIDTH; ++x)
            if (transmit(frame[p][x])) return -1;
    }
    change(gpio, PANEL_DATA, 0);
    return 0;
}

/* Release each mapping and restore saved register fields after shutdown or failure. */
void lcd_stop(void)
{
    if (configured) {
        change(gpio, PANEL_DATA, 0);
        if (!ready()) (void)transmit(LCD_OFF);
        REG(spi, SPI_ENABLE) = 0;
        REG(spi, SPI_CTRL) = old_ctrl;
        REG(spi, SPI_DIV) = old_div;
        REG(spi, SPI_SELECT) = old_select;
        REG(spi, SPI_MASK) = old_mask;
        change(gpio, PANEL_MASK, old_data);
        change(&REG(gpio, GPIO_DIR), PANEL_MASK, old_dir);
    }
    if (was_reset) change(&REG(reset, PERIPHERAL_RESET), SPI_RESET_BIT, SPI_RESET_BIT);
    if (spi) munmap((void *)spi, LCD_MAP_BYTES);
    if (gpio) munmap((void *)gpio, LCD_MAP_BYTES);
    if (reset) munmap((void *)reset, LCD_MAP_BYTES);
    spi = gpio = reset = NULL;
    active = configured = was_reset = cached = fake = false;
}

/* Map a single HPS page from the existing /dev/mem fd. NULL indicates failure. */
static volatile uint32_t *map_page(int fd, off_t address)
{
    void *page = mmap(NULL, LCD_MAP_BYTES, PROT_READ | PROT_WRITE, MAP_SHARED, fd, address);
    return page == MAP_FAILED ? NULL : page;
}

/* Initialize an unused SPI0 only on explicit request. Simulation bypasses all I/O.
 * Return zero on success or -1 with errno after undoing any partial setup.
 */
int lcd_start(int fd, bool simulate)
{
    static const uint8_t setup[] = {LCD_OFF, 0xc8, 0x2f, 0x40, LCD_PAGE_CMD, LCD_COL_LOW, LCD_COL_HIGH};
    glob_t drivers; memset(&drivers, 0, sizeof drivers);
    size_t i;
    int saved, status;
    if (simulate) { active = fake = true; return 0; }
    // Do not take over a bound kernel SPI controller.
    status = glob("/sys/bus/platform/devices/*fff00000*/driver", 0, NULL, &drivers);
    globfree(&drivers);
    if (status != GLOB_NOMATCH) { errno = EBUSY; return -1; }
    gpio = map_page(fd, LCD_GPIO_BASE);
    if (!gpio) goto fail;
    reset = map_page(fd, LCD_RESET_BASE);
    if (!reset) goto fail;
    spi = map_page(fd, LCD_SPI_BASE);
    if (!spi) goto fail;
    was_reset = (REG(reset, PERIPHERAL_RESET) & SPI_RESET_BIT) != 0;
    if (was_reset) change(&REG(reset, PERIPHERAL_RESET), SPI_RESET_BIT, 0);
    if (REG(spi, SPI_ENABLE) || (REG(spi, SPI_STATUS) & SPI_BUSY)) {
        errno = EBUSY;
        goto fail;
    }
    old_ctrl = REG(spi, SPI_CTRL);
    old_div = REG(spi, SPI_DIV);
    old_select = REG(spi, SPI_SELECT);
    old_mask = REG(spi, SPI_MASK);
    old_data = REG(gpio, GPIO_DATA);
    old_dir = REG(gpio, GPIO_DIR);
    configured = true;
    REG(spi, SPI_CTRL) = SPI_TX_8BIT;
    REG(spi, SPI_DIV) = SPI_CLOCK_DIV;
    REG(spi, SPI_SELECT) = 1;
    REG(spi, SPI_MASK) = 0;
    REG(spi, SPI_ENABLE) = 1;
    change(&REG(gpio, GPIO_DIR), PANEL_MASK, PANEL_MASK);
    change(gpio, PANEL_MASK, PANEL_LIGHT_RESET);
    if (ready()) goto fail;
    for (i = 0; i < sizeof(setup); ++i)
        if (transmit(setup[i])) goto fail;
    active = true;
    return 0;
fail:
    saved = errno;
    lcd_stop();
    errno = saved;
    return -1;
}

/* On state or queue changes, render both lines once. Keep LED/HEX running on timeout. */
void lcd_update(const Traffic *traffic)
{
    LcdMessage message;
    LcdFrame frame;
    if (!active || (cached && previous == traffic->state && queued == traffic->pending)) return;
    message = lcd_message(traffic->state, traffic->pending);
    lcd_render(frame, message);
    if (!fake && (refresh(frame) || (!cached && transmit(LCD_ON)))) {
        perror("LCD disabled");
        lcd_stop();
        return;
    }
    printf("LCD%s | %s | %s\n", fake ? " PREVIEW" : "", message.title, message.instruction);
    cached = true;
    previous = traffic->state;
    queued = traffic->pending;
}
