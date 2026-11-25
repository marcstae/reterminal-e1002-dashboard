// Minimal iCalendar (RFC 5545) reader: VEVENTs incl. RRULE expansion
// (DAILY/WEEKLY/MONTHLY/YEARLY, INTERVAL, COUNT, UNTIL, BYDAY, BYMONTHDAY, BYMONTH),
// EXDATE, RECURRENCE-ID overrides and cancelled events. Times are interpreted in the
// process time zone (Europe/Zurich) unless given in UTC.
#pragma once
#include <stddef.h>
#include <vector>
#include "model.h"

namespace ics {

// Returns all occurrences overlapping [from, to), sorted by start (all-day first per day).
std::vector<CalEvent> parse(const char* data, size_t len, time_t from, time_t to);

}  // namespace ics
