/* SWE-350 | HPS physical addresses derived from fpga/reference/address_map_arm.h.
 * SPI, GPIO and reset fields follow the DE10-Standard ARM manual, section 9.7.
 * All offsets below are byte offsets.
 */
#ifndef TRAFFIC_LCD_CONFIG_H
#define TRAFFIC_LCD_CONFIG_H
#define LCD_GPIO_BASE 0xff709000ULL
#define LCD_RESET_BASE 0xffd05000ULL
#define LCD_SPI_BASE 0xfff00000ULL
#define LCD_MAP_BYTES 4096U
#define PERIPHERAL_RESET 0x14U
#define SPI_RESET_BIT 0x40000U
#define GPIO_DATA 0U
#define GPIO_DIR 4U
#define PANEL_LIGHT_RESET 0x8100U
#define PANEL_DATA 0x1000U
#define PANEL_MASK (PANEL_LIGHT_RESET | PANEL_DATA)
#define SPI_CTRL 0x00U
#define SPI_ENABLE 0x08U
#define SPI_SELECT 0x10U
#define SPI_DIV 0x14U
#define SPI_STATUS 0x28U
#define SPI_MASK 0x2cU
#define SPI_DATA 0x60U
#define SPI_TX_8BIT 0x107U
#define SPI_CLOCK_DIV 64U
#define SPI_BUSY 1U
#define SPI_EMPTY 4U
#define SPI_POLL_LIMIT 100000U
#define LCD_PAGE_CMD 0xb0U
#define LCD_COL_LOW 0x00U
#define LCD_COL_HIGH 0x10U
#define LCD_OFF 0xaeU
#define LCD_ON 0xafU
#define GLYPH_WIDTH 5U
#define GLYPH_HEIGHT 7U
#define TITLE_SCALE 3U
#define MESSAGE_SCALE 2U
#endif
