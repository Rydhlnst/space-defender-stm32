# Leaderboard online

Website: https://space-defender-leaderboard.vercel.app

Yang terpasang sekarang (29 Desember 2026):
STM32 → UART → ESP-01S (firmware AT bawaan) → Wi-Fi → laptop (`penerus.mjs`) → HTTPS → website.

## Setiap kali main

1. Nyalakan Wi-Fi yang ditulis di `esp01s-web/config.h`, sambungkan laptop ke Wi-Fi itu.
2. Buka terminal di folder `web-leaderboard`, jalankan `node --env-file=.env.local penerus.mjs`, biarkan terbuka.
3. Nyalakan konsol. Terminal menulis `ESP tersambung`, lalu `Masuk website` tiap selesai main.

GPIO0 ESP tidak boleh tersambung ke GND saat dinyalakan.

## Ganti Wi-Fi atau alamat IP laptop berubah

ESP menyimpan nama Wi-Fi dan alamat IP laptop, jadi harus diatur ulang lewat ST-Link:

1. Isi Wi-Fi baru di `esp01s-web/config.h`, sambungkan laptop ke Wi-Fi itu, jalankan `penerus.mjs`.
2. Cabut lalu colok VCC ESP (GPIO0 lepas).
3. Di folder `esp01s-web/jembatan-stm32`, jalankan `openocd -f jembatan.cfg` (ada di `%USERPROFILE%\.platformio\packages\tool-openocd\bin`). Layar game jadi putih, itu normal.
4. Di terminal lain di folder yang sama, jalankan `python keluar.py`, lalu `python siap.py`.
5. Tutup openocd, tekan reset di BlackPill. Game jalan lagi.

## Cara tanpa laptop

Isi ESP dengan `esp01s-web.ino` (lihat `esp01s-web/README.md`). Perlu GPIO0 ke GND sekali saat upload, setelah itu ESP mengirim langsung ke website.
