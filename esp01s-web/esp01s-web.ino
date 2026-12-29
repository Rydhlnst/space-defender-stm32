// ESP-01S (ESP8266) untuk Space Defender: jembatan UART ke website leaderboard.
// Menerima JSON skor dari STM32 (USART2 PA2 -> RX ESP, 115.200 bps), lalu
// mengirimnya lewat Wi-Fi dan HTTPS ke URL_SKOR.
// Arduino IDE: board "Generic ESP8266 Module", Flash Size "1MB (FS:none)".
// LED biru: berkedip = mencari Wi-Fi, padam = siap, menyala = sedang mengirim.
// Serial Monitor 115200 (Newline) menampilkan status. Uji tanpa STM32 dengan
// mengetik {"score":120,"kills":9,"time":63}
#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClientSecure.h>
#include <Crypto.h>
#include "config.h"

const int LED = 2;                          // LED biru ESP-01S, menyala saat LOW
const int MAKS_ANTRE = 10;

struct Main { unsigned long score, kills, time_s, no; };
// shortcut: antrean di RAM, hilang saat ESP mati; simpan ke flash bila perlu permanen
Main antre[MAKS_ANTRE];
int nantre;
unsigned long jumlah;                       // nomor permainan sejak ESP menyala
uint32_t acak;                              // pembeda tiap ESP menyala, bagian dari id
unsigned long cobaLagi;                     // millis() paling cepat untuk percobaan berikutnya
bool tersambung;

char baris[80];
int nbaris;
BearSSL::WiFiClientSecure klien;
BearSSL::Session sesi;                      // skor berikutnya tidak mengulang jabat tangan TLS penuh

void terima(const char *s) {                // satu baris dari STM32
  Main m;
  // Format sama dengan USART2_SendScore() di firmware STM32
  if (sscanf(s, "{\"score\":%lu,\"kills\":%lu,\"time\":%lu}", &m.score, &m.kills, &m.time_s) != 3)
    return;                                 // bukan paket skor: abaikan
  m.no = ++jumlah;
  if (nantre == MAKS_ANTRE) {               // penuh: buang yang paling lama
    memmove(antre, antre + 1, sizeof(Main) * --nantre);
    Serial.println("ANTREAN PENUH, skor terlama dibuang");
  }
  antre[nantre++] = m;
  cobaLagi = millis();                      // kirim sekarang juga
  Serial.printf("SKOR DITERIMA %lu\n", m.score);
}

void kirim() {                              // kirim skor terdepan di antrean
  const Main &m = antre[0];
  char badan[128];
  snprintf(badan, sizeof badan, "{\"id\":\"%08lx-%lu\",\"score\":%lu,\"kills\":%lu,\"time\":%lu}",
           (unsigned long)acak, m.no, m.score, m.kills, m.time_s);
  digitalWrite(LED, LOW);
  HTTPClient http;
  http.setTimeout(8000);
  int kode = -1;
  if (http.begin(klien, URL_SKOR)) {
    http.addHeader("Content-Type", "application/json");
    http.addHeader("X-Tanda", experimental::crypto::SHA256::hmac(badan, KUNCI_ESP, strlen(KUNCI_ESP), 32));
    kode = http.POST(badan);
    http.end();
  }
  digitalWrite(LED, HIGH);
  // 400 = isi skor ditolak, mengirim ulang tidak akan berhasil. Selain itu coba lagi.
  if (kode == 200 || kode == 201 || kode == 400) memmove(antre, antre + 1, sizeof(Main) * --nantre);
  else cobaLagi = millis() + 5000;
  Serial.printf("KIRIM %d, sisa antrean %d\n", kode, nantre);
}

void setup() {
  Serial.begin(115200);                     // RX dari PA2 STM32
  pinMode(LED, OUTPUT);
  digitalWrite(LED, HIGH);
  acak = ESP.random();
  // shortcut: sertifikat server tidak diperiksa (perlu jam dan CA yang bisa berganti);
  // kunci tidak pernah dikirim, hanya tanda HMAC-nya, jadi penyadap tidak bisa memalsukan skor
  klien.setInsecure();
  klien.setSession(&sesi);
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_NAMA, WIFI_SANDI);
}

void loop() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n') {
      baris[nbaris] = 0;
      terima(baris);
      nbaris = 0;
    } else if (nbaris < (int)sizeof baris - 1) {
      baris[nbaris++] = c;
    } else {
      nbaris = 0;                           // baris terlalu panjang: buang
    }
  }
  bool ada = WiFi.status() == WL_CONNECTED;
  if (ada != tersambung) {
    tersambung = ada;
    Serial.println(ada ? "WIFI TERSAMBUNG" : "WIFI PUTUS");
    digitalWrite(LED, HIGH);
  }
  if (!ada) digitalWrite(LED, millis() / 250 % 2);
  else if (nantre && (long)(millis() - cobaLagi) >= 0) kirim();
}
