/*
 * Kainoa Yee | SWE-350 | Milestone 4 | December 13, 2026
 * Shared timing values and bit assignments from the Milestone 1 proposal.
 * Hardware references are listed in docs/Technical_Design_Specification.docx.
 */
#ifndef CONFIG_H
#define CONFIG_H

#include <stdint.h>

// The application uses KEY0 and KEY1. The port exposes four input bits.
#define CONTROL_KEY_COUNT 2U
#define MAX_RUN_SECONDS 86400UL
#define NS_PER_MS UINT64_C(1000000)
#define DECIMAL_RADIX 10U
#define USAGE_ERROR 2
#define SW_RUN       (UINT32_C(1) << 0)
#define SW_EMERGENCY (UINT32_C(1) << 1)
#define SW_DEMO      (UINT32_C(1) << 2)
#define KEY_REQUEST  (UINT32_C(1) << 0)
#define KEY_RESET    (UINT32_C(1) << 1)
#define KEY_USED_MASK (KEY_REQUEST | KEY_RESET)
#define LED_GREEN    (UINT32_C(1) << 0)
#define LED_YELLOW   (UINT32_C(1) << 1)
#define LED_RED      (UINT32_C(1) << 2)
#define LED_WALK     (UINT32_C(1) << 3)
#define LED_PENDING  (UINT32_C(1) << 4)
#define LED_ALERT    (UINT32_C(1) << 5)
#define LED_DONT_WALK (UINT32_C(1) << 6)
#define LED_ALL_MASK UINT32_C(0x3ff)
#define SWITCH_MASK  UINT32_C(0x3ff)

#define POLL_MS UINT64_C(10)
#define DEBOUNCE_MS UINT64_C(30)
#define SIM_PRESS_MS UINT64_C(100)
#define TIMING_TOLERANCE_MS UINT64_C(100)
#define MS_PER_SECOND UINT64_C(1000)
#define GREEN_NORMAL_MS UINT64_C(10000)
#define GREEN_DEMO_MS UINT64_C(2000)
#define YELLOW_NORMAL_MS UINT64_C(3000)
#define YELLOW_DEMO_MS UINT64_C(1000)
#define ALL_RED_NORMAL_MS UINT64_C(2000)
#define ALL_RED_DEMO_MS UINT64_C(1000)
#define WALK_NORMAL_MS UINT64_C(7000)
#define WALK_DEMO_MS UINT64_C(3000)
#define CLEARANCE_NORMAL_MS UINT64_C(3000)
#define CLEARANCE_DEMO_MS UINT64_C(1000)
#define COUNTDOWN_DASHES (-1)
#define COUNTDOWN_BLANK  (-2)
#define DEFAULT_LOG_PATH "traffic_log.csv"
#define CONSOLE_LINE_SIZE 128

#endif
