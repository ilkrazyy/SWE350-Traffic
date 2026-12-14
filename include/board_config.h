/*
 * Kainoa Yee | SWE-350 | Milestone 4 | December 13, 2026
 * Register profiles from the course DTS and pushbutton address_map_arm.h.
 * Confirm the loaded course image and bridge before using --map-confirmed.
 */
#ifndef BOARD_CONFIG_H
#define BOARD_CONFIG_H

#ifndef __KERNEL__
#include <stdint.h>
#endif

#ifndef BOARD_PHYSICAL_BASE
#define BOARD_PHYSICAL_BASE 0xff200000ULL
#endif
#ifdef SWE350_LEGACY
#define BOARD_IMAGE "swe350_mm.rbf"
#define BOARD_MAP_SPAN 0x8000U
#define BOARD_HEX_ACTIVE_HIGH 0
#define BOARD_LEDR_OFFSET 0x3000U
#define BOARD_HEX_LOW_OFFSET 0x6000U
#define BOARD_HEX_HIGH_OFFSET 0x7000U
#define BOARD_SWITCH_OFFSET 0x4000U
#define BOARD_KEY_OFFSET 0x5000U
#else
#define BOARD_IMAGE "DE10_Standard_Computer.rbf"
#define BOARD_MAP_SPAN 0x5000U
#define BOARD_HEX_ACTIVE_HIGH 1
#define BOARD_LEDR_OFFSET 0x0U
#define BOARD_HEX_LOW_OFFSET 0x20U
#define BOARD_HEX_HIGH_OFFSET 0x30U
#define BOARD_SWITCH_OFFSET 0x40U
#define BOARD_KEY_OFFSET 0x50U
#endif
#define BOARD_FIRMWARE_PATH "/proc/device-tree/soc/base-fpga-region/firmware-name"
#define BOARD_KEYS_ACTIVE_HIGH 1

// Each HEX digit occupies one byte with seven meaningful segment bits.
#define FIRMWARE_NAME_SIZE 128U
#define HEX_DIGIT_MAX 99
#define HEX_TENS_SHIFT 8U
#define HEX_HUNDREDS_SHIFT 16U
#define HEX_THOUSANDS_SHIFT 24U
#define HEX_DIGIT_PATTERNS {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f}
#define HEX_SEGMENT_MASK UINT32_C(0x7f)
#define HEX_DASH_PATTERN UINT32_C(0x40)

#endif
