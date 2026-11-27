// Dashboard settings (no secrets here — those live in secrets.h)
#pragma once

// Weather location: Windisch AG
#define PLACE_LAT 47.4790
#define PLACE_LON 8.2184

// POSIX TZ for Europe/Zurich
#define TZ_INFO "CET-1CEST,M3.5.0,M10.5.0/3"
#define NTP_1 "ch.pool.ntp.org"
#define NTP_2 "time.google.com"

// SRF News "Schweiz" (Inland). Alternatives: 1646 = News allgemein, 19032223 = Das Neueste
#define NEWS_RSS_URL "https://www.srf.ch/news/bnf/rss/1890"
#define NEWS_ROTATE 6          // rotate the featured story through the top N items

// Fuel price in the footer: the number after FUEL_MATCH on the station's price page
#define FUEL_URL "https://www.villoel.ch/preise/"
#define FUEL_MATCH "Bleifrei 95"
#define FUEL_LABEL "Benzin"
#define FUEL_REFRESH_HOURS 6   // prices change rarely, so fetch only every few hours
#define FUEL_MAX_AGE_HOURS 72  // hide the price if no update succeeded for this long

#define CAL_DAYS 14            // how far ahead to look for events
#define REFRESH_MINUTES 30     // update cadence during the day (aligned to :00 / :30)
#define NIGHT_FROM_HOUR 23     // no refresh between 23:xx ...
#define NIGHT_TO_HOUR 6        // ... and 06:00
#define RETRY_MINUTES 5        // after a failed Wi-Fi attempt
