#include "home.h"
#include <ArduinoJson.h>

namespace home {

std::string parse(const char* json, size_t len, size_t n) {
  JsonDocument doc;
  std::string s;
  if (!deserializeJson(doc, json, len)) s = doc["state"] | "";
  if (s.size() == n && s.find_first_not_of("ha?") == std::string::npos) return s;
  return std::string(n, '?');  // also "unavailable" / "unknown" while Home Assistant starts
}

bool allArrived(const std::string& before, const std::string& now) {
  return !now.empty() && now.find_first_not_of('h') == std::string::npos && before.find('a') != std::string::npos;
}

}  // namespace home
