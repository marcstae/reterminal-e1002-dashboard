// The TLS client as a plain socket: every host is the test server on 127.0.0.1:$NET_PORT (it sees the Host header).
#pragma once
#include "Arduino.h"
class NetworkClient : public Stream {
 public:
  ~NetworkClient() { stop(); }
  int connect(const char* host, uint16_t port, int32_t timeout = 5000);
  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t* p, size_t n) override;
  int available() override;
  int read() override;
  int peek() override;
  size_t readBytes(char* p, size_t n) override;
  size_t readBytes(uint8_t* p, size_t n) { return readBytes((char*)p, n); }
  void flush() override {}
  void clear() {}  // as in NetworkClientSecure: does nothing
  void stop();
  uint8_t connected();
 private:
  bool fill();  // what has arrived; false = closed by the server
  int fd_ = -1;
  std::string rx_;
};
