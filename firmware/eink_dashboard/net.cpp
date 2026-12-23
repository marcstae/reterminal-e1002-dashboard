#include "net.h"
#include <HTTPClient.h>
#include <LittleFS.h>
#include <NetworkClientSecure.h>
#include <memory>

#define LOG(...) Serial.printf(__VA_ARGS__)

bool Buf::append(const uint8_t* p, size_t n) {
  if (len + n + 1 > cap) {
    size_t nc = cap ? cap * 2 : 64 * 1024;
    while (nc < len + n + 1) nc *= 2;
    uint8_t* d = (uint8_t*)ps_realloc(data, nc);
    if (!d) return false;
    data = d;
    cap = nc;
  }
  memcpy(data + len, p, n);
  len += n;
  data[len] = 0;
  return true;
}
void Buf::clear() { free(data); data = nullptr; len = cap = 0; }

class BufStream : public Stream {  // sink for HTTPClient::writeToStream (handles chunked encoding)
 public:
  BufStream(Buf& b, size_t max) : b_(b), max_(max) {}
  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t* p, size_t n) override {  // stops a too big answer already while it arrives
    return b_.len + n <= max_ && b_.append(p, n) ? n : 0;
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() override {}
 private:
  Buf& b_;
  size_t max_;
};

class UntilStream : public Stream {  // like BufStream, but stops the download after `marker`
 public:
  UntilStream(Buf& b, const char* marker, size_t max) : b_(b), marker_(marker), max_(max) {}
  bool found() const { return found_; }
  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t* p, size_t n) override {
    if (found_ || b_.len + n > max_) return 0;
    size_t from = b_.len > strlen(marker_) ? b_.len - strlen(marker_) : 0;  // a marker split across chunks
    if (!b_.append(p, n)) return 0;
    found_ = strstr((const char*)b_.data + from, marker_) != nullptr;
    return found_ ? 0 : n;  // 0 makes HTTPClient stop reading: the rest is not needed
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() override {}
 private:
  Buf& b_;
  const char* marker_;
  size_t max_;
  bool found_ = false;
};

static uint32_t g_deadline = 0;
void netDeadline(uint32_t msSinceBoot) { g_deadline = msSinceBoot; }
static bool g_preferCache = false;
void netPreferCache(bool on) { g_preferCache = on; }

// One GET; the body goes into `sink`. code = HTTP status (or a negative HTTPClient error).
// The connection stays open for the next request to the same server (a new one costs 1-2 s of Wi-Fi), but only
// after a complete answer. Another server gets a new HTTPClient: no header or login can reach the wrong one.
static bool request(const String& url, Stream& sink, const HttpHeader* headers, size_t nHeaders, int& code) {
  static NetworkClientSecure client;
  static std::unique_ptr<HTTPClient> http;
  static String origin;
  const String to = url.substring(0, url.indexOf('/', 8));  // https://host
  if (to != origin) http.reset();
  origin = to;
  code = -1;
  for (bool kept = http != nullptr;; kept = false) {
    if (!http) {
      client.useBuiltinCACertBundle();
      client.setHandshakeTimeout(15);  // seconds; the default of 120 s would eat the watchdog's budget
      http.reset(new HTTPClient);
      http->setTimeout(15000);
      http->setUserAgent("eink-dashboard/1.0");
      // plain "identity": some servers (tcs.ch) answer the default "identity;q=1,chunked;q=0.1,*;q=0" with gzip
      http->setAcceptEncoding("identity");
    }
    // Access credentials belong only to the configured OTA origin.
    http->setFollowRedirects(nHeaders ? HTTPC_DISABLE_FOLLOW_REDIRECTS : HTTPC_STRICT_FOLLOW_REDIRECTS);
    if (!http->begin(client, url)) break;
    for (size_t i = 0; i < nHeaders; i++) http->addHeader(headers[i].name, headers[i].value);
    code = http->GET();
    if (code < 0 && kept) {  // the server had closed the kept connection: once more with a new one
      http.reset();
      continue;
    }
    if (code != HTTP_CODE_OK) break;
    const int n = http->writeToStream(&sink);
    if (n <= 0) {
      if (n < 0) code = n;
      break;
    }
    http->end();
    return true;
  }
  http.reset();  // the rest of this answer must not be taken for the next one
  return false;
}

bool httpGet(const String& url, Buf& out, size_t maxBytes, const HttpHeader* headers, size_t nHeaders) {
  for (int attempt = 0; attempt < 2; attempt++) {
    out.clear();
    if (g_deadline && millis() >= g_deadline) {
      LOG("  no time left for downloads\n");
      return false;
    }
    BufStream sink(out, maxBytes);
    int code;
    bool ok = request(url, sink, headers, nHeaders, code);
    bool gzip = out.len >= 2 && out.data[0] == 0x1f && out.data[1] == 0x8b;  // compressed anyway: unusable
    if (ok && out.len > 0 && !gzip) return true;
    if (code == HTTP_CODE_OK || code < 0) LOG("  body error %d (%u bytes%s)\n", code, (unsigned)out.len, gzip ? ", gzip" : "");
    else LOG("  HTTP %d\n", code);
    if (code >= 400 && code < 500) break;  // the same answer again on a second try: save the time
    delay(500);
  }
  out.clear();
  return false;
}

bool httpStream(const String& url, Stream& sink, const HttpHeader* headers, size_t nHeaders) {
  int code;
  if (request(url, sink, headers, nHeaders, code)) return true;
  LOG("  HTTP %d\n", code);
  return false;
}

bool httpGetUntil(const String& url, Buf& out, const char* marker, size_t maxBytes) {
  for (int attempt = 0; attempt < 2; attempt++) {
    out.clear();
    if (g_deadline && millis() >= g_deadline) {
      LOG("  no time left for downloads\n");
      return false;
    }
    UntilStream sink(out, marker, maxBytes);
    int code;
    request(url, sink, nullptr, 0, code);
    if (sink.found()) return true;
    LOG("  HTTP %d, %u bytes without %s\n", code, (unsigned)out.len, marker);
    if (code >= 400 && code < 500) break;
    delay(500);
  }
  out.clear();
  return false;
}

// cache last good downloads on LittleFS, so a failed fetch still shows recent data
void cacheStore(const char* name, const Buf& b, const char* key) {
  // One atomic file keeps a picture and its URL together, even if power fails mid-write.
  const String path = String("/") + name;
  const String tmp = path + ".tmp";
  File f = LittleFS.open(tmp, "w");
  if (!f) return;
  const size_t prefix = key ? strlen(key) + 1 : 0;
  bool ok = (!key || f.write((const uint8_t*)key, prefix) == prefix) && f.write(b.data, b.len) == b.len;
  f.close();
  if (!ok || !LittleFS.rename(tmp, path)) LittleFS.remove(tmp);
}
bool cacheLoad(const char* name, Buf& b, const char* key) {
  File f = LittleFS.open(String("/") + name, "r");
  if (!f) return false;
  b.clear();
  const size_t prefix = key ? strlen(key) + 1 : 0;
  for (size_t i = 0; i < prefix; ++i)
    if (f.read() != (uint8_t)key[i]) return false;
  const size_t expected = f.size() - f.position();
  uint8_t tmp[2048];
  while (f.available()) {
    int n = f.read(tmp, sizeof tmp);
    if (n <= 0 || !b.append(tmp, n)) break;
  }
  f.close();
  return b.len > 0 && b.len == expected;
}
bool fetchCached(const char* name, const String& url, Buf& b, bool& fromCache,
                 const std::function<bool(const Buf&)>& usable) {
  fromCache = false;
  if (g_preferCache && cacheLoad(name, b) && usable(b)) return true;
  uint32_t t0 = millis();
  if (httpGet(url, b)) {
    if (usable(b)) {  // only a complete, readable copy replaces the last good one
      LOG("  %s: %u bytes in %u ms\n", name, (unsigned)b.len, (unsigned)(millis() - t0));
      cacheStore(name, b);
      return true;
    }
    LOG("  %s: %u bytes, not usable\n", name, (unsigned)b.len);
  }
  fromCache = cacheLoad(name, b) && usable(b);
  LOG("  %s: download failed, cache %s\n", name, fromCache ? "used" : "empty");
  return fromCache;
}

