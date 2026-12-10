#!/usr/bin/env bash
# Copy the UF2 to the board while it is in USB boot mode.
# Put the Shrike Lite in boot mode as its documentation describes (normally:
# hold BOOTSEL while plugging in USB); a drive named RPI-RP2 then appears.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
UF2="$ROOT/build/fw/shrike_comms_lab.uf2"
[ -f "$UF2" ] || { echo "build first: scripts/build.sh" >&2; exit 1; }
for d in "/media/$USER/RPI-RP2" "/run/media/$USER/RPI-RP2" /Volumes/RPI-RP2 /mnt/RPI-RP2; do
  if [ -d "$d" ]; then cp "$UF2" "$d/" && sync && echo "flashed to $d"; exit 0; fi
done
for d in /mnt/[a-z]; do
  if [ -f "$d/INFO_UF2.TXT" ]; then cp "$UF2" "$d/" && sync && echo "flashed to $d"; exit 0; fi
done
echo "RPI-RP2 drive not found. Put the board in USB boot mode, mount the drive, then copy:" >&2
echo "  $UF2" >&2
exit 1
