#include "fuel.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include "timeutil.h"

namespace fuel {

float parse(const char* html, size_t len, const char* label) {
  std::string doc(html, len);
  const size_t ll = strlen(label);
  for (size_t at = doc.find(label); at != std::string::npos; at = doc.find(label, at + ll)) {
    // skip ":", blanks, markup and entities (&nbsp;) up to the first digit. At most a short
    // word ("Fr.", "CHF") may come in between, so a missing price never picks up the next one.
    size_t i = at + ll, end = i + 300 < doc.size() ? i + 300 : doc.size();
    int visible = 0;
    while (i < end && !(doc[i] >= '0' && doc[i] <= '9') && visible <= 4) {
      char ch = doc[i];
      if (ch == '<') { size_t e = doc.find('>', i); if (e == std::string::npos) break; i = e + 1; }
      else if (ch == '&') { size_t e = doc.find(';', i); if (e == std::string::npos || e - i > 8) { visible++; i++; } else i = e + 1; }
      else { if (ch != ' ' && ch != ':' && ch != '\t' && ch != '\n' && ch != '\r') visible++; i++; }
    }
    std::string num;
    while (i < end && ((doc[i] >= '0' && doc[i] <= '9') || doc[i] == '.' || doc[i] == ',')) {
      num += doc[i] == ',' ? '.' : doc[i];
      i++;
    }
    if (num.empty()) continue;
    float v = strtof(num.c_str(), nullptr);
    if (v > 0.5f && v < 5.0f) return v;  // CHF per litre, anything else is a misread
  }
  return NAN;
}

namespace {

// Visible text between tags, trimmed, &nbsp; as blank: calls f(segment) for each non-empty one.
template <class F>
void segments(const char* html, size_t len, F f) {
  std::string cur;
  auto flush = [&]() {
    size_t a = cur.find_first_not_of(" \t\r\n"), b = cur.find_last_not_of(" \t\r\n");
    if (a != std::string::npos) f(cur.substr(a, b - a + 1));
    cur.clear();
  };
  for (size_t i = 0; i < len; i++) {
    char ch = html[i];
    if (ch == '<') {
      flush();
      const char* e = (const char*)memchr(html + i, '>', len - i);
      if (!e) break;
      i = e - html;
    } else if (ch == '&' && len - i > 6 && strncmp(html + i, "&nbsp;", 6) == 0) {
      cur += ' ';
      i += 5;
    } else {
      cur += ch;
    }
  }
  flush();
}

bool isDate(const std::string& s, int& d, int& m, int& y) {
  char rest;
  return sscanf(s.c_str(), "%d.%d.%d%c", &d, &m, &y, &rest) == 3 && d >= 1 && d <= 31 && m >= 1 && m <= 12 &&
         y >= 2000 && y < 2100;
}

bool isNumber(const std::string& s, float& v) {
  if (s.empty() || s.size() > 8) return false;
  for (char c : s)
    if (!((c >= '0' && c <= '9') || c == '.' || c == ',')) return false;
  std::string t = s;
  for (auto& c : t) if (c == ',') c = '.';
  v = strtof(t.c_str(), nullptr);
  return true;
}

}  // namespace

float parseTcsAverage(const char* html, size_t len, const char* label, time_t* date) {
  float best = NAN;
  int64_t bestDay = -1, day = -1;  // date of the current card
  bool want = false;               // label seen, next number is its value
  segments(html, len, [&](const std::string& seg) {
    int d, m, y;
    float v;
    if (isDate(seg, d, m, y)) { day = tu::daysFromCivil(y, m, d); want = false; }
    else if (want) {  // the value must follow its label directly
      want = false;
      if (isNumber(seg, v) && v > 0.5f && v < 5.0f && day > bestDay) { bestDay = day; best = v; }
    } else if (seg == label) want = day >= 0;
  });
  if (date) *date = bestDay >= 0 ? tu::localMidnight(bestDay) : 0;
  return best;
}

float breakEvenLitres(float station, float reference, float detourKm, float l100km) {
  if (isnan(station) || isnan(reference) || isnan(detourKm) || isnan(l100km)) return NAN;
  float saving = reference - station;  // CHF per litre
  if (saving <= 0) return INFINITY;
  float tripCost = detourKm * l100km / 100.0f * station;
  return tripCost / saving;
}

}  // namespace fuel
