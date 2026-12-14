/* Kainoa Yee | SWE-350 | Milestone 4
 * DE10-Standard monochrome LCD. See FPGA Academy ARM manual 4.5 and 9.7.
 * Page-major pixels, one byte for eight vertical pixels.
 */
#ifndef TRAFFIC_LCD_H
#define TRAFFIC_LCD_H
#include "traffic.h"
#define LCD_WIDTH 128U
#define LCD_HEIGHT 64U
#define LCD_PAGES (LCD_HEIGHT / 8U)
typedef struct {
    const char *title;
    const char *instruction;
    unsigned int scale;
} LcdMessage;
typedef uint8_t LcdFrame[LCD_PAGES][LCD_WIDTH];

LcdMessage lcd_message(TrafficState state, bool pending);
void lcd_render(LcdFrame pixels, LcdMessage message);
int lcd_start(int fd, bool simulate);
void lcd_update(const Traffic *traffic);
void lcd_stop(void);
#endif
