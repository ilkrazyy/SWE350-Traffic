// SPDX-License-Identifier: GPL-2.0
/*
 * Kainoa Yee | SWE-350 | Milestone 4 | December 13, 2026
 * Linux misc character driver for the selected KEY PIO.
 * References: Linux misc device and device I/O APIs, fpga/DE10_Standard_Computer.dts. The HPS application handles polarity and debounce.
 */
#include <linux/errno.h>
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/io.h>
#include <linux/ioport.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/uaccess.h>
#include "board_config.h"
#include "key_device.h"


static void __iomem *key_register;
static bool map_confirmed;
module_param(map_confirmed, bool, KEY_PARAM_PERMISSIONS);
MODULE_PARM_DESC(map_confirmed, "Confirm the loaded FPGA image and enabled bridge match the configured KEY PIO address");

/**
 * Copy a fresh raw snapshot to userspace on every nonempty read.
 * Writes one byte to buffer if count permits. Ignores file and position. Returns 0
 * for an empty request, 1 on success or -EFAULT.
 */
static ssize_t keys_read(struct file *file, char __user *buffer, size_t count,
                         loff_t *position)
{
    u8 sample;

    (void)file;
    (void)position;
    if (count == 0)
        return 0;

    // Avalon PIO exposes the raw key levels in the low bits of a 32-bit word.
    sample = ioread32(key_register) & KEY_ALL_MASK;
    if (copy_to_user(buffer, &sample, sizeof(sample)))
        return -EFAULT;

    return sizeof(sample);
}

static const struct file_operations key_operations = {
    .owner = THIS_MODULE,
    .open = nonseekable_open,
    .read = keys_read,
};

static struct miscdevice key_device = {
    .minor = MISC_DYNAMIC_MINOR,
    .name = KEY_DEVICE_NAME,
    .fops = &key_operations,
    .mode = KEY_DEVICE_PERMISSIONS,
};

/**
 * Reserve and map the KEY data port before exposing the device node.
 * Uses the map_confirmed module parameter. Returns zero on registration or a
 * negative Linux error code after cleanup.
 */
static int __init keys_init(void)
{
    int result;

    if (!map_confirmed) {
        pr_err(KEY_DEVICE_NAME ": confirm the FPGA image and bridge before loading\n");
        return -EINVAL;
    }
    if (!request_mem_region(KEY_PHYS_ADDR, KEY_REGISTER_BYTES, KEY_DEVICE_NAME))
        return -EBUSY;

    key_register = ioremap(KEY_PHYS_ADDR, KEY_REGISTER_BYTES);
    if (!key_register) {
        result = -ENOMEM;
        goto release_region;
    }

    result = misc_register(&key_device);
    if (result == 0)
        return 0;

    // If registration fails, undo the completed steps in reverse order.
    iounmap(key_register);
release_region:
    release_mem_region(KEY_PHYS_ADDR, KEY_REGISTER_BYTES);
    return result;
}

/**
 * Remove the device before releasing its memory map and reservation.
 * Takes no arguments. Unregisters the device and releases the reserved KEY data
 * word.
 */
static void __exit keys_exit(void)
{
    misc_deregister(&key_device);
    iounmap(key_register);
    release_mem_region(KEY_PHYS_ADDR, KEY_REGISTER_BYTES);
}

module_init(keys_init);
module_exit(keys_exit);
MODULE_AUTHOR("Kainoa Yee");
MODULE_DESCRIPTION("DE10-Standard FPGA pushbutton snapshot driver");
MODULE_LICENSE("GPL");
