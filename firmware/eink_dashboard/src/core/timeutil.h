// Calendar arithmetic that does not depend on libc timegm() (missing on ESP32).
// Local time uses the process TZ (set to Europe/Zurich by firmware and preview).
#pragma once
#include <stdint.h>
#include <time.h>
#include <string>

namespace tu {

int64_t daysFromCivil(int y, int m, int d);           // days since 1970-01-01
void civilFromDays(int64_t z, int& y, int& m, int& d);
int weekdayMon0(int64_t days);                        // 0 = Monday ... 6 = Sunday
int daysInMonth(int y, int m);
time_t utcMake(int y, int mo, int d, int h, int mi, int s);
time_t localMake(int y, int mo, int d, int h, int mi, int s);
int64_t localDay(time_t t);                           // local civil day number
time_t localMidnight(int64_t day);                    // start of local day
int isoWeek(time_t t);

extern const char* const WEEKDAY[7];        // Montag ...
extern const char* const WEEKDAY_SHORT[7];  // Mo ...
extern const char* const MONTH[12];         // Januar ...
std::string hhmm(time_t t);

}  // namespace tu
