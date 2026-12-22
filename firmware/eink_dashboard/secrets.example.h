// Copy to secrets.h and fill in. secrets.h is git-ignored.
#pragma once
#define WIFI_SSID "MEIN_WLAN"
#define WIFI_PASS "HIER_WLAN_PASSWORT_EINTRAGEN"
// Google Calendar: "Privatadresse im iCal-Format" of the calendar
#define ICS_URL "https://calendar.google.com/calendar/ical/.../basic.ics"

// Updates over the network (optional, see README "Updates über das Netz"). Without OTA_URL they are off.
// #define OTA_URL "https://updates.example.ch/"
// Cloudflare Access service token for that host (Zero Trust > Access > Service Auth)
// #define CF_ACCESS_CLIENT_ID "xxxxxxxx.access"
// #define CF_ACCESS_CLIENT_SECRET "xxxxxxxx"

// Who is home, in the status line (optional, see README "Wer ist zuhause"): name and figure
// ('m' or 'w'), in the order of the letters in Home Assistant's sensor. Without it the line stays empty.
// #define HOME_PEOPLE {{"Anna", 'w'}, {"Ben", 'm'}}
// A guest who turns the party into the bonus level (optional; the sensor's attribute "gast"):
// #define HOME_GUEST {"Emil", 'm'}
