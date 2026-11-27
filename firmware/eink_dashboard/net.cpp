#include "net.h"
#include <HTTPClient.h>
#include <LittleFS.h>
#include <NetworkClientSecure.h>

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
  explicit BufStream(Buf& b) : b_(b) {}
  size_t write(uint8_t c) override { return b_.append(&c, 1) ? 1 : 0; }
  size_t write(const uint8_t* p, size_t n) override { return b_.append(p, n) ? n : 0; }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() override {}
 private:
  Buf& b_;
};

bool httpGet(const String& url, Buf& out, size_t maxBytes) {
  for (int attempt = 0; attempt < 2; attempt++) {
    out.clear();
    NetworkClientSecure client;
    client.useBuiltinCACertBundle();
    HTTPClient http;
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    http.setTimeout(15000);
    http.setUserAgent("eink-dashboard/1.0");
    // plain "identity": some servers (tcs.ch) answer the default "identity;q=1,chunked;q=0.1,*;q=0" with gzip
    http.setAcceptEncoding("identity");
    if (!http.begin(client, url)) continue;
    int code = http.GET();
    if (code == HTTP_CODE_OK) {
      BufStream sink(out);
      int n = http.writeToStream(&sink);
      http.end();
      bool gzip = out.len >= 2 && out.data[0] == 0x1f && out.data[1] == 0x8b;  // compressed anyway: unusable
      if (n > 0 && out.len > 0 && out.len <= maxBytes && !gzip) return true;
      LOG("  body error %d (%u bytes%s)\n", n, (unsigned)out.len, gzip ? ", gzip" : "");
    } else {
      LOG("  HTTP %d\n", code);
      http.end();
    }
    delay(500);
  }
  out.clear();
  return false;
}

// cache last good downloads on LittleFS, so a failed fetch still shows recent data
static void cacheStore(const char* name, const Buf& b) {
  File f = LittleFS.open(String("/") + name, "w");
  if (!f) return;
  f.write(b.data, b.len);
  f.close();
}
static bool cacheLoad(const char* name, Buf& b) {
  File f = LittleFS.open(String("/") + name, "r");
  if (!f) return false;
  b.clear();
  uint8_t tmp[2048];
  while (f.available()) {
    int n = f.read(tmp, sizeof tmp);
    if (n <= 0 || !b.append(tmp, n)) break;
  }
  f.close();
  return b.len > 0;
}
bool fetchCached(const char* name, const String& url, Buf& b, bool& fromCache) {
  fromCache = false;
  uint32_t t0 = millis();
  if (httpGet(url, b)) {
    LOG("  %s: %u bytes in %u ms\n", name, (unsigned)b.len, (unsigned)(millis() - t0));
    cacheStore(name, b);
    return true;
  }
  fromCache = cacheLoad(name, b);
  LOG("  %s: download failed, cache %s\n", name, fromCache ? "used" : "empty");
  return fromCache;
}

