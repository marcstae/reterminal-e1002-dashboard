#!/bin/bash
# Robust flash backup over a flaky CH340 link: 256 KB chunks, retries, and erased
# chunks (all 0xFF, detected via on-chip MD5 with verify-flash) are skipped.
E=${ESPTOOL:-$HOME/Library/Arduino15/packages/esp32/tools/esptool_py/5.3.1/esptool}
PORT=${PORT:-/dev/cu.usbserial-10}
OUT=${1:-backup/factory_firmware.bin}
END=$((${2:-0x1E90000}))   # default: end of last partition in the factory partition table
CH=$((0x40000))
TMP=$(mktemp -d)
python3 -c "import sys; sys.stdout.buffer.write(b'\xff'*$CH)" > "$TMP/ff.bin"
off=0; skipped=0
while [ $off -lt $END ]; do
  sz=$(( END-off < CH ? END-off : CH ))
  f="$TMP/$(printf %08x $off).bin"
  head -c $sz "$TMP/ff.bin" > "$TMP/ffpart.bin"
  if $E --port $PORT --baud 115200 verify-flash $off "$TMP/ffpart.bin" >/dev/null 2>&1; then
    cp "$TMP/ffpart.bin" "$f"; skipped=$((skipped+1))
  else
    ok=0
    for attempt in 1 2 3 4; do
      for baud in 460800 230400; do
        if $E --port $PORT --baud $baud read-flash $off $sz "$f" >/dev/null 2>&1; then ok=1; break 2; fi
        sleep 1
      done
    done
    [ $ok = 1 ] || { echo "FAILED at $(printf 0x%x $off)"; exit 1; }
  fi
  printf "0x%07x done (%d%%)\n" $off $(( (off+sz)*100/END ))
  off=$((off+sz))
done
cat $(ls "$TMP"/[0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f].bin | sort) > "$OUT" && rm -rf "$TMP"
echo "empty chunks skipped: $skipped"
ls -la "$OUT"; shasum -a 256 "$OUT"
