// Menjalankan esp01s-web.ino yang asli di laptop. Skor sungguhan masuk ke URL_SKOR.
//   g++ -std=gnu++11 -I. uji.cpp -o uji.exe, lalu uji.exe < skor.txt
// Baris skor dibaca dari stdin, misalnya keluaran uji.exe --main milik firmware STM32.
#include "Arduino.h"
#include "ESP8266WiFi.h"
SerialT Serial; EspT ESP; WiFiT WiFi; int gagalkan;
#include "../esp01s-web.ino"
static void jalan(unsigned long ms) { unsigned long t = millis(); while (millis() - t < ms) { loop(); Sleep(1); } }
static int gagal;
static void ok(bool b, const char *s) { printf("%s  %s\n", b ? "LULUS" : "GAGAL", s); gagal += !b; }
int main() {
  setvbuf(stdout, NULL, _IONBF, 0);
  char b[128], skor[128] = "";
  while (fgets(b, sizeof b, stdin)) if (char *p = strstr(b, "{\"score\"")) strcpy(skor, p);
  if (!strchr(skor, '\n')) strcat(skor, "\n");
  setup();
  Serial.masuk += "\x1b\x7f sampah boot ESP\n{\"score\":rusak}\n" + std::string(200, 'x') + "\n";
  jalan(50);
  ok(nantre == 0 && jumlah == 0, "baris bukan skor diabaikan");
  WiFi.ada = false;
  Serial.masuk += skor;
  jalan(100);
  ok(nantre == 1, "Wi-Fi putus: skor disimpan di antrean");
  WiFi.ada = true; gagalkan = 1;
  unsigned long t = millis();
  while (nantre && millis() - t < 30000) { loop(); Sleep(1); }
  ok(nantre == 0 && gagalkan == 0, "jawaban pertama hilang: dikirim ulang sampai diterima website");
  printf("ID %08lx\n", (unsigned long)acak);
  return gagal;
}
