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

AirAdvice advise(float tIn, float rhIn, float tOut, float rhOut, float windKmh, float precipMm, float fRsi,
                 bool wasActive) {
  AirAdvice a;
  if (isnan(tIn) || isnan(rhIn) || isnan(tOut) || isnan(rhOut)) return a;
  a.tIn = tIn; a.rhIn = rhIn; a.tOut = tOut; a.rhOut = rhOut;
  a.ahIn = absHumidity(tIn, rhIn);
  a.ahOut = absHumidity(tOut, rhOut);
  a.rain = !isnan(precipMm) && precipMm >= 0.3f;
  float wind = isnan(windKmh) ? 0 : windKmh;
  // humidity at the coldest spot of an outer wall (only colder than the room when it is colder outside)
  a.tWall = tOut < tIn ? tOut + fRsi * (tIn - tOut) : tIn;
  a.rhWall = 100.0f * a.ahIn / absHumidity(a.tWall, 100.0f);
  // 1) moisture: humid in the room or at the cold wall, and the outdoor air really takes water away
  // (mould limit at the wall: 80 %, urgent from 85 %; in the room: 62 %, urgent from 70 %)
  bool humid = rhIn >= (wasActive ? 58 : 62) || a.rhWall >= (wasActive ? 76 : 80);
  if (humid && a.ahOut <= a.ahIn - 1.0f) {
    a.kind = AirAdvice::DRY;
    a.urgent = rhIn >= 70 || a.rhWall >= 85;
    a.minutes = airingMinutes(tOut, wind);
    return a;
  }
  // 2) heat: warm inside, clearly cooler outside and not muggier
  if (tIn >= (wasActive ? 25 : 26) && tOut <= tIn - (wasActive ? 1.5f : 3.0f) && a.ahOut <= a.ahIn + 2.0f) {
    a.kind = AirAdvice::COOL;
    a.urgent = tIn >= 28;
    a.minutes = 0;
  }
  return a;
}

}  // namespace air
