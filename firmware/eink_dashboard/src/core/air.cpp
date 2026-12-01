#include "air.h"
#include <math.h>

namespace air {

float absHumidity(float tC, float rh) {
  float es = 6.112f * expf(17.67f * tC / (tC + 243.5f));  // saturation vapour pressure, hPa
  return es * rh * 2.1674f / (273.15f + tC);
}

int airingMinutes(float tOut, float windKmh) {
  // about 5 min in winter (UBA), 3-5 in frost or wind, longer when it is mild
  int m = tOut <= -5 ? 4 : tOut <= 5 ? 5 : tOut <= 10 ? 8 : tOut <= 15 ? 12 : tOut <= 20 ? 15 : 20;
  if (windKmh >= 25) m = (m * 7 + 5) / 10;  // wind exchanges the air faster
  return m < 3 ? 3 : m;
}

static float meanTemp(const Weather& w, time_t from, time_t to) {  // hours starting in [from, to)
  float sum = 0;
  int n = 0;
  for (auto& h : w.hours)
    if (h.t >= from && h.t < to && !isnan(h.temp)) { sum += h.temp; n++; }
  return n >= 6 ? sum / n : NAN;
}

float outdoorMean24(const Weather& w, time_t now) {
  float past = meanTemp(w, now - 24 * 3600 + 1, now + 1);  // the last 24 hours, the current one included
  return isnan(past) ? meanTemp(w, now - 3600 + 1, now + 24 * 3600) : past;
}

AirAdvice advise(float tIn, float rhIn, float tOut, float rhOut, float windKmh, float precipMm, float fRsi,
                 AirAdvice::Kind prev, float tOutWall) {
  AirAdvice a;
  if (isnan(tIn) || isnan(rhIn) || isnan(tOut) || isnan(rhOut)) return a;
  a.tIn = tIn; a.rhIn = rhIn; a.tOut = tOut; a.rhOut = rhOut;
  a.ahIn = absHumidity(tIn, rhIn);
  a.ahOut = absHumidity(tOut, rhOut);
  a.rain = !isnan(precipMm) && precipMm >= 0.3f;
  float wind = isnan(windKmh) ? 0 : windKmh;
  // humidity at the coldest spot of an outer wall (only colder than the room when it is colder outside);
  // the wall follows the outdoor temperature of the day, not of the hour
  float tw = isnan(tOutWall) ? tOut : tOutWall;
  a.tWall = tw < tIn ? tw + fRsi * (tIn - tw) : tIn;
  a.rhWall = 100.0f * a.ahIn / absHumidity(a.tWall, 100.0f);
  // 1) moisture: humid in the room or at the cold wall, and the outdoor air really takes water away
  // (mould limit at the wall: 80 %, urgent from 85 %; in the room: 62 %, urgent from 70 %)
  bool start = rhIn >= 62 || a.rhWall >= 80;
  bool keep = prev == AirAdvice::DRY && (rhIn >= 58 || a.rhWall >= 76);
  if ((start || keep) && a.ahOut <= a.ahIn - 1.0f) {
    a.kind = AirAdvice::DRY;
    a.tail = !start;
    a.urgent = rhIn >= 70 || a.rhWall >= 85;
    a.minutes = airingMinutes(tOut, wind);
    return a;
  }
  // 2) heat: warm inside, clearly cooler outside and not muggier
  bool hot = tIn >= 26 && tOut <= tIn - 3.0f;
  bool warm = prev == AirAdvice::COOL && tIn >= 25 && tOut <= tIn - 1.5f;
  if ((hot || warm) && a.ahOut <= a.ahIn + 2.0f) {
    a.kind = AirAdvice::COOL;
    a.tail = !hot;
    a.urgent = tIn >= 28;
    a.minutes = 0;
  }
  return a;
}

}  // namespace air
