# Space Defender

Konsol permainan arkade mini berbasis STM32F411 (BlackPill) untuk tugas besar Mikroprosesor dan Antarmuka, Telkom University, semester 5 tahun akademik 2026/2027. Kelompok Suki Liar.

Pemain menggerakkan pesawat dengan empat tombol arah dan satu tombol tembak. Gambar tampil di layar TFT ILI9341 2,2 inci, efek suara keluar dari buzzer pasif, dan skor akhir dikirim lewat Wi-Fi (ESP-01S) ke papan peringkat di web. Semua periferal STM32 diatur langsung lewat register CMSIS, tanpa HAL.

## Isi folder

| Folder | Isi |
|---|---|
| `firmware-stm32/` | Program STM32 (`src/main.c`), uji di laptop dengan register tiruan (`test/`), tangkapan layar permainan (`tampilan/`) |
| `esp01s-leaderboard/` | Program ESP-01S versi papan skor yang disajikan dari ESP sendiri |
| `esp01s-web/` | Program ESP-01S yang mengirim skor ke website, dan jembatan lewat ST-Link |
| `web-leaderboard/` | Website papan peringkat (Vercel dan Neon) |
| `skematik/` | Diagram blok, skematik, flowchart, dan state machine yang dipakai di laporan |
| `simulasi/` | Simulasi ngspice: driver buzzer, jalur UART ke ESP, sinyal SCK ke layar |
| `pengujian/` | Skrip pemeriksaan nilai register dan hasilnya (61 lulus) |
| `docs/` | Cara memakai papan peringkat |

## Perangkat keras

| BlackPill | Fungsi |
|---|---|
| PA0 | Tombol Tembak/Start (EXTI0) |
| PA1, PB5, PB6, PB7 | Tombol Atas, Bawah, Kiri, Kanan (EXTI1, EXTI5, EXTI6, EXTI7) |
| PA5, PA7, PA4, PA6, PB0 | SPI1 ke TFT: SCK, MOSI, CS, RESET, DC |
| PB1 | Buzzer lewat transistor BC547B (TIM3 CH4, PWM) |
| PA2, PA3 | USART2 ke adapter ESP-01S, 115.200 bps |

Daya 5 V 2 A lewat jack, 3,3 V dari regulator BlackPill. Skematik lengkap ada di `skematik/skematik-lengkap.png`.

## Membangun dan mengunggah firmware

Butuh PlatformIO dan ST-Link V2.

```
cd firmware-stm32
pio run                 # build
pio run -t upload       # unggah lewat ST-Link
```

## Uji di laptop

Dari folder `firmware-stm32`, dengan gcc (misalnya MinGW):

```
gcc -std=gnu99 -Itest -w test/uji.c -o test/uji.exe
test/uji.exe            # alur dasar: 18 butir
test/uji.exe --fitur    # level, bos, power-up: 33 butir
```

Uji ini mengompilasi `src/main.c` apa adanya dengan register tiruan, jadi yang terbukti hanya logika dan nilai register. Hasil di board belum lengkap: layar menampilkan gambar tetapi belum berubah saat tombol ditekan, dan ESP-01S belum diprogram. Rinciannya ada di Bab VI laporan.

## ESP-01S dan website

Salin `esp01s-web/config.example.h` menjadi `esp01s-web/config.h`, lalu isi nama Wi-Fi, sandi, alamat website, dan kunci. File `config.h` dan `.env.local` sengaja tidak ikut di repositori ini. Langkah lengkap ada di `esp01s-web/README.md` dan `docs/CARA-PAKAI-LEADERBOARD.md`.

## Catatan skematik

Gambar di `skematik/` adalah gambar yang dipakai di laporan. File sumber KiCad belum disertakan karena masih memuat komponen dari rancangan lama yang tidak dipasang.
