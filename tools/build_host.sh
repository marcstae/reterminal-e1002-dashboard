#!/bin/bash
# Compile the firmware's portable core for the Mac -> host/build/preview
# (used by preview.sh, docs_images.py and the tests).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
FW="$ROOT/firmware/eink_dashboard"
OUT="$ROOT/host/build"
JSON_INC="${ARDUINOJSON_SRC:-$HOME/Documents/Arduino/libraries/ArduinoJson/src}"
mkdir -p "$OUT"
[ -f "$JSON_INC/ArduinoJson.h" ] || { echo "ArduinoJson fehlt: arduino-cli lib install ArduinoJson"; exit 1; }

SRC=(canvas text fonts timeutil ics weather news apod fuel home air image dither layout)
OBJS=()
for s in "${SRC[@]}"; do
  f="$FW/src/core/$s.cpp"; [ -f "$f" ] || f="$FW/src/core/$s.c"
  o="$OUT/$s.o"
  if [ ! -f "$o" ] || [ "$f" -nt "$o" ] || [ -n "$(find "$FW/src/core" -name '*.h' -newer "$o" 2>/dev/null)" ]; then
    case "$f" in
      *.c) clang -O2 -c "$f" -o "$o" ;;
      *)   clang++ -std=c++17 -O2 -Wall -Wno-unused-function -I"$JSON_INC" -c "$f" -o "$o" ;;
    esac
  fi
  OBJS+=("$o")
done
clang++ -std=c++17 -O2 -Wall -Wno-deprecated-declarations -I"$JSON_INC" "$ROOT/host/preview.cpp" "${OBJS[@]}" -o "$OUT/preview"
