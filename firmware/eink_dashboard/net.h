// HTTPS download into PSRAM (certificate-checked) + LittleFS cache of last good copies.
#pragma once
#include <Arduino.h>
#include <functional>

struct Buf {  // growable PSRAM buffer, always NUL-terminated
  Buf() = default;
  Buf(const Buf&) = delete;
  Buf& operator=(const Buf&) = delete;
  ~Buf() { clear(); }
  uint8_t* data = nullptr;
  size_t len = 0, cap = 0;
  bool append(const uint8_t* p, size_t n);
  void clear();
};

// No download starts after this many ms since boot (0 = no limit): the 3-minute watchdog must
// still leave time for the panel refresh, even when servers hang.
void netDeadline(uint32_t msSinceBoot);
// fetchCached: true = take the cached copy as if just downloaded, go online only without a usable one.
void netPreferCache(bool on);
struct HttpHeader {  // extra request header, e.g. the update server's access token (only sent where given)
  const char* name;
  const char* value;
};
bool httpGet(const String& url, Buf& out, size_t maxBytes = 3 * 1024 * 1024, const HttpHeader* headers = nullptr,
             size_t nHeaders = 0);
// Download only up to and including the first `marker` (e.g. "</item>" of a long feed), then hang up.
bool httpGetUntil(const String& url, Buf& out, const char* marker, size_t maxBytes);
// Last good copies on LittleFS (also for data that is not fetched on every wake-up).
bool cacheLoad(const char* name, Buf& b, const char* key = nullptr);
void cacheStore(const char* name, const Buf& b, const char* key = nullptr);
// One try, the body goes straight into `sink` (for the firmware update: too big for a buffer).
bool httpStream(const String& url, Stream& sink, const HttpHeader* headers, size_t nHeaders);
// Download; a copy that passes `usable` is stored in the cache, otherwise the cached copy is loaded
// (and checked the same way). `usable` may also take the data over (parse it into the model).
bool fetchCached(const char* name, const String& url, Buf& b, bool& fromCache,
                 const std::function<bool(const Buf&)>& usable);
