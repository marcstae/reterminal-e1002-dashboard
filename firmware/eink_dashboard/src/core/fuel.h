// Fuel price from a station's price page (HTML), e.g. villoel.ch/preise:
//   "Bleifrei 95:   1.750 Fr./L"
#pragma once
#include <stddef.h>

namespace fuel {

// Price per litre that follows the first occurrence of `label` (tags and
// entities in between are skipped). NAN if there is no plausible number.
float parse(const char* html, size_t len, const char* label);

}  // namespace fuel
