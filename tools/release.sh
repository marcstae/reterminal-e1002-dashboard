#!/bin/bash
# Publish a firmware update: build, encrypt + sign (tools/ota_tool.py), upload to the update server.
# The device installs it the next time it wakes up.
#   tools/release.sh
#   OTA_SSH_HOST=dev  OTA_REMOTE_DIR=docker-data/reterminal-ota/releases  (defaults)
#   RELEASE_DIRTY=1   also with uncommitted changes in firmware/ (tests only; the version shows a +)
set -euo pipefail
umask 077
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
HOST="${OTA_SSH_HOST:-dev}"
REMOTE="${OTA_REMOTE_DIR:-docker-data/reterminal-ota/releases}"
[[ "$REMOTE" =~ ^[a-zA-Z0-9_./-]+$ ]] || { echo "Ungültiges Release-Verzeichnis"; exit 1; }
if [ -n "$(git -C "$ROOT" status --porcelain -- firmware tools/build_fw.sh tools/ota_tool.py tools/release.sh server 2>/dev/null)" ]; then
  if [ "${RELEASE_DIRTY:-0}" != 1 ]; then
    echo "Firmware oder OTA-Code geändert: zuerst committen, damit jede Version zu einem Commit passt."
    echo "(Nur für Tests: RELEASE_DIRTY=1 tools/release.sh)"
    exit 1
  fi
  echo "Achtung: Release mit uncommitteten Änderungen (Version wird mit + markiert)."
fi
PY="$("$ROOT/tools/ota_python.sh")"
"$PY" "$ROOT/tools/ota_tool.py" show >/dev/null  # never generate replacement keys during a release
# version = build time, but always above the server's: two releases in one minute or a wrong clock
# would otherwise give a version the device silently ignores
SERVER_VERSION="$(ssh "$HOST" "if test -e '$REMOTE/manifest.bin'; then cat '$REMOTE/manifest.bin'; fi" | "$PY" -c '
import json, sys
d = sys.stdin.buffer.read()
v = json.loads(d[64:])["version"] if d else 0
if type(v) is not int or not 0 <= v < 2**32: sys.exit("Ungültige Serverversion")
print(v)')"
NOW="$(date +%y%m%d%H%M)"
VERSION=$(( NOW > SERVER_VERSION ? NOW : SERVER_VERSION + 1 ))
[ "$VERSION" -lt 4294967295 ] || { echo "Version $VERSION zu gross"; exit 1; }
[ "$VERSION" = "$NOW" ] || echo "Server hat schon $SERVER_VERSION, neue Version: $VERSION"
export FW_VERSION="$VERSION"
"$ROOT/tools/build_fw.sh"
GIT="$(sed -n 's/^#define FW_GIT "\(.*\)"$/\1/p' "$ROOT/firmware/eink_dashboard/ota_build.h")"
OUT="$ROOT/host/build/release"
rm -rf "$OUT"
"$PY" "$ROOT/tools/ota_tool.py" pack --bin "$ROOT/host/build/fw/eink_dashboard.ino.bin" \
  --version "$FW_VERSION" --git "$GIT" --out-dir "$OUT"
"$PY" "$ROOT/tools/ota_tool.py" verify --dir "$OUT" --bin "$ROOT/host/build/fw/eink_dashboard.ino.bin"

# The receiver serializes releases and switches the manifest last.
ENC="fw-$FW_VERSION.enc"
RECEIVER="$("$PY" -c 'import shlex,sys; print(shlex.quote(sys.stdin.read()))' < "$ROOT/server/receive.py")"
cat "$OUT/manifest.bin" "$OUT/$ENC" | ssh "$HOST" "python3 -c $RECEIVER '$REMOTE' $(wc -c < "$OUT/manifest.bin")"
echo "Veröffentlicht: $FW_VERSION ($GIT) auf $HOST:$REMOTE. Das Gerät holt es beim nächsten Aufwachen."
