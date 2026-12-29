# Firmware Space Defender rev C (5 tombol)

Untuk STM32F411CEU6 BlackPill dengan TFT 2,2" ILI9341 dan ESP-01S. Pin dan alurnya sama dengan laporan tugas besar. Versi ini hanya memakai 5 tombol.

| Folder | Isi |
|---|---|
| `firmware-stm32/src/main.c` | Program STM32 (CMSIS, tanpa HAL), di-upload lewat ST-Link |
| `firmware-stm32/test/` | Uji di laptop dengan register tiruan |
| `esp01s-leaderboard/` | Program ESP-01S (Arduino IDE), papan skor lewat Wi-Fi |
| `esp01s-web/` | Program ESP-01S yang mengirim skor ke website leaderboard |
| `web-leaderboard/` | Website leaderboard (Vercel) |

## Sambungan

| BlackPill | Ke | Fungsi |
|---|---|---|
| PA0 | SW1 Tembak/Start, kaki lain ke GND | EXTI0 |
| PA1 | SW2 Atas, ke GND | EXTI1 |
| PB5 | SW3 Bawah, ke GND | EXTI5 |
| PB6 | SW4 Kiri, ke GND | EXTI6 |
| PB7 | SW5 Kanan, ke GND | EXTI7 |
| PA5 | SCK TFT (lewat R6 47 Ω) | SPI1 SCK |
| PA7 | SDI TFT (lewat R7 47 Ω) | SPI1 MOSI |
| PA4 | CS TFT | GPIO |
| PA6 | RESET TFT | GPIO |
| PB0 | DC TFT | GPIO |
| 3V3 | VCC dan LED TFT | daya + lampu latar |
| PB1 | R2 1 kΩ ke basis Q1 (buzzer) | TIM3 CH4 PWM |
| PA2 | RX adapter ESP-01S | USART2 TX, 115.200 bps |
| PA3 | TX adapter ESP-01S | USART2 RX |

Tombol tidak perlu resistor karena memakai pull-up internal. SDO TFT tidak disambung. Adapter ESP-01S diberi 5 V dari rel +5V dan GND bersama.

## Tombol

- **Atas, Bawah, Kiri, Kanan**: pesawat bergerak selama tombol ditahan. Ketukan singkat menggeser satu langkah.
- **Tembak**: di menu untuk mulai, saat main untuk menembak (tahan = menembak terus), setelah skor terkirim untuk kembali ke menu.
- **Debounce 20 ms**: EXTI mencatat saat tombol mulai ditekan, lalu loop utama memeriksa apakah pin masih rendah 20 ms kemudian. Tombol juga harus terlepas 20 ms sebelum tekanan berikutnya dihitung, jadi kontak yang bergetar tidak terhitung dua kali.

## Alur

1. **Menu** — Tekan **Tembak** untuk mode manual atau **Atas** untuk tembak otomatis. Saat bermain, indikator di kanan bawah menyala saat pin tombol terbaca rendah.
2. **Main** — Mulai dengan 3 nyawa. Musuh biasa memberi 10 poin. Hancurkan musuh berikutnya dalam 75 langkah (sekitar 2,5 detik) untuk menaikkan kombo hingga 4×. Saat terkena serangan, kombo putus dan pesawat terlindung selama 25 langkah (sekitar 0,8 detik).
3. **Game Over**: skor tampil 2 detik, semua tombol diabaikan.
4. **Kirim skor** — Game mengirim skor sekali ke ESP-01S. Untuk kembali ke menu, tekan **Tembak** atau, dalam mode otomatis, **Atas**. Rekor sesi di layar tersimpan sampai BlackPill direset atau dimatikan.

## Pesawat dan penyelamatan

Di menu, tekan **Kiri** untuk Nova atau **Kanan** untuk Orbit. Tekan Tembak untuk mulai manual, atau Atas untuk tembak otomatis.

Setiap musuh biasa yang hancur dan setiap peluru biasa yang mengenai bos mengisi satu dari empat ruas energi saat jurus sedang tidak aktif. Saat tulisan TEMBAK muncul di samping meter, lepaskan lalu tekan lagi tombol **Tembak** untuk menggunakan jurus. Ini juga berlaku di mode otomatis.

- **Nova** menembakkan laser selama sekitar 0,4 detik. Posisi vertikal terkunci selama laser menyapu musuh dan peluru bos di jalur itu.
- **Orbit** kebal benturan dan menarik power-up selama sekitar 3 detik.
- **SOS** muncul di pertengahan target level. Sentuh kapsul sebelum keluar layar untuk mendapat 50 poin dan energi penuh. Perisai magnet hanya menarik power-up biasa.

## Level, bos, dan power-up

**Level.** Batang biru kehijauan menunjukkan progres level. Mulai level 2, musuh ungu bergerak diagonal dan memantul di batas arena. Naik level setiap musuh yang hancur mencapai 6 + 2 x level (level 1: 8 musuh, level 2: 10 musuh). Makin tinggi level, musuh muncul makin rapat (tiap 22 langkah di level 1, sampai tiap 8 langkah di level 8) dan makin cepat (paling cepat 1,7 kali).

**Bos.** Muncul di akhir level 3, 6, 9, dan seterusnya (tulisan BOSS). Bos masuk dari kanan, berhenti di x = 130, lalu naik turun sambil menembak. Selama bos ada, musuh biasa tidak muncul. Batang merah di bagian atas menunjukkan sisa darah bos. Garis putus-putus muncul sesaat sebelum tembakan lurus. Darah bos 12, 18, 24, dan seterusnya. Bos kedua dan seterusnya (level 6 ke atas) menembak dua peluru: satu lurus, satu membidik ke pesawat. Bos kalah = 100 poin, naik level, dan pasti menjatuhkan satu power-up.

**Power-up.** Musuh yang hancur menjatuhkan kotak hijau dengan peluang 12%. Pungut dengan menabraknya. Maksimal 4 kotak di layar.

| Kotak | Efek | Lama |
|---|---|---|
| T | tembak 3 arah (lurus, naik, turun) | 10 detik |
| C | tembak cepat (jeda tembak 4 langkah, biasanya 8) | 10 detik |
| + | nyawa tambah 1 (maksimal 5) | langsung |

Ikon power-up yang aktif muncul di bagian bawah layar, dengan batang waktu di bawahnya.

JSON ke ESP tidak berubah (`score`, `kills`, `time`): bos dihitung sebagai 1 musuh dan skornya ikut masuk, level belum dikirim.

## Upload ke STM32

Pakai PlatformIO (VS Code atau terminal) dan ST-Link V2 di header SWD (SWDIO, SWCLK, GND, 3V3). Dari folder `firmware-stm32`:

```
pio run -t upload
```

## Upload ke ESP-01S

1. Arduino IDE, File > Preferences > Additional boards manager URLs: `http://arduino.esp8266.com/stable/package_esp8266com_index.json`. Lalu pasang "esp8266" di Boards Manager.
2. Pasang ESP-01S di programmer USB CH340, masukkan ke mode flash (GPIO0 ke GND, atau tekan tombolnya saat dicolok).
3. Buka `esp01s-leaderboard/esp01s-leaderboard.ino`, pilih board **Generic ESP8266 Module**, Flash Size **1MB**, port COM programmer, lalu Upload.
4. Cabut, pindahkan ESP-01S ke adapter 5 V di breadboard.

Cara melihat papan skor: sambungkan HP ke Wi-Fi **SpaceDefender** (sandi `sukiliar123`), lalu buka **http://192.168.4.1**. Halaman diperbarui sendiri tiap 2 detik. LED biru ESP berkedip saat skor diterima. Skor tersimpan di RAM, jadi hilang kalau ESP dimatikan.

## Uji di laptop

Dari folder `firmware-stm32`, dengan gcc (misalnya MinGW):

```
gcc -std=gnu99 -Itest -w test/uji.c -o test/uji.exe
test\uji.exe
```

Uji ini menjalankan `main.c` asli dengan register tiruan: tombol dengan kontak bergetar, tahan Atas, ketuk Kanan, tembak musuh, tabrakan, tekan Tembak selama Game Over, dan sentuhan 10 ms. Hasilnya harus "SEMUA LULUS".

`test\uji.exe --fitur` menguji level, bos, dan power-up satu per satu: tiap power-up dipungut dan efeknya terbukti, level naik dan musuh makin cepat, bos muncul di level 3, menembak, bisa ditembak, dan menjatuhkan power-up saat kalah, serta darah bos level 6 dan 9.

`test\uji.exe --main FOLDER` menjalankan pemain otomatis satu ronde penuh dan menyimpan isi layar TFT tiruan (dibaca dari byte SPI dan DMA yang dikirim firmware) sebagai gambar PPM. Pemain otomatis ini kebal 85 detik pertama supaya sempat sampai ke bos, lalu berhenti bergerak sampai tertabrak. Rekaman versi awal ada di folder `tampilan/`: menu, level, power-up, bos, Game Over, skor terkirim, dan `main.gif` (8 detik pertama lalu 8 detik melawan bos).

## Kalau layar bermasalah

**Program uji layar** (tanpa game): `pio run -e tes_layar -t upload` mengisi seluruh layar merah, hijau, biru, lalu putih bergantian tiap sekitar 2 detik, dengan SPI 1,5 MHz. LED biru BlackPill (PC13) berganti nyala tiap warna, jadi terlihat program jalan walaupun layar mati. Untuk kembali ke game: `pio run -t upload`.

**Cek layar terhubung atau tidak (opsional, 1 kabel tambahan)**: sambungkan pin SDO layar ke PB4. Program uji menanyakan ID layar (perintah 0xD3) tiap pergantian warna dan menyimpannya di variabel `tft_id_up` dan `tft_id_dn` (dibaca lewat SWD). Layar ILI9341 yang hidup menjawab byte `93 41`. Kalau hasilnya `ff ff ff ff` (dengan pull-up) dan `00 00 00 00` (dengan pull-down), pin hanya mengikuti pull dan tidak ada jawaban dari layar. SDO tidak dipakai game, jadi kabel ini boleh dilepas lagi.

- **Warna sesuai urutan**: layar dan kabelnya baik, kembali ke game.
- **Merah dan biru tertukar**: ganti `TFT_MADCTL` dari `0x28` ke `0x20`.
- **Warna kebalikan (merah jadi cyan, putih jadi hitam)**: modul IPS butuh perintah inversi (0x21), belum ditambahkan.
- **Putih terus**: layar tidak menerima perintah. Cek CS, DC, RESET, SDI, SCK, dan chip flash di BlackPill.
- **Gelap terus, LED biru berkedip**: cek VCC dan pin LED (lampu latar) ke 3V3.

- **Gambar terbalik atau cermin**: di `TFT_Init`, ganti `0x28` menjadi `0xE8`.
- **Warna merah dan biru tertukar**: ganti `0x28` menjadi `0x20`.

## Tampilan dan memori

Game berjalan satu langkah tiap 33 ms. Satu kanvas 160×120 dengan palet 4 bit mengisi seluruh TFT 320×240. Gambar disusun per 12 baris. Firmware membandingkan blok 2×2 piksel dan menggabungkan hingga 8 blok bersebelahan yang berubah dalam satu transfer SPI 6 MHz. Buffer DMA 256 byte memuat hingga 32×4 piksel RGB565. Pergantian latar tetap mengirim seluruh layar.

Build game BlackPill memakai RAM statis 14.476 byte dari 131.072 byte (.data dan .bss, di luar stack). Uji `--main` menghitung byte per frame, termasuk perintah jendela. Baca `timing[0]` (menu) atau `timing[1]` (permainan) lewat SWD untuk jumlah frame, total dan puncak waktu gambar dalam ms, serta jumlah langkah yang melewatkan gambar. Statistik ini mengecualikan penggantian latar.
