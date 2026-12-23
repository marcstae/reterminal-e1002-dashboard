// One "wake-up" with net.cpp: every argument is a request, every line of output its result.
//   URL            httpGet             secret:URL     httpGet with the access token's header
//   until:URL      httpGetUntil "</item>"             stream:URL   httpStream (the firmware update)
//   fetch:URL      fetchCached "x", usable = begins with "body"    prefer / online: netPreferCache(true / false)
//   wait:MS                                           spoil:       the cached copy of "x" becomes unusable
#include <arpa/inet.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include <chrono>
#include "../../firmware/eink_dashboard/net.h"
#include "NetworkClient.h"

unsigned long millis() {
  static const auto t0 = std::chrono::steady_clock::now();
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
}
void delay(uint32_t ms) { usleep(ms * 1000); }
struct Err : Print { size_t write(uint8_t c) override { fputc(c, stderr); return 1; } } g_err;
Print& Serial = g_err;
extern "C" {
char* ltoa(long v, char* s, int b) { sprintf(s, b == 16 ? "%lx" : "%ld", v); return s; }
char* ultoa(unsigned long v, char* s, int b) { sprintf(s, b == 16 ? "%lx" : "%lu", v); return s; }
char* lltoa(long long v, char* s, int b) { sprintf(s, b == 16 ? "%llx" : "%lld", v); return s; }
char* ulltoa(unsigned long long v, char* s, int b) { sprintf(s, b == 16 ? "%llx" : "%llu", v); return s; }
char* utoa(unsigned v, char* s, int b) { return ultoa(v, s, b); }
char* itoa(int v, char* s, int b) { return ltoa(v, s, b); }
char* dtostrf(double v, signed char w, unsigned char p, char* s) { sprintf(s, "%*.*f", w, p, v); return s; }
}

int NetworkClient::connect(const char*, uint16_t, int32_t) {
  stop();
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_port = htons(atoi(getenv("NET_PORT")));
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  fd_ = socket(AF_INET, SOCK_STREAM, 0);
  int on = 1;
  setsockopt(fd_, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
  if (::connect(fd_, (sockaddr*)&a, sizeof a) != 0) { stop(); return 0; }
  fcntl(fd_, F_SETFL, O_NONBLOCK);
  return 1;
}
void NetworkClient::stop() { if (fd_ >= 0) ::close(fd_); fd_ = -1; rx_.clear(); }
bool NetworkClient::fill() {
  char b[4096];
  while (fd_ >= 0) {
    ssize_t n = recv(fd_, b, sizeof b, 0);
    if (n > 0) rx_.append(b, n);
    else return n < 0 && errno == EAGAIN;
  }
  return false;
}
int NetworkClient::available() { fill(); return (int)rx_.size(); }
uint8_t NetworkClient::connected() {
  if (!fill() && rx_.empty()) { stop(); return 0; }
  return 1;
}
int NetworkClient::read() { uint8_t c; return available() && readBytes((char*)&c, 1) ? c : -1; }
int NetworkClient::peek() { return available() ? (uint8_t)rx_[0] : -1; }
size_t NetworkClient::readBytes(char* p, size_t n) {
  n = std::min(n, (size_t)available());
  memcpy(p, rx_.data(), n);
  rx_.erase(0, n);
  return n;
}
size_t NetworkClient::write(const uint8_t* p, size_t n) { ssize_t k = fd_ < 0 ? -1 : send(fd_, p, n, 0); return k < 0 ? 0 : k; }

struct Sink : Stream {
  std::string s;
  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t* p, size_t n) override { s.append((const char*)p, n); return n; }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() override {}
};

int main(int argc, char** argv) {
  const HttpHeader token[] = {{"X-Secret", "token"}};
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i], how = a.substr(0, a.find(':')), url = a.substr(a.find(':') + 1);
    Buf b;
    bool ok, cached = false;
    if (how == "prefer" || how == "online") { netPreferCache(how == "prefer"); continue; }
    if (how == "spoil") { b.append((const uint8_t*)"junk", 4); cacheStore("x", b); continue; }
    if (how == "wait") { delay(atoi(url.c_str())); continue; }
    if (how == "stream") {
      Sink s;
      ok = httpStream(url.c_str(), s, token, 1);
      b.append((const uint8_t*)s.s.data(), s.s.size());
    } else if (how == "until") ok = httpGetUntil(url.c_str(), b, "</item>", 100000);
    else if (how == "secret") ok = httpGet(url.c_str(), b, 100000, token, 1);
    else if (how == "fetch") ok = fetchCached("x", url.c_str(), b, cached, [](const Buf& x) { return !strncmp((const char*)x.data, "body", 4); });
    else ok = httpGet(a.c_str(), b, 100000);
    printf("%s%s %zu %.24s\n", ok ? "ok" : "fail", cached ? " cached" : "", b.len, b.data ? (const char*)b.data : "");
  }
}
