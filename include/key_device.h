/*
 * Kainoa Yee | SWE-350 | Milestone 4 | December 13, 2026
 * Shared interface for the FPGA pushbutton snapshot character device.
 * Reference: Linux misc device API and the selected KEY PIO.
 */
#ifndef KEY_DEVICE_H
#define KEY_DEVICE_H

#define KEY_PHYS_ADDR (BOARD_PHYSICAL_BASE + BOARD_KEY_OFFSET)
#define KEY_REGISTER_BYTES 4U
#define KEY_DEVICE_PERMISSIONS 0600
#define KEY_PARAM_PERMISSIONS 0400
#define KEY_DEVICE_NAME "de10_traffic_keys"
#define KEY_DEVICE_PATH "/dev/" KEY_DEVICE_NAME
#define KEY_ALL_MASK 0x0fU

/* Each nonempty read returns one byte containing the four raw KEY bits. */

#endif
