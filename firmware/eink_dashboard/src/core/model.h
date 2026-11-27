// Everything the layout needs to draw one frame. Filled by the firmware (or the
// desktop preview) from the downloaded data.
#pragma once
#include <math.h>
#include <stdint.h>
#include <time.h>
#include <string>
#include <vector>

struct CalEvent {
  std::string title;
  std::string location;
  time_t start = 0, end = 0;
  bool allDay = false;
};

struct WeatherHour {
  time_t t = 0;
  float temp = NAN, pop = NAN, precip = NAN;
  int code = -1;
  bool isDay = true;
};

struct WeatherDay {
  time_t date = 0;  // local midnight
  int code = -1;
  float tmax = NAN, tmin = NAN, pop = NAN, psum = NAN;
  time_t sunrise = 0, sunset = 0;
};

struct Weather {
  bool ok = false;
  float temp = NAN, feels = NAN, humidity = NAN, wind = NAN, gust = NAN, precip = NAN;
  int code = -1;
  bool isDay = true;
  std::vector<WeatherHour> hours;  // hourly, starting at or before "now"
  std::vector<WeatherDay> days;    // days[0] = today
};

struct NewsItem {
  std::string kicker;    // e.g. "Berner Oberland"
  std::string title;     // headline
  std::string lead;      // teaser text
  std::string imageId;   // SRF image id (e.g. "65bbb6")
  std::string link;
  std::string guid;      // stable article id ("urn:srf:article:...")
  time_t published = 0;  // UTC, 0 = unknown
};

struct Photo {  // decoded RGB888 image (any size, layout crops/scales it)
  const uint8_t* rgb = nullptr;
  int w = 0, h = 0;
};

struct Model {
  time_t now = 0;

  Weather weather;

  bool calOk = false;
  std::vector<CalEvent> events;  // sorted, already expanded for the visible window

  bool newsOk = false;
  NewsItem news;
  Photo photo;

  std::string fuelLabel = "Benzin", fuelStation = "Villoel";
  float fuelPrice = NAN;    // CHF per litre at the station, NAN = unknown
  float fuelAvg = NAN;      // Swiss average (TCS), NAN = unknown
  // is the extra trip to the station worth it? (see fuel::breakEvenLitres)
  float fuelDetourKm = NAN, fuelL100km = NAN;  // round trip, car's consumption
  float fuelFillLitres = 50;                   // typical amount per refuel

  float indoorTemp = NAN, indoorHum = NAN;
  int batteryPct = -1;      // -1 = unknown
  bool usbPower = false;
  std::string status;       // short problem note for the footer, empty if all good
};
