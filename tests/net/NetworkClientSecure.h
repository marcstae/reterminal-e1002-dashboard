#pragma once
#include "NetworkClient.h"
struct NetworkClientSecure : NetworkClient {
  void useBuiltinCACertBundle() {}
  void setHandshakeTimeout(unsigned long) {}
  void setCACert(const char*) {}
  void setCertificate(const char*) {}
  void setPrivateKey(const char*) {}
  void setInsecure() {}
};
