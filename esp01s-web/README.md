# ESP-01S ke website leaderboard

Website: https://space-defender-leaderboard.vercel.app

STM32 (USART2, PA2) → RX ESP-01S → Wi-Fi → HTTPS → website di Vercel → database Neon.
Kabel dan program STM32 tidak berubah.

## Upload

1. Buka `config.h`, isi `WIFI_NAMA` dan `WIFI_SANDI`. Harus Wi-Fi 2,4 GHz tanpa halaman login (hotspot HP bisa).
2. Pasang ESP-01S di programmer CH340 dalam mode flash (GPIO0 ke GND).
3. Buka `esp01s-web.ino` di Arduino IDE. Board **Generic ESP8266 Module**, Flash Size **1MB (FS:none)**, lalu Upload.
4. Lepas GPIO0 dari GND, cabut lalu colok lagi.

Tanpa Arduino IDE: buka folder ini di VS Code (PlatformIO), atau dari terminal di folder ini jalankan `python -m platformio run -t upload`, lalu `python -m platformio device monitor` untuk Serial Monitor.

## Cek komunikasi tanpa STM32

Buka Serial Monitor, 115200 baud, akhir baris **Newline**. Tunggu `WIFI TERSAMBUNG`, lalu ketik:

    {"score":120,"kills":9,"time":63}

`KIRIM 201` berarti skor sudah masuk website. Setelah itu pindahkan ESP-01S ke rangkaian.

| Yang terlihat | Artinya |
|---|---|
| LED berkedip terus | Belum dapat Wi-Fi: cek nama, sandi, dan 2,4 GHz |
| LED padam | Wi-Fi tersambung, siap |
| LED menyala sebentar | Sedang mengirim skor |
| `KIRIM 401` | `KUNCI_ESP` di `config.h` beda dengan yang di Vercel |
| `KIRIM` angka minus | Internet putus, dicoba lagi tiap 5 detik |

Saat Wi-Fi putus, 10 skor terakhir menunggu di ESP dan dikirim begitu tersambung. Kalau ESP dimatikan, antrean itu hilang.

Papan skor tanpa internet (ESP membuat Wi-Fi sendiri) tetap ada di folder `esp01s-leaderboard`.
