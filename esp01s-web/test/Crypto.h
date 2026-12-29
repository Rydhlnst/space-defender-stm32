#pragma once
#include "Arduino.h"
namespace experimental { namespace crypto { struct SHA256 {
  static String hmac(const String &m, const void *k, size_t n, size_t) { return bantu("hmac " + std::string((const char *)k, n), m); }
}; } }
