#!/bin/bash
# Edge-case tests of the portable core with AddressSanitizer and UndefinedBehaviorSanitizer:
# text, time, news ranking and selection, fuel parsers and ~35 layout states (no weather, no
# news, deep frost, overlong texts, full calendar, all times of day ...), rendered to PNGs.
#   tools/test_core.sh   -> summary here, pictures in host/build/test_core/
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
CORE="$ROOT/firmware/eink_dashboard/src/core"
OUT="$ROOT/host/build/test_core"
JSON_INC="${ARDUINOJSON_SRC:-$HOME/Documents/Arduino/libraries/ArduinoJson/src}"
[ -f "$JSON_INC/ArduinoJson.h" ] || { echo "ArduinoJson fehlt: arduino-cli lib install ArduinoJson"; exit 1; }
mkdir -p "$OUT/obj"
rm -f "$OUT"/*.png
F=(-g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer)
for s in canvas text timeutil ics weather news apod fuel home air image dither layout; do
  clang++ -std=c++17 "${F[@]}" -Wall -Wno-unused-function -I"$JSON_INC" -c "$CORE/$s.cpp" -o "$OUT/obj/$s.o"
done
clang "${F[@]}" -c "$CORE/fonts.c" -o "$OUT/obj/fonts.o"
clang++ -std=c++17 "${F[@]}" -Wall -Wno-deprecated-declarations -I"$CORE" -I"$ROOT/host" -I"$JSON_INC" \
  "$ROOT/tests/test_core.cpp" "$OUT"/obj/*.o -o "$OUT/test_core"
cd "$ROOT"
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 "$OUT/test_core" "$OUT"
