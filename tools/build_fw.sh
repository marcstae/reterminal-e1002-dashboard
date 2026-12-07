#!/bin/bash
# Compile the dashboard firmware -> host/build/fw (used by flash.sh and release.sh).
#   tools/build_fw.sh            version = now (YYMMDDHHMM), override with FW_VERSION=...
#   tools/build_fw.sh --fqbn     only print the board settings
# Writes firmware/eink_dashboard/ota_build.h (version + update keys, git-ignored); the keys are
# created in ~/.config/reterminal-ota on the first build.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
FQBN="esp32:esp32:esp32s3:FlashSize=32M,PSRAM=opi,PartitionScheme=app5M_little24M_32MB,CDCOnBoot=default,FlashMode=qio,UploadSpeed=460800,CPUFreq=240"
[ "${1:-}" = "--fqbn" ] && { echo "$FQBN"; exit 0; }
FW="$ROOT/firmware/eink_dashboard"
SEC="$FW/secrets.h"
if [ ! -f "$SEC" ]; then
  cp "$FW/secrets.example.h" "$SEC"; chmod 600 "$SEC"
  echo "firmware/eink_dashboard/secrets.h angelegt: bitte WLAN und Kalender-Link eintragen."; exit 1
fi
if grep -q "HIER_WLAN_PASSWORT_EINTRAGEN" "$SEC"; then
  echo "Bitte zuerst das WLAN-Passwort in firmware/eink_dashboard/secrets.h eintragen."; exit 1
fi
grep -q "define OTA_URL" "$SEC" || echo "Hinweis: kein OTA_URL in secrets.h, Updates über das Netz sind aus."
VERSION="${FW_VERSION:-$(date +%y%m%d%H%M)}"
GIT="$(git -C "$ROOT" rev-parse --short HEAD 2>/dev/null || true)"
[ -n "$(git -C "$ROOT" status --porcelain -- firmware 2>/dev/null)" ] && GIT="$GIT+"
PY="$("$ROOT/tools/ota_python.sh")"
"$PY" "$ROOT/tools/ota_tool.py" header --version "$VERSION" --git "$GIT" --out "$FW/ota_build.h"
arduino-cli compile -b "$FQBN" --output-dir "$ROOT/host/build/fw" "$FW"
# the rollback depends on the sketch replacing the core's weak verifyRollbackLater(); a C++ definition
# without extern "C" compiles fine but is never called, and every new firmware counts as good at once
NM="$(ls ~/Library/Arduino15/packages/esp32/tools/esp-x32/*/bin/xtensa-esp32s3-elf-nm 2>/dev/null | tail -1)"
if [ -z "$NM" ]; then
  echo "Hinweis: xtensa-esp32s3-elf-nm nicht gefunden, Rückfall-Prüfung übersprungen."
elif ! "$NM" "$ROOT/host/build/fw/eink_dashboard.ino.elf" | grep -q " T verifyRollbackLater$"; then
  echo "Fehler: verifyRollbackLater() ersetzt die Vorgabe des Cores nicht (extern \"C\" fehlt?)."
  echo "Ohne sie würde jede neue Firmware sofort bestätigt, und es gäbe keinen Rückfall."
  exit 1
fi
echo "$VERSION" > "$ROOT/host/build/fw/version.txt"
echo "Firmware $VERSION ($GIT) gebaut."
