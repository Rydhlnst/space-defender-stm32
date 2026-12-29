// Tiruan Arduino di laptop, cukup untuk menjalankan esp01s-web.ino yang asli.
// HTTP dan HMAC sungguhan, lewat bantu.mjs (Node).
#pragma once
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <cstdarg>
#include <string>
#include <windows.h>
#undef INPUT
#undef OUTPUT
#undef min
#undef max
typedef std::string String;
enum { LOW, HIGH, OUTPUT };
inline unsigned long millis() { return GetTickCount(); }
inline void pinMode(int, int) {}
inline void digitalWrite(int, int) {}
struct SerialT {
  std::string masuk; size_t i = 0;
  void begin(long) {}
  int available() { return (int)(masuk.size() - i); }
  int read() { return masuk[i++]; }
  void println(const char *s) { puts(s); }
  void printf(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); }
};
extern SerialT Serial;
struct EspT { uint32_t random() { return GetTickCount() ^ 0xE5000000u; } };
extern EspT ESP;
inline std::string bantu(const std::string &arg, const std::string &badan) {
  FILE *f = fopen("badan.tmp", "wb"); fwrite(badan.data(), 1, badan.size(), f); fclose(f);
  FILE *p = _popen(("node bantu.mjs " + arg).c_str(), "r");
  char b[200] = ""; fgets(b, sizeof b, p); _pclose(p);
  std::string s = b; while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
  return s;
}
