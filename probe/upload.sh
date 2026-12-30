#!/bin/sh
# Core2 only. The first upload replaces the installed program.
set -eu
cd "$(dirname "$0")"
port=${1:?Usage: ./upload.sh PORT [--full]}
mode=${2:-}
case "$mode" in ''|--full) ;; *) echo "Unknown option: $mode" >&2; exit 2 ;; esac
pio=${PIO:-pio}
build=.pio/build/core2
cache=".pio/last-upload/$(basename "$port")"
tool=.pio/fast/bin/esptool
"$pio" run -e core2

# Only use the fixed app0 address after a full upload with this project's
# bootloader and partition table. Keep esptool's verification enabled.
if [ "$mode" != --full ] && [ -x "$tool" ] && [ -s "$cache/firmware.bin" ] &&
   cmp -s "$cache/partitions.bin" "$build/partitions.bin" &&
   cmp -s "$cache/bootloader.bin" "$build/bootloader.bin"; then
    "$tool" --chip esp32 --port "$port" --baud 230400 write-flash \
        0x10000 "$build/firmware.bin" --diff-with "$cache/firmware.bin"
else
    "$pio" run -e core2 -t upload --upload-port "$port"
fi
mkdir -p "$cache"
cp "$build/firmware.bin" "$build/partitions.bin" "$build/bootloader.bin" "$cache/"
