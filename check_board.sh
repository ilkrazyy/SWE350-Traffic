#!/bin/sh
# SWE-350 Release 3. Read-only checks for legacy and newer DE10 Linux images.
# Sources: Linux sysfs, live device tree, and the course firmware profiles.
set -eu
cd "$(dirname "$0")"
uname -a
gcc -dumpversion 2>/dev/null || echo "GCC unavailable"
if [ ! -s tests/test_release.c ]; then
    echo "Missing tests/test_release.c. Restore the tests directory before make test."
fi
for app in ./traffic_sim ./traffic_swe350; do
    if [ -x "$app" ]; then "$app" --show-map; else echo "Not built: $app"; fi
done
echo "FPGA status and bridge information"
found=no
for file in /sys/class/fpga_manager/*/state /sys/class/fpga/*/status /sys/class/fpga/*/state /sys/class/fpga-bridge/*/enable /sys/class/fpga_bridge/*/state; do
    [ -r "$file" ] || continue
    found=yes
    echo "$file = $(cat "$file")"
done
[ "$found" = yes ] || echo "No supported FPGA status entry. Device state is unknown."
for file in /dev/fpga0 /dev/fpga_manager0 /dev/mem /root/DE10_Standard_Computer.rbf /lib/firmware/DE10_Standard_Computer.rbf /lib/firmware/swe350_mm.rbf; do
    if [ -e "$file" ]; then echo "Present: $file"; fi
done
echo "Files on disk do not identify the programmed FPGA."
echo "Boot and kernel clues"
dmesg 2>/dev/null | grep -Ei 'fpga|lwhps|\.rbf' | tail -n 12 || :
for file in /boot/uEnv.txt /boot/extlinux/extlinux.conf /etc/rc.local; do
    if [ -r "$file" ]; then grep -Ei '\.rbf|/dev/fpga|lwhps' "$file" || :; fi
done
for region in /proc/device-tree/soc/base-fpga-region /sys/firmware/devicetree/base/soc/base-fpga-region; do
    [ -r "$region/firmware-name" ] || continue
    image=$(tr -d '\000' < "$region/firmware-name")
    echo "Live FPGA region: $image"
    case "$image" in
        DE10_Standard_Computer.rbf) app=./traffic_sim ;;
        swe350_mm.rbf) app=./traffic_swe350 ;;
        *) echo "Unrecognized firmware. Stop before hardware access."; exit 1 ;;
    esac
    if [ -d "$region/swe350_peripherals" ]; then ls "$region/swe350_peripherals"; fi
    if [ -r /sys/class/fpga_manager/fpga0/state ] && [ "$(cat /sys/class/fpga_manager/fpga0/state)" != operating ]; then
        echo "FPGA manager is not operating. Stop before hardware access."; exit 1
    fi
    echo "After confirming FPGA operation, bridge and port map, set APP=$app"
    exit 0
done
echo "No live firmware name. Confirm the boot image and bridge before hardware access."
echo "Simulation is available with ./traffic_sim --simulate"
exit 2
