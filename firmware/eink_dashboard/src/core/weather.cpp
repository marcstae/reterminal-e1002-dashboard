#include "weather.h"
#include <ArduinoJson.h>
#include <stdio.h>
#include "timeutil.h"

namespace weather {

std::string url(double lat, double lon) {
  char b[640];
  snprintf(b, sizeof b,
           "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
           "&current=temperature_2m,relative_humidity_2m,apparent_temperature,is_day,precipitation,"
           "weather_code,wind_speed_10m,wind_gusts_10m"
           "&hourly=temperature_2m,precipitation_probability,precipitation,weather_code,is_day"
           "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max,"
           "precipitation_sum,sunrise,sunset"
           "&timezone=Europe%%2FZurich&timeformat=unixtime&forecast_days=6&past_hours=24&forecast_hours=36",
           lat, lon);
  return b;
}

static float f(JsonVariantConst v) { return v.isNull() ? NAN : v.as<float>(); }

bool parse(const char* json, size_t len, Weather& w) {
  JsonDocument doc;
  if (deserializeJson(doc, json, len)) return false;
  JsonObjectConst cur = doc["current"];
  if (cur.isNull()) return false;
  w.temp = f(cur["temperature_2m"]);
  w.feels = f(cur["apparent_temperature"]);
  w.humidity = f(cur["relative_humidity_2m"]);
  w.wind = f(cur["wind_speed_10m"]);
  w.gust = f(cur["wind_gusts_10m"]);
  w.precip = f(cur["precipitation"]);
  w.code = cur["weather_code"] | -1;
  w.isDay = (cur["is_day"] | 1) != 0;

  JsonObjectConst h = doc["hourly"];
  JsonArrayConst ht = h["time"];
  w.hours.clear();
  for (size_t i = 0; i < ht.size(); i++) {
    WeatherHour x;
    x.t = (time_t)ht[i].as<long long>();
    x.temp = f(h["temperature_2m"][i]);
    x.pop = f(h["precipitation_probability"][i]);
    x.precip = f(h["precipitation"][i]);
    x.code = h["weather_code"][i] | -1;
    x.isDay = (h["is_day"][i] | 1) != 0;
    w.hours.push_back(x);
  }

  JsonObjectConst d = doc["daily"];
  JsonArrayConst dt = d["time"];
  w.days.clear();
  for (size_t i = 0; i < dt.size(); i++) {
    WeatherDay x;
    x.date = (time_t)dt[i].as<long long>();
    x.code = d["weather_code"][i] | -1;
    x.tmax = f(d["temperature_2m_max"][i]);
    x.tmin = f(d["temperature_2m_min"][i]);
    x.pop = f(d["precipitation_probability_max"][i]);
    x.psum = f(d["precipitation_sum"][i]);
    x.sunrise = (time_t)(d["sunrise"][i] | 0LL);
    x.sunset = (time_t)(d["sunset"][i] | 0LL);
    w.days.push_back(x);
  }
  w.ok = !isnan(w.temp) && !w.days.empty();
  return w.ok;
}

void dropPastDays(Weather& w, time_t now) {
  int64_t today = tu::localDay(now);
  while (!w.days.empty() && tu::localDay(w.days.front().date) < today) w.days.erase(w.days.begin());
}

const char* describe(int c, bool day) {
  switch (c) {
    case 0: return day ? "Sonnig" : "Klar";
    case 1: return day ? "Meist sonnig" : "Meist klar";
    case 2: return "Teilweise bewölkt";
    case 3: return "Bedeckt";
    case 45: return "Nebel";
    case 48: return "Raureifnebel";
    case 51: return "Leichter Niesel";
    case 53: return "Nieselregen";
    case 55: return "Starker Niesel";
    case 56: case 57: return "Gefrierender Niesel";
    case 61: return "Leichter Regen";
    case 63: return "Regen";
    case 65: return "Starker Regen";
    case 66: case 67: return "Gefrierender Regen";
    case 71: return "Leichter Schneefall";
    case 73: return "Schneefall";
    case 75: return "Starker Schneefall";
    case 77: return "Schneegriesel";
    case 80: return "Leichte Schauer";
    case 81: return "Regenschauer";
    case 82: return "Heftige Schauer";
    case 85: return "Schneeschauer";
    case 86: return "Starke Schneeschauer";
    case 95: return "Gewitter";
    case 96: case 99: return "Gewitter mit Hagel";
    default: return "";
  }
}

}  // namespace weather
