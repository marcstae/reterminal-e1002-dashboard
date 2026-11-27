#include "fuel.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <string>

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

}  // namespace fuel
