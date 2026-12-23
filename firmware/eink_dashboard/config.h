// Dashboard settings (no secrets here — those live in secrets.h)
#pragma once

// Weather location: Windisch AG
#define PLACE_LAT 47.4790
#define PLACE_LON 8.2184

// POSIX TZ for Europe/Zurich
#define TZ_INFO "CET-1CEST,M3.5.0,M10.5.0/3"
#define NTP_1 "ch.pool.ntp.org"
#define NTP_2 "time.google.com"

// SRF News: "Schweiz" (Inland) plus the SRF News front page, both in editorial order.
// A new story every refresh, chosen by rank and by the time of day (see news::rank / choose).
// NEWS_RSS_URL2 "" = Swiss news only. Other feeds: 19032223 = Das Neueste (by time, not importance)
#define NEWS_RSS_URL "https://www.srf.ch/news/bnf/rss/1890"
#define NEWS_RSS_URL2 "https://www.srf.ch/news/bnf/rss/1646"
#define NEWS_POOL 24           // only the 24 best-ranked stories count as "top"
#define NEWS_MAX_AGE_HOURS 36  // ... and only if published within the last 36 hours
// When you usually look at the display (local time HHMM, from-to). A refresh in these times
// shows the most important story not shown yet; a refresh outside keeps the NEWS_TOP best for
// later and takes the next ones. A button press always counts as looking.
#define NEWS_LOOK_TIMES {{630, 830}, {1130, 1300}, {1600, 2300}}
#define NEWS_TOP 8
// Left button: NASA's Astronomy Picture of the Day instead of the SRF story (and back).
// The feed holds 30 days (about 400 KB); the device reads only the first item.
#define APOD_FEED_URL "https://science.nasa.gov/feed/apod-basic/"

// Fuel prices in the footer: "Benzin: Villoel 1.75, Ø Schweiz 1.83 Fr./l"
// station: the number after FUEL_MATCH on its price page
#define FUEL_URL "https://www.villoel.ch/preise/"
#define FUEL_MATCH "Bleifrei 95"
#define FUEL_LABEL "Benzin"
#define FUEL_STATION "Villoel"
#define FUEL_REFRESH_HOURS 6   // prices change rarely, so fetch only every few hours
#define FUEL_MAX_AGE_HOURS 72  // hide a price if no update succeeded for this long
// Swiss average: TCS table "Entwicklung des durchschnittlichen Benzinpreises" (updated every 1-3 weeks)
#define FUEL_AVG_URL "https://www.tcs.ch/de/camping-reisen/reiseinformationen/wissenswertes/fahrkosten-gebuehren/benzinpreise-schweiz.php"
#define FUEL_AVG_REFRESH_HOURS 12
#define FUEL_AVG_MAX_AGE_DAYS 45  // hide the average if TCS's newest row is older than this
// Does the trip to the station pay off compared to the Swiss average? Green if the litres needed
// to make up for the trip's fuel are at most FUEL_FILL_LITRES, red otherwise.
#define FUEL_DETOUR_KM 13.0     // there and back, extra compared to the nearest station
#define FUEL_L100KM 11.37       // the car's average consumption
#define FUEL_FILL_LITRES 50     // typical amount per refuel (Volvo V70, tank about 60 l, refuelled at reserve)

// Photo dithering (src/core/dither.h): 0 = linear-light Sierra Lite (best by measurement),
// 1 = paperlesspaper's epdoptimize ("balanced"), to compare on the panel
#define DITHER_METHOD 1

#define CAL_DAYS 14            // how far ahead to look for events
#define REFRESH_MINUTES 30     // update cadence during the day (aligned to :00 / :30)
#define NIGHT_FROM_HOUR 23     // no refresh between 23:xx ...
#define NIGHT_TO_HOUR 6        // ... and 06:00
#define RETRY_MINUTES 5        // after a failed Wi-Fi attempt
// Who is home (names: HOME_PEOPLE in secrets.h): in between, during the day, only look and redraw
// when someone came or left. Longer = less battery.
#define HOME_CHECK_MINUTES 10
#define EMPTY_REFRESH_HOURS 2  // nobody home: a new picture only this often (and at once when someone is back)

// Screen care (Seeed: refresh at least once a day, clear the screen when the device is not used)
#define BATTERY_EMPTY_PCT 5    // at or below: replace the dashboard by a blank "battery empty" notice
#define LONG_PRESS_MS 5000     // hold any button this long: pause with a cleared screen

// Ventilation coach: temperature factor fRsi of the weakest spot of the outer walls (corners,
// window reveals). DIN 4108-2 requires >= 0.70 today; a building of 1970 (renovated 1990) is
// assumed at 0.60. Lower = the coach warns earlier when it is cold outside.
#define AIR_FRSI 0.60
#define AIR_PAUSE_HOURS 3      // after two big reminders or the right button: small hint only

// Updates over the network (tools/release.sh; server and token: OTA_URL etc. in secrets.h)
#define OTA_BOARD "reterminal-e1002"
#define OTA_MIN_BATTERY_PCT 30    // below: no update (unknown/USB power: always)
#define OTA_LATEST_START_MS 60000 // no update starts later in a wake-up (watchdog at 180 s)
