#pragma once
#include "Arduino.h"
class File {  // a file in memory
 public:
  File(std::string* s = nullptr) : s_(s) {}
  explicit operator bool() const { return s_; }
  size_t write(const uint8_t* p, size_t n) { s_->append((const char*)p, n); return n; }
  int read() { return pos_ < s_->size() ? (uint8_t)(*s_)[pos_++] : -1; }
  int read(uint8_t* p, size_t n) { n = std::min(n, s_->size() - pos_); memcpy(p, s_->data() + pos_, n); pos_ += n; return (int)n; }
  size_t size() const { return s_->size(); }
  size_t position() const { return pos_; }
  int available() const { return (int)(s_->size() - pos_); }
  void close() {}
 private:
  std::string* s_;
  size_t pos_ = 0;
};
struct {
  std::map<std::string, std::string> f;
  File open(const String& p, const char* mode) {
    if (*mode == 'w') f[p.c_str()].clear();
    auto i = f.find(p.c_str());
    return i == f.end() ? File() : File(&i->second);
  }
  bool rename(const String& a, const String& b) { f[b.c_str()] = f[a.c_str()]; return f.erase(a.c_str()); }
  bool remove(const String& p) { return f.erase(p.c_str()); }
} static LittleFS;
