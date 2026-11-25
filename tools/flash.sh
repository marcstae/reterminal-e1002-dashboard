#!/bin/bash
# Compile and flash the dashboard firmware to the reTerminal E1002 over USB.
#   tools/flash.sh            (port auto-detected, override with PORT=/dev/cu.xxx)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
FQBN="esp32:esp32:esp32s3:FlashSize=32M,PSRAM=opi,PartitionScheme=app5M_little24M_32MB,CDCOnBoot=default,FlashMode=qio,UploadSpeed=460800,CPUFreq=240"
PORT="${PORT:-$(ls /dev/cu.usbserial-* /dev/cu.wchusbserial* 2>/dev/null | head -1 || true)}"
[ -n "$PORT" ] || { echo "reTerminal nicht gefunden (USB-Kabel? Gerät eingeschaltet?)"; exit 1; }
SEC="$ROOT/firmware/eink_dashboard/secrets.h"
if [ ! -f "$SEC" ]; then
  cp "$ROOT/firmware/eink_dashboard/secrets.example.h" "$SEC"; chmod 600 "$SEC"
  echo "firmware/eink_dashboard/secrets.h angelegt: bitte WLAN und Kalender-Link eintragen."; exit 1
fi
if grep -q "HIER_WLAN_PASSWORT_EINTRAGEN" "$SEC"; then
  echo "Bitte zuerst das WLAN-Passwort in firmware/eink_dashboard/secrets.h eintragen."; exit 1
fi
arduino-cli compile -b "$FQBN" --output-dir "$ROOT/host/build/fw" "$ROOT/firmware/eink_dashboard"
arduino-cli upload -b "$FQBN" -p "$PORT" --input-dir "$ROOT/host/build/fw" "$ROOT/firmware/eink_dashboard" \
  || arduino-cli upload -b "${FQBN/UploadSpeed=460800/UploadSpeed=230400}" -p "$PORT" --input-dir "$ROOT/host/build/fw" "$ROOT/firmware/eink_dashboard"
echo "Fertig. Log ansehen: tools/monitor.sh"
