// ESP-01S (ESP8266) untuk Space Defender rev C.
// Menerima JSON skor dari STM32 (USART2 PA2 -> RX ESP, 115.200 bps), lalu
// menampilkan papan skor lewat Wi-Fi.
// Pakai: sambungkan HP atau laptop ke Wi-Fi "SpaceDefender", buka http://192.168.4.1
// Arduino IDE: board "Generic ESP8266 Module", Flash Size "1MB (FS:none)".
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>

const char *WIFI_NAMA  = "SpaceDefender";
const char *WIFI_SANDI = "sukiliar123";    // minimal 8 karakter
const int LED = 2;                          // LED biru ESP-01S, menyala saat LOW

struct Main { unsigned long score, kills, time_s; unsigned no; };
// shortcut: skor hanya di RAM, hilang saat ESP mati; simpan ke flash bila perlu permanen
Main top[10];                               // 10 skor tertinggi, urut dari besar
int ntop;
Main akhir;                                 // permainan terakhir
unsigned jumlah;                            // banyak permainan sejak ESP menyala

ESP8266WebServer server(80);
char baris[80];
int nbaris;
unsigned long ledMati;

void simpan(const Main &m) {
  int i = ntop;
  if (i == 10) {                            // penuh: masuk hanya bila lebih besar dari urutan 10
    if (m.score <= top[9].score) return;
    i = 9;
  } else {
    ntop++;
  }
  while (i > 0 && top[i - 1].score < m.score) { top[i] = top[i - 1]; i--; }
  top[i] = m;
}

void terima(const char *s) {                // satu baris dari STM32
  Main m;
  // Format sama dengan USART2_SendScore() di firmware STM32
  if (sscanf(s, "{\"score\":%lu,\"kills\":%lu,\"time\":%lu}", &m.score, &m.kills, &m.time_s) != 3)
    return;                                 // bukan paket skor: abaikan
  m.no = ++jumlah;
  akhir = m;
  simpan(m);
  digitalWrite(LED, LOW);                   // kedip tanda skor diterima
  ledMati = millis() + 300;
}

void halaman() {
  char b[160];
  String h;
  h.reserve(3000);
  h += F("<!doctype html><html lang=id><meta charset=utf-8>"
         "<meta name=viewport content='width=device-width,initial-scale=1'>"
         "<meta http-equiv=refresh content=2><title>Papan Skor Space Defender</title><style>"
         "body{margin:0;background:#05080c;color:#eaf6ff;font:16px/1.5 ui-monospace,Consolas,Menlo,monospace}"
         "main{max-width:560px;margin:auto;padding:24px 16px}"
         "h1{margin:0;font-size:20px;letter-spacing:.12em;color:#4dd4ff}"
         "p{margin:4px 0 20px;color:#9fb2c4}"
         ".k{border:1px solid #1d3247;border-radius:12px;padding:16px;margin-bottom:24px}"
         ".k b{display:block;font-size:44px;line-height:1.1;color:#ffe066}"
         "h2{margin:0 0 8px;font-size:16px;color:#9fb2c4;font-weight:400}"
         "table{width:100%;border-collapse:collapse}"
         "th,td{padding:10px 8px;text-align:right;border-bottom:1px solid #1d3247}"
         "th:first-child,td:first-child{text-align:left}"
         "th{color:#9fb2c4;font-weight:400;font-size:14px}"
         "tr.baru td{color:#ffe066}"
         "</style><main><h1>SPACE DEFENDER</h1><p>Papan skor kelompok Suki Liar</p>");
  if (!jumlah) {
    h += F("<div class=k>Belum ada permainan. Skor muncul di sini sekitar 2 detik setelah Game Over.</div>");
  } else {
    snprintf(b, sizeof b, "<div class=k><h2>Permainan terakhir (ke-%u)</h2><b>%lu</b>%lu musuh, %lu:%02lu menit</div>",
             akhir.no, akhir.score, akhir.kills, akhir.time_s / 60, akhir.time_s % 60);
    h += b;
    h += F("<h2>10 skor tertinggi</h2><table><tr><th>Peringkat</th><th>Skor</th><th>Musuh</th><th>Lama</th></tr>");
    for (int i = 0; i < ntop; i++) {
      const Main &m = top[i];
      snprintf(b, sizeof b, "<tr%s><td>%d</td><td>%lu</td><td>%lu</td><td>%lu:%02lu</td></tr>",
               m.no == akhir.no ? " class=baru" : "", i + 1, m.score, m.kills, m.time_s / 60, m.time_s % 60);
      h += b;
    }
    h += F("</table>");
  }
  h += F("</main>");
  server.send(200, "text/html", h);
}

void setup() {
  Serial.begin(115200);                     // RX dari PA2 STM32
  pinMode(LED, OUTPUT);
  digitalWrite(LED, HIGH);
  WiFi.mode(WIFI_AP);
  WiFi.softAP(WIFI_NAMA, WIFI_SANDI);       // alamat ESP: 192.168.4.1
  server.on("/", halaman);
  server.begin();
}

void loop() {
  server.handleClient();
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
  if (ledMati && (long)(millis() - ledMati) >= 0) { digitalWrite(LED, HIGH); ledMati = 0; }
}
