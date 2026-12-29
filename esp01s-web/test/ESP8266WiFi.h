#pragma once
#include "Arduino.h"
enum { WL_CONNECTED = 3, WIFI_STA = 1 };
struct WiFiT {
  bool ada = true;
  void persistent(bool) {} void mode(int) {} void setAutoReconnect(bool) {}
  void begin(const char *, const char *) {}
  int status() { return ada ? WL_CONNECTED : 0; }
};
extern WiFiT WiFi;
