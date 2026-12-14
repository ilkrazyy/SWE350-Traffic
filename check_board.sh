#!/bin/sh
# SWE-350 Release 3. Read Linux FPGA metadata without touching physical I/O.
set -eu
cd "$(dirname "$0")"
region=/proc/device-tree/soc/base-fpga-region
uname -a
state=$(cat /sys/class/fpga_manager/fpga0/state)
echo "FPGA manager: $state"
if [ -f /lib/firmware/DE10_Standard_Computer.rbf ]; then
    echo "Standard RBF present on disk. This alone does not identify the active image."
else
    echo "Standard RBF absent from /lib/firmware."
fi
[ "$state" = operating ] || { echo "Stop: FPGA is not operating."; exit 1; }
[ -r "$region/firmware-name" ] || { echo "No active firmware name. Check boot configuration independently."; exit 1; }
image=$(tr -d '\000' < "$region/firmware-name")
echo "Live FPGA region: $image"
case "$image" in
 DE10_Standard_Computer.rbf) app=./traffic_sim ;;
 swe350_mm.rbf) app=./traffic_swe350 ;;
 *) echo "Unknown image. Stop before hardware access."; exit 1 ;;
esac
if [ -d "$region/swe350_peripherals" ]; then ls "$region/swe350_peripherals"; fi
"$app" --show-map
echo "After verifying the bridge and port map, set APP=$app"
