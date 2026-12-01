// Ventilation coach: should the windows be opened now?
// Rules from consumer and environment agencies (Verbraucherzentrale, UBA, BFE, see README):
//  * airing only removes moisture if the outdoor air holds less water: compare the absolute
//    humidity, not the percentage (cold winter air at 85 % is much drier than room air at 60 %)
//  * room humidity 40-60 % is comfortable; what counts for mould is the humidity right at the
//    coldest spot of an outer wall: from ~80 % there mould grows (DIN 4108-2). That spot's
//    temperature follows from the temperature factor fRsi: tWall = tOut + fRsi * (tIn - tOut);
//    new buildings reach fRsi >= 0.70, older ones (corners, window reveals) often only ~0.6.
//    Advice from 80 % at that spot (or 62 % in the room), urgent from 85 % (or 70 %).
//  * short and wide open ("Stosslüften"): about 5 min in winter, shorter in frost or wind,
//    longer when it is mild
//  * in heat: open when it is cooler outside (night, early morning), keep closed otherwise
#pragma once
#include "model.h"

namespace air {

float absHumidity(float tC, float rh);  // g water per m3 of air (Magnus formula)
int airingMinutes(float tOut, float windKmh);

// What to do now. fRsi: temperature factor of the weakest spot of the outer walls.
// prev: the advice of the previous refresh (hysteresis, so it does not flicker; each kind only keeps
// itself going); an advice that only goes on because of the hysteresis is marked `tail` (no big
// reminder for it).
// tOutWall: the outdoor temperature the wall follows - a massive wall reacts slowly, so the mean of
// the last 24 hours, not the cold morning hour (NAN = use tOut).
AirAdvice advise(float tIn, float rhIn, float tOut, float rhOut, float windKmh, float precipMm, float fRsi,
                 AirAdvice::Kind prev, float tOutWall = NAN);

// Mean outdoor temperature of the last 24 hours (the weather download includes them); without
// enough past hours (an old cache) the next 24 hours stand in. NAN if there are none.
float outdoorMean24(const Weather& w, time_t now);

}  // namespace air
