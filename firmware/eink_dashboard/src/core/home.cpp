#include "home.h"
#include <ArduinoJson.h>

namespace home {

std::string parse(const char* json, size_t len, size_t n) {
  JsonDocument doc;
  std::string s, guest;
  if (!deserializeJson(doc, json, len)) { s = doc["state"] | ""; guest = doc["attributes"]["gast"] | ""; }
  if (s.size() == n && s.find_first_not_of("ha?") == std::string::npos)
    return s + (guest == "h" || guest == "a" ? guest : "?");
  return std::string(n + 1, '?');  // also "unavailable" / "unknown" while Home Assistant starts
}

bool allArrived(const std::string& before, const std::string& now, size_t n) {
  if (!n || now.size() <= n || now.find_first_not_of('h') < n) return false;
  return before.find('a') < (now[n] == 'h' ? n + 1 : n);
}

}  // namespace home
