// HTTPS download into PSRAM (certificate-checked) + LittleFS cache of last good copies.
#pragma once
#include <Arduino.h>

struct Buf {  // growable PSRAM buffer, always NUL-terminated
  uint8_t* data = nullptr;
  size_t len = 0, cap = 0;
  bool append(const uint8_t* p, size_t n);
  void clear();
};

bool httpGet(const String& url, Buf& out, size_t maxBytes = 3 * 1024 * 1024);
// Download; on success store in cache, on failure load the cached copy.
bool fetchCached(const char* name, const String& url, Buf& b, bool& fromCache);
