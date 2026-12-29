#pragma once
#include "Arduino.h"
#include "WiFiClientSecure.h"
extern int gagalkan;                       // berapa POST berikutnya yang jawabannya "hilang"
struct HTTPClient {
  std::string url, tanda;
  void setTimeout(int) {}
  bool begin(BearSSL::WiFiClientSecure &, const char *u) { url = u; return true; }
  void addHeader(const char *k, const String &v) { if (!strcmp(k, "X-Tanda")) tanda = v; }
  int POST(const char *b) {
    int kode = atoi(bantu("post " + (getenv("URL_UJI") ? std::string(getenv("URL_UJI")) : url) + " " + tanda, b).c_str());
    if (gagalkan > 0) { gagalkan--; return -11; }
    return kode;
  }
  void end() {}
};
