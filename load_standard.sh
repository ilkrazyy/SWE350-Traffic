#!/bin/sh
# Release 3. Use the SWE-350 configfs loader only on an unoccupied region.
set -eu
cd "$(dirname "$0")"
root=/sys/kernel/config/device-tree/overlays
fw=/lib/firmware
name=DE10_Standard_Computer
region=/proc/device-tree/soc/base-fpga-region
stop_load() { echo "$1" >&2; exit 1; }
[ "$(id -u)" = 0 ] || stop_load "Use the board root shell."
[ -d "$root" ] && [ -d "$region" ] || stop_load "Course overlay interface unavailable."
[ -s "$fw/$name.rbf" ] || stop_load "Missing $fw/$name.rbf. Keep the old matched setup."
[ ! -e "$region/firmware-name" ] && [ -z "$(ls -A "$root")" ] || stop_load "Region occupied. No changes made."
if grep -Eq '^(de10_traffic_keys|pushbutton_irq_handler) ' /proc/modules; then
    stop_load "Stop applications and unload the key module first."
fi
if [ -e "$fw/$name.dtbo" ]; then
    cmp "fpga/$name.dtbo" "$fw/$name.dtbo" || stop_load "Different installed overlay. Inspect before proceeding."
else
    cp "fpga/$name.dtbo" "$fw/$name.dtbo"
fi
mkdir "$root/traffic_standard"
echo "$name.dtbo" > "$root/traffic_standard/path" || stop_load "Load failed. Check dmesg and the overlay status."
sh check_board.sh
[ "$(tr -d '\000' < "$region/firmware-name")" = "$name.rbf" ] || stop_load "Verify the active firmware."
