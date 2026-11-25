// Open-Meteo forecast (no API key). MeteoSwiss ICON-CH models are part of the
// default "best_match" blend for Switzerland.
#pragma once
#include <stddef.h>
#include <string>
#include "model.h"

namespace weather {

std::string url(double lat, double lon);
bool parse(const char* json, size_t len, Weather& out);
const char* describe(int wmoCode, bool isDay);  // German description

}  // namespace weather
