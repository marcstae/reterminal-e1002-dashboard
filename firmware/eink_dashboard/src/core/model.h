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

struct Apod {  // NASA Astronomy Picture of the Day (science.nasa.gov/apod)
  std::string title, explanation, credit;
  std::string image;     // picture without query, NASA's image server scales it; empty = none (video day)
  time_t published = 0;  // UTC
};

struct Photo {  // decoded RGB888 image (any size, layout crops/scales it)
  const uint8_t* rgb = nullptr;
  int w = 0, h = 0;
};

// Ventilation coach (see air.h): what to do and the numbers behind it
struct AirAdvice {
  enum Kind { NONE, DRY, COOL } kind = NONE;  // DRY: get moisture out, COOL: let cool air in
  bool urgent = false;
  bool tail = false;  // only still on because of the hysteresis: no start threshold is exceeded now
  int minutes = 0;  // airing time, 0 = as long as it stays cooler outside
  bool rain = false;
  float tIn = NAN, rhIn = NAN, tOut = NAN, rhOut = NAN;
  float ahIn = NAN, ahOut = NAN;  // absolute humidity, g/m3
  float tWall = NAN, rhWall = NAN;  // estimated at the coldest spot of an outer wall (corner, reveal)
};

struct Person {
  std::string name;
  char figure = 'm';  // w = with long hair
  char state = '?';  // h = home, a = away, ? = unknown (see home.h)
};

struct Model {
  time_t now = 0;

  Weather weather;

  bool calOk = false;
  std::vector<CalEvent> events;  // sorted, already expanded for the visible window

  bool newsOk = false;
  NewsItem news;
  Photo photo;              // the news photo, or NASA's picture in apodMode
  bool apodMode = false;    // the news tile shows NASA's picture of the day instead of SRF (left button)
  bool apodOk = false;
  Apod apod;

  std::string fuelLabel = "Benzin", fuelStation = "Villoel";
  float fuelPrice = NAN;    // CHF per litre at the station, NAN = unknown
  float fuelAvg = NAN;      // Swiss average (TCS), NAN = unknown
  // is the extra trip to the station worth it? (see fuel::breakEvenLitres)
  float fuelDetourKm = NAN, fuelL100km = NAN;  // round trip, car's consumption
  float fuelFillLitres = 50;                   // typical amount per refuel

  float indoorTemp = NAN, indoorHum = NAN;
  AirAdvice air;            // ventilation coach
  std::vector<std::pair<time_t, float>> rhHistory;  // indoor humidity of the last refreshes, oldest first
  bool airOverlay = false;  // show it big, over the dashboard
  std::vector<Person> people;  // who is home, for the status line; empty = not set up
  Person guest;             // not in the status line; home during a party = bonus level
  bool party = false;       // everyone just got home: celebrate instead of the dashboard
  int batteryPct = -1;      // -1 = unknown
  bool usbPower = false;
  std::string status;       // short problem note for the footer, empty if all good
};
