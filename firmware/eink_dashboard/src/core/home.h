// Who is home: Home Assistant's answer for one sensor whose state has a letter per person,
// e.g. {"entity_id": "sensor.eingang", "state": "hha?", ...} (h = home, a = away, ? = unknown).
#pragma once
#include <stddef.h>
#include <string>

namespace home {

// The `n` letters and one more for the guest (attribute "gast"); all '?' if the answer is not usable
// (never "away" by mistake).
std::string parse(const char* json, size_t len, size_t n);

// All `n` are home now, and one of them or the guest has just come: was away before (not: was unknown, as
// after a restart of Home Assistant).
bool allArrived(const std::string& before, const std::string& now, size_t n);

// All `n` are away for certain and the guest is not there either.
bool nobody(const std::string& letters, size_t n);

}  // namespace home
