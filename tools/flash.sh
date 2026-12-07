#!/bin/bash
# Compile and flash the dashboard firmware to the reTerminal E1002 over USB.
#   tools/flash.sh            (port auto-detected, override with PORT=/dev/cu.xxx)
# Needed once before updates over the network work (and after tools/ota_tool.py rotate).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
FQBN="$("$ROOT/tools/build_fw.sh" --fqbn)"
PORT="${PORT:-$(ls /dev/cu.usbserial-* /dev/cu.wchusbserial* 2>/dev/null | head -1 || true)}"
[ -n "$PORT" ] || { echo "reTerminal nicht gefunden (USB-Kabel? Gerät eingeschaltet?)"; exit 1; }
"$ROOT/tools/build_fw.sh"
arduino-cli upload -b "$FQBN" -p "$PORT" --input-dir "$ROOT/host/build/fw" "$ROOT/firmware/eink_dashboard" \
  || arduino-cli upload -b "${FQBN/UploadSpeed=460800/UploadSpeed=230400}" -p "$PORT" --input-dir "$ROOT/host/build/fw" "$ROOT/firmware/eink_dashboard"
echo "Fertig. Log ansehen: tools/monitor.sh"
