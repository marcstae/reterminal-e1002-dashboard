#include "ics.h"
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <string>
#include "text.h"
#include "timeutil.h"

namespace ics {
namespace {

struct ITime {
  bool valid = false, date = false, utc = false;
  int y = 0, mo = 0, d = 0, h = 0, mi = 0, s = 0;
  time_t t = 0;
};

struct ByDay { int ord; int wd; };  // ord 0 = every; wd 0 = Monday

struct RRule {
  bool valid = false;
  enum { DAILY, WEEKLY, MONTHLY, YEARLY } freq = DAILY;
  int interval = 1, count = 0;
  bool hasUntil = false;
  time_t until = 0;
  std::vector<ByDay> byday;
  std::vector<int> bymonthday, bymonth;
};

struct Raw {
  std::string uid, summary, location, rrule, status;
  ITime start, end;
  long duration = -1;
  std::vector<ITime> exdates;
  ITime recurrenceId;
};

ITime parseTime(const std::string& v, const std::string& params) {
  ITime t;
  if (v.size() < 8) return t;
  t.y = atoi(v.substr(0, 4).c_str());
  t.mo = atoi(v.substr(4, 2).c_str());
  t.d = atoi(v.substr(6, 2).c_str());
  if (t.y < 1900 || t.mo < 1 || t.mo > 12 || t.d < 1 || t.d > 31) return t;
  t.date = v.size() < 15 || (params.find("VALUE=DATE") != std::string::npos && v.find('T') == std::string::npos);
  if (!t.date) {
    t.h = atoi(v.substr(9, 2).c_str());
    t.mi = atoi(v.substr(11, 2).c_str());
    t.s = atoi(v.substr(13, 2).c_str());
    t.utc = v.size() >= 16 && v[15] == 'Z';
  }
  // TZID other than ours is treated as local time (good enough for a home calendar)
  t.t = t.utc ? tu::utcMake(t.y, t.mo, t.d, t.h, t.mi, t.s) : tu::localMake(t.y, t.mo, t.d, t.h, t.mi, t.s);
  t.valid = true;
  return t;
}

long parseDuration(const std::string& v) {  // P1DT2H30M, PT45M, P1W
  long sign = 1, total = 0, num = 0;
  bool timePart = false;
  for (char c : v) {
    if (c == '-') sign = -1;
    else if (c >= '0' && c <= '9') num = num * 10 + (c - '0');
    else if (c == 'T') timePart = true;
    else {
      switch (c) {
        case 'W': total += num * 7 * 86400; break;
        case 'D': total += num * 86400; break;
        case 'H': total += num * 3600; break;
        case 'M': total += timePart ? num * 60 : 0; break;
        case 'S': total += num; break;
      }
      num = 0;
    }
  }
  return sign * total;
}

int weekdayIdx(const std::string& s) {
  static const char* const n[7] = {"MO", "TU", "WE", "TH", "FR", "SA", "SU"};
  for (int i = 0; i < 7; i++)
    if (s == n[i]) return i;
  return -1;
}

std::vector<std::string> split(const std::string& s, char sep) {
  std::vector<std::string> out;
  size_t a = 0;
  for (;;) {
    size_t b = s.find(sep, a);
    out.push_back(s.substr(a, b == std::string::npos ? std::string::npos : b - a));
    if (b == std::string::npos) break;
    a = b + 1;
  }
  return out;
}

RRule parseRule(const std::string& v) {
  RRule r;
  for (auto& kv : split(v, ';')) {
    size_t eq = kv.find('=');
    if (eq == std::string::npos) continue;
    std::string k = kv.substr(0, eq), val = kv.substr(eq + 1);
    if (k == "FREQ") {
      if (val == "DAILY") r.freq = RRule::DAILY;
      else if (val == "WEEKLY") r.freq = RRule::WEEKLY;
      else if (val == "MONTHLY") r.freq = RRule::MONTHLY;
      else if (val == "YEARLY") r.freq = RRule::YEARLY;
      else return r;  // HOURLY etc. unsupported
      r.valid = true;
    } else if (k == "INTERVAL") r.interval = std::max(1, atoi(val.c_str()));
    else if (k == "COUNT") r.count = atoi(val.c_str());
    else if (k == "UNTIL") {
      ITime u = parseTime(val, "");
      if (u.valid) {
        r.hasUntil = true;
        r.until = u.date ? tu::localMake(u.y, u.mo, u.d, 23, 59, 59) : u.t;
      }
    } else if (k == "BYDAY") {
      for (auto& d : split(val, ',')) {
        if (d.size() < 2) continue;
        int wd = weekdayIdx(d.substr(d.size() - 2));
        if (wd < 0) continue;
        int ord = d.size() > 2 ? atoi(d.substr(0, d.size() - 2).c_str()) : 0;
        r.byday.push_back({ord, wd});
      }
    } else if (k == "BYMONTHDAY") {
      for (auto& d : split(val, ',')) r.bymonthday.push_back(atoi(d.c_str()));
    } else if (k == "BYMONTH") {
      for (auto& d : split(val, ',')) r.bymonth.push_back(atoi(d.c_str()));
    }
  }
  return r;
}

bool contains(const std::vector<int>& v, int x) { return std::find(v.begin(), v.end(), x) != v.end(); }

bool byDayMatches(const RRule& r, int y, int m, int d, int wd, bool allowOrdinal) {
  for (auto& b : r.byday) {
    if (b.wd != wd) continue;
    if (b.ord == 0 || !allowOrdinal) return true;
    int nth = (d - 1) / 7 + 1;
    int nthFromEnd = (tu::daysInMonth(y, m) - d) / 7 + 1;
    if ((b.ord > 0 && nth == b.ord) || (b.ord < 0 && nthFromEnd == -b.ord)) return true;
  }
  return false;
}

bool monthDayMatches(const RRule& r, int y, int m, int d) {
  int dim = tu::daysInMonth(y, m);
  for (int md : r.bymonthday)
    if ((md > 0 && md == d) || (md < 0 && dim + md + 1 == d)) return true;
  return false;
}

// Does civil day `day` (y-m-d) produce an occurrence of a rule anchored at start day `s0`?
bool matches(const RRule& r, int64_t day, int64_t s0, int sy, int sm, int sd) {
  int y, m, d;
  tu::civilFromDays(day, y, m, d);
  int wd = tu::weekdayMon0(day);
  if (!r.bymonth.empty() && !contains(r.bymonth, m)) return false;
  switch (r.freq) {
    case RRule::DAILY:
      if ((day - s0) % r.interval) return false;
      if (!r.byday.empty() && !byDayMatches(r, y, m, d, wd, false)) return false;
      if (!r.bymonthday.empty() && !monthDayMatches(r, y, m, d)) return false;
      return true;
    case RRule::WEEKLY: {
      int64_t w0 = s0 - tu::weekdayMon0(s0), w = day - wd;
      if (((w - w0) / 7) % r.interval) return false;
      if (r.byday.empty()) return wd == tu::weekdayMon0(s0);
      return byDayMatches(r, y, m, d, wd, false);
    }
    case RRule::MONTHLY: {
      int md = (y * 12 + m) - (sy * 12 + sm);
      if (md % r.interval) return false;
      if (!r.byday.empty()) return byDayMatches(r, y, m, d, wd, true) &&
                                   (r.bymonthday.empty() || monthDayMatches(r, y, m, d));
      if (!r.bymonthday.empty()) return monthDayMatches(r, y, m, d);
      return d == sd;
    }
    case RRule::YEARLY: {
      if ((y - sy) % r.interval) return false;
      if (r.bymonth.empty() && m != sm) return false;
      if (!r.byday.empty()) return byDayMatches(r, y, m, d, wd, true);
      if (!r.bymonthday.empty()) return monthDayMatches(r, y, m, d);
      return d == sd;
    }
  }
  return false;
}

std::string unescape(const std::string& v) {
  std::string o;
  for (size_t i = 0; i < v.size(); i++) {
    if (v[i] == '\\' && i + 1 < v.size()) {
      char n = v[++i];
      o += (n == 'n' || n == 'N') ? ' ' : n;
    } else o += v[i];
  }
  return o;
}

void addOccurrence(std::vector<CalEvent>& out, const Raw& r, time_t st, time_t en, time_t from, time_t to) {
  if (en <= st) en = st + (r.start.date ? 86400 : 0);
  bool overlaps = (en > from || (en == st && st >= from)) && st < to;
  if (!overlaps) return;
  CalEvent e;
  e.title = text::sanitize(r.summary.empty() ? std::string("(ohne Titel)") : r.summary);
  e.location = text::sanitize(r.location);
  e.start = st;
  e.end = en;
  e.allDay = r.start.date;
  out.push_back(e);
}

bool sameInstant(const ITime& a, time_t t, bool allDay) {
  if (!a.valid) return false;
  if (allDay || a.date) return tu::localDay(a.t) == tu::localDay(t);
  return a.t == t;
}

void expand(std::vector<CalEvent>& out, const Raw& r, const std::vector<ITime>& overridden, time_t from, time_t to) {
  const ITime& s = r.start;
  long dur;
  if (r.end.valid) dur = (long)(r.end.t - s.t);
  else if (r.duration >= 0) dur = r.duration;
  else dur = s.date ? 86400 : 0;

  // all-day: count whole days, a day at the DST change has 23 or 25 hours
  const int days = (int)((dur + 43200) / 86400);

  RRule rule = r.rrule.empty() ? RRule() : parseRule(r.rrule);
  if (!rule.valid) {
    addOccurrence(out, r, s.t, s.date ? tu::localMake(s.y, s.mo, s.d + days, 0, 0, 0) : s.t + dur, from, to);
    return;
  }
  // local wall-clock of the anchor (recurrences keep local time across DST, RFC 5545)
  struct tm lt;
  localtime_r(&s.t, &lt);
  int sy = lt.tm_year + 1900, sm = lt.tm_mon + 1, sd = lt.tm_mday;
  if (s.date) { sy = s.y; sm = s.mo; sd = s.d; }
  int64_t s0 = tu::daysFromCivil(sy, sm, sd);
  int64_t last = tu::localDay(to) + 1;
  int n = 0;
  for (int64_t day = s0; day <= last; day++) {
    if (!matches(rule, day, s0, sy, sm, sd) && day != s0) continue;
    n++;
    if (rule.count && n > rule.count) break;
    int y, m, d;
    tu::civilFromDays(day, y, m, d);
    time_t st = s.date ? tu::localMake(y, m, d, 0, 0, 0) : tu::localMake(y, m, d, lt.tm_hour, lt.tm_min, lt.tm_sec);
    if (rule.hasUntil && st > rule.until) break;
    if (st >= to) break;
    bool skip = false;
    for (auto& ex : r.exdates) if (sameInstant(ex, st, s.date)) { skip = true; break; }
    for (auto& ov : overridden) if (!skip && sameInstant(ov, st, s.date)) skip = true;
    if (skip) continue;
    time_t en = s.date ? tu::localMake(y, m, d + days, 0, 0, 0) : st + dur;
    addOccurrence(out, r, st, en, from, to);
  }
}

}  // namespace

std::vector<CalEvent> parse(const char* data, size_t len, time_t from, time_t to) {
  std::vector<Raw> events;
  Raw cur;
  int depth = 0;  // nesting inside VEVENT (VALARM etc.)
  bool inEvent = false;

  size_t i = 0;
  std::string line;
  auto nextPhysical = [&](std::string& out) -> bool {
    if (i >= len) return false;
    size_t a = i;
    while (i < len && data[i] != '\n') i++;
    size_t b = i;
    if (i < len) i++;
    if (b > a && data[b - 1] == '\r') b--;
    out.assign(data + a, b - a);
    return true;
  };
  std::string phys;
  bool havePending = nextPhysical(line);
  while (havePending) {
    // unfold continuation lines
    for (;;) {
      size_t save = i;
      if (!nextPhysical(phys)) { havePending = false; break; }
      if (!phys.empty() && (phys[0] == ' ' || phys[0] == '\t')) { line += phys.substr(1); continue; }
      i = save;
      break;
    }
    std::string logical = line;
    if (havePending) havePending = nextPhysical(line);

    size_t colon = std::string::npos;
    bool q = false;
    for (size_t k = 0; k < logical.size(); k++) {
      if (logical[k] == '"') q = !q;
      else if (logical[k] == ':' && !q) { colon = k; break; }
    }
    if (colon == std::string::npos) continue;
    std::string head = logical.substr(0, colon), value = logical.substr(colon + 1);
    size_t semi = head.find(';');
    std::string name = head.substr(0, semi), params = semi == std::string::npos ? "" : head.substr(semi + 1);

    if (name == "BEGIN") {
      if (value == "VEVENT" && !inEvent) { inEvent = true; depth = 0; cur = Raw(); }
      else if (inEvent) depth++;
      continue;
    }
    if (name == "END") {
      if (inEvent && depth > 0) depth--;
      else if (inEvent && value == "VEVENT") { inEvent = false; if (cur.start.valid) events.push_back(cur); }
      continue;
    }
    if (!inEvent || depth > 0) continue;
    if (name == "UID") cur.uid = value;
    else if (name == "SUMMARY") cur.summary = unescape(value);
    else if (name == "LOCATION") cur.location = unescape(value);
    else if (name == "STATUS") cur.status = value;
    else if (name == "RRULE") cur.rrule = value;
    else if (name == "DTSTART") cur.start = parseTime(value, params);
    else if (name == "DTEND") cur.end = parseTime(value, params);
    else if (name == "DURATION") cur.duration = parseDuration(value);
    else if (name == "RECURRENCE-ID") cur.recurrenceId = parseTime(value, params);
    else if (name == "EXDATE")
      for (auto& v : split(value, ',')) { ITime t = parseTime(v, params); if (t.valid) cur.exdates.push_back(t); }
  }

  std::vector<CalEvent> out;
  for (auto& r : events) {
    if (r.status == "CANCELLED") continue;
    if (r.recurrenceId.valid) {  // modified single instance: a plain event of its own
      Raw single = r;
      single.rrule.clear();
      expand(out, single, {}, from, to);
      continue;
    }
    std::vector<ITime> overridden;
    if (!r.rrule.empty())
      for (auto& o : events)
        if (o.recurrenceId.valid && o.uid == r.uid) overridden.push_back(o.recurrenceId);
    expand(out, r, overridden, from, to);
  }
  std::sort(out.begin(), out.end(), [](const CalEvent& a, const CalEvent& b) {
    int64_t da = tu::localDay(a.start), db = tu::localDay(b.start);
    if (da != db) return da < db;
    if (a.allDay != b.allDay) return a.allDay;
    if (a.start != b.start) return a.start < b.start;
    return a.title < b.title;
  });
  return out;
}

}  // namespace ics
