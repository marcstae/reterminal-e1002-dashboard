// Fuel price from a station's price page (HTML), e.g. villoel.ch/preise:
//   "Bleifrei 95:   1.750 Fr./L"
#pragma once
#include <stddef.h>
#include <time.h>

namespace fuel {

// Price per litre that follows the first occurrence of `label` (tags and
// entities in between are skipped). NAN if there is no plausible number.
float parse(const char* html, size_t len, const char* label);

// Swiss average from the TCS price table, whose cards read
//   "Datum | 24.11.2026 | Bleifrei 95 | 1.83 | Bleifrei 98 | 1.94 | ..."
// Value for `label` of the newest date (local midnight into *date). NAN if none.
float parseTcsAverage(const char* html, size_t len, const char* label, time_t* date);

// Litres to buy at `station` so that its lower price pays for the fuel of the extra trip
// (detourKm there and back, car using l100km litres per 100 km) compared to `reference`.
// INFINITY if the station is not cheaper, NAN if a price is unknown.
float breakEvenLitres(float station, float reference, float detourKm, float l100km);

}  // namespace fuel
