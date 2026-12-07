#!/bin/bash
# Publish a firmware update: build, encrypt + sign (tools/ota_tool.py), upload to the update server.
# The device installs it the next time it wakes up.
#   tools/release.sh
#   OTA_SSH_HOST=dev  OTA_REMOTE_DIR=docker-data/reterminal-ota/releases  (defaults)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
HOST="${OTA_SSH_HOST:-dev}"
REMOTE="${OTA_REMOTE_DIR:-docker-data/reterminal-ota/releases}"
KEEP=3  # releases kept on the server
if [ -n "$(git -C "$ROOT" status --porcelain -- firmware 2>/dev/null)" ]; then
  echo "Achtung: firmware/ hat uncommittete Änderungen (Version wird mit + markiert)."
fi
export FW_VERSION="$(date +%y%m%d%H%M)"
"$ROOT/tools/build_fw.sh"
PY="$("$ROOT/tools/ota_python.sh")"
GIT="$(sed -n 's/^#define FW_GIT "\(.*\)"$/\1/p' "$ROOT/firmware/eink_dashboard/ota_build.h")"
OUT="$ROOT/host/build/release"
rm -rf "$OUT"
"$PY" "$ROOT/tools/ota_tool.py" pack --bin "$ROOT/host/build/fw/eink_dashboard.ino.bin" \
  --version "$FW_VERSION" --git "$GIT" --out-dir "$OUT"
"$PY" "$ROOT/tools/ota_tool.py" verify --dir "$OUT" --bin "$ROOT/host/build/fw/eink_dashboard.ino.bin"

# upload: the image first, then the manifest in one atomic rename (the device never sees half a release)
ENC="fw-$FW_VERSION.enc"
ssh "$HOST" "umask 027 && mkdir -p '$REMOTE' && cat > '$REMOTE/.$ENC.tmp' && mv -f '$REMOTE/.$ENC.tmp' '$REMOTE/$ENC'" < "$OUT/$ENC"
ssh "$HOST" "umask 027 && cat > '$REMOTE/.manifest.bin.tmp' && mv -f '$REMOTE/.manifest.bin.tmp' '$REMOTE/manifest.bin'" < "$OUT/manifest.bin"
ssh "$HOST" "cd '$REMOTE' && ls -1 fw-*.enc | sort -r | tail -n +$((KEEP + 1)) | xargs -r rm -f --"
echo "Veröffentlicht: $FW_VERSION ($GIT) auf $HOST:$REMOTE. Das Gerät holt es beim nächsten Aufwachen."
