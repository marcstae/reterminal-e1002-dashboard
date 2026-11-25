#include "timeutil.h"
#include <stdio.h>

namespace tu {

const char* const WEEKDAY[7] = {"Montag", "Dienstag", "Mittwoch", "Donnerstag", "Freitag", "Samstag", "Sonntag"};
const char* const WEEKDAY_SHORT[7] = {"Mo", "Di", "Mi", "Do", "Fr", "Sa", "So"};
const char* const MONTH[12] = {"Januar", "Februar", "M\xC3\xA4rz", "April", "Mai", "Juni",
                               "Juli", "August", "September", "Oktober", "November", "Dezember"};

int64_t daysFromCivil(int y, int m, int d) {  // H. Hinnant
  y -= m <= 2;
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned)(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (int64_t)doe - 719468;
}

void civilFromDays(int64_t z, int& y, int& m, int& d) {
  z += 719468;
  const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  const unsigned doe = (unsigned)(z - era * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const unsigned mp = (5 * doy + 2) / 153;
  d = (int)(doy - (153 * mp + 2) / 5 + 1);
  m = (int)(mp < 10 ? mp + 3 : mp - 9);
  y = (int)(yoe + era * 400 + (m <= 2));
}

int weekdayMon0(int64_t days) { return (int)(((days % 7) + 7 + 3) % 7); }  // 1970-01-01 = Thursday

int daysInMonth(int y, int m) {
  static const int dm[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) return 29;
  return dm[m - 1];
}

time_t utcMake(int y, int mo, int d, int h, int mi, int s) {
  return (time_t)(daysFromCivil(y, mo, d) * 86400 + h * 3600 + mi * 60 + s);
}

time_t localMake(int y, int mo, int d, int h, int mi, int s) {
  struct tm tm = {};
  tm.tm_year = y - 1900; tm.tm_mon = mo - 1; tm.tm_mday = d;
  tm.tm_hour = h; tm.tm_min = mi; tm.tm_sec = s; tm.tm_isdst = -1;
  return mktime(&tm);
}

int64_t localDay(time_t t) {
  struct tm tm;
  localtime_r(&t, &tm);
  return daysFromCivil(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
}

time_t localMidnight(int64_t day) {
  int y, m, d;
  civilFromDays(day, y, m, d);
  return localMake(y, m, d, 0, 0, 0);
}

int isoWeek(time_t t) {
  int64_t day = localDay(t);
  int wd = weekdayMon0(day);
  int64_t thursday = day - wd + 3;
  int y, m, d;
  civilFromDays(thursday, y, m, d);
  int64_t jan1 = daysFromCivil(y, 1, 1);
  return (int)((thursday - jan1) / 7 + 1);
}

std::string hhmm(time_t t) {
  struct tm tm;
  localtime_r(&t, &tm);
  char b[8];
  snprintf(b, sizeof b, "%02d:%02d", tm.tm_hour, tm.tm_min);
  return b;
}

}  // namespace tu
