#!/bin/bash
# Render the dashboard on the Mac with the firmware's own code.
#   tools/preview.sh [rotation] [now-epoch]   live data (needs secrets.h for the calendar)
#   tools/preview.sh --demo                   bundled demo data (host/demo), no private data
# Output: host/build/preview_native.png (6 panel colours) and host/build/preview_look.png
#         (simulated panel appearance)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
FW="$ROOT/firmware/eink_dashboard"
OUT="$ROOT/host/build"
"$ROOT/tools/build_host.sh"

if [ "${1:-}" = "--demo" ]; then
  "$OUT/preview" render "$ROOT/host/demo" "$OUT/preview" 0 "$(cat "$ROOT/host/demo/now.txt")"
  exit 0
fi

DATA="$ROOT/.cache/preview-data"
mkdir -p "$DATA"
ROT="${1:-0}"; NOW="${2:-}"
ICS_URL=$(sed -n 's/^#define ICS_URL "\(.*\)"/\1/p' "$FW/secrets.h" 2>/dev/null || true)
NEWS_URL=$(sed -n 's/^#define NEWS_RSS_URL "\(.*\)"/\1/p' "$FW/config.h")
FUEL_URL=$(sed -n 's/^#define FUEL_URL "\(.*\)"/\1/p' "$FW/config.h")
LAT=$(sed -n 's/^#define PLACE_LAT \(.*\)/\1/p' "$FW/config.h")
LON=$(sed -n 's/^#define PLACE_LON \(.*\)/\1/p' "$FW/config.h")
WURL=$(python3 - "$LAT" "$LON" <<'PY'
import sys
lat, lon = float(sys.argv[1]), float(sys.argv[2])
print(f"https://api.open-meteo.com/v1/forecast?latitude={lat:.4f}&longitude={lon:.4f}"
      "&current=temperature_2m,relative_humidity_2m,apparent_temperature,is_day,precipitation,"
      "weather_code,wind_speed_10m,wind_gusts_10m"
      "&hourly=temperature_2m,precipitation_probability,precipitation,weather_code,is_day"
      "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max,"
      "precipitation_sum,sunrise,sunset"
      "&timezone=Europe%2FZurich&timeformat=unixtime&forecast_days=6&past_hours=1&forecast_hours=36")
PY
)
rm -f "$DATA/cal.ics" "$DATA/photo.jpg" "$DATA/fuel.html"
if [[ "$ICS_URL" == https://* && "$ICS_URL" != *"/.../"* ]]; then
  curl -fsS -m 20 -o "$DATA/cal.ics" "$ICS_URL"
else
  echo "Kein Kalender-Link in secrets.h, Vorschau ohne Termine."
fi
curl -fsS -m 20 -o "$DATA/weather.json" "$WURL"
curl -fsS -m 20 -o "$DATA/news.xml" "$NEWS_URL"
curl -fsS -m 20 -o "$DATA/fuel.html" "$FUEL_URL" || echo "Benzinpreis nicht erreichbar."
IMG=$("$OUT/preview" pick "$DATA" "$ROT")
[ -n "$IMG" ] && curl -fsS -m 20 -o "$DATA/photo.jpg" "$IMG" || true
"$OUT/preview" render "$DATA" "$OUT/preview" "$ROT" $NOW
