// Uji src/main.c di laptop dengan register tiruan dan tiruan layar ILI9341.
//   test/uji.exe              uji tombol (getaran kontak, debounce 20 ms) dan alur Game Over
//   test/uji.exe --main DIR   pemain otomatis main satu ronde, layar disimpan ke DIR (PPM)
// Compile dari folder firmware-stm32 (gcc 32 bit, alamat DMA 32 bit):
//   gcc -std=gnu99 -Itest -w test/uji.c -o test/uji.exe
#include <setjmp.h>
#define main fw_main
#include "../src/main.c"
#undef main

RCC_T rcc = { RCC_CR_HSERDY | RCC_CR_PLLRDY, 0x24003010, RCC_CFGR_SWS_PLL };
REG1_T pwr, fl, dbg;
GPIO_T ga = { .IDR = 0xFFFF }, gb = { .IDR = 0xFFFF };   // pull-up: semua tombol lepas
SPI_T spi = { .SR = SPI_SR_TXE, .DR = ~0u };
DMAS_T ds; DMA_T dma; US_T us = { USART_SR_TXE, ~0u, 0, 0 };
TIM_T t2, t3; SYS_T sys; EX_T ex;
int prio[5], irq_on[5]; uint32_t SystemCoreClock;

static int bad;
static void ok(int c, const char *m) { printf("%s  %s\n", c ? "LULUS" : "GAGAL", m); if (!c) bad++; }

//---- tiruan layar ILI9341: membaca byte SPI dan DMA persis seperti layar asli
static uint16_t lcd[240][320];
static int dc = 1, cs = 1, cmd, npar, wx0, wx1, wy0, wy1, cx, cy, hi = -1, lcd_on, salah_spi;
static uint8_t par[4];
static void lcd_px(uint16_t v) {
    if (cx < 320 && cy < 240) lcd[cy][cx] = v;
    if (++cx > wx1) { cx = wx0; if (++cy > wy1) cy = wy0; }
}
static void lcd_byte(uint8_t v) {
    if (cs) salah_spi++;                   // byte terkirim saat CS = 1: layar tidak menerimanya
    if (!dc) {                             // perintah
        cmd = v; npar = 0; hi = -1;
        if (v == 0x2C) { cx = wx0; cy = wy0; }
        if (v == 0x29) lcd_on = 1;
        return;
    }
    if (cmd == 0x2C) { if (hi < 0) hi = v; else { lcd_px((uint16_t)(hi << 8 | v)); hi = -1; } return; }
    par[npar & 3] = v;
    if (++npar == 4) {
        int a = par[0] << 8 | par[1], b = par[2] << 8 | par[3];
        if (cmd == 0x2A) { wx0 = a; wx1 = b; }
        if (cmd == 0x2B) { wy0 = a; wy1 = b; }
    }
}

static char uart[256]; static int un; static uint32_t t_uart; static int transfers;
static unsigned long pixels;
void flush(void) {                         // selesaikan tulisan register yang tertunda
    if (spi.DR != ~0u) {
        uint32_t v = spi.DR; spi.DR = ~0u;
        if (spi.CR1 & SPI_CR1_DFF) salah_spi++;
        lcd_byte((uint8_t)v);
    }
    if (gb.BSRR) { if (gb.BSRR & B(0)) dc = 1; if (gb.BSRR & B(16)) dc = 0; gb.BSRR = 0; }   // PB0 DC
    if (ga.BSRR) { if (ga.BSRR & B(4)) cs = 1; if (ga.BSRR & B(20)) cs = 0; ga.BSRR = 0; }   // PA4 CS
    if (us.DR != ~0u) { if (!un) t_uart = sys_tick_ms; if (un < 255) uart[un++] = (char)us.DR; us.DR = ~0u; }
    if (ds.CR & DMA_SxCR_EN) {             // DMA dianggap langsung selesai
        ds.CR &= ~DMA_SxCR_EN;
        if (!(spi.CR1 & SPI_CR1_DFF) || !dc || cs || cmd != 0x2C) salah_spi++;
        const uint16_t *p = (const uint16_t *)(uintptr_t)ds.M0AR;
        for (uint32_t i = 0; i < ds.NDTR; i++) lcd_px(p[i]);
        int width = wx1 - wx0 + 1, height = wy1 - wy0 + 1;
        if (wx0 < 0 || wx1 >= 320 || wy0 < 0 || wy1 >= 240 ||
            width <= 0 || width % (2 * TILE_W) || height != 2 * TILE_H ||
            ds.NDTR != width * height || ds.NDTR > sizeof tx / sizeof tx[0]) salah_spi++;
        pixels += ds.NDTR;
        transfers++;
        if (ds.CR & DMA_SxCR_TCIE) DMA2_Stream3_IRQHandler();
    }
}
static int beda_layar(void) {              // jumlah piksel layar yang tidak sama dengan fb game
    int e = 0;
    flush();
    for (int y = 0; y < 240; y++)
        for (int x = 0; x < 320; x++) {
            int gx = x / 2, gy = y / 2;
            uint8_t b = fb[gy * STRIDE + gx / 2];
            uint16_t w = Pixel_Color(gx & 1 ? b & 15 : b >> 4, gx, gy);
            e += lcd[y][x] != w;
        }
    return e;
}

static uint32_t pend;                      // pending EXTI sebenarnya; bit 31 = penanda "belum ditulis"
void w1c(void) { if (!(ex.PR & B(31))) { pend &= ~ex.PR; ex.PR = pend | B(31); } }

static void set_pin(int b, int low) {      // b: BTN_FIRE..BTN_RIGHT
    GPIO_T *g = b < 2 ? &ga : &gb;
    int bit = b < 2 ? b : b + 3;
    int was_low = !(g->IDR & B(bit));
    if (low) g->IDR &= ~B(bit); else g->IDR |= B(bit);
    if (low && !was_low && (ex.IMR & ex.FTSR & B(bit))) {   // sisi turun -> interupsi
        pend |= B(bit); ex.PR = pend | B(31);
        if (bit == 0) EXTI0_IRQHandler(); else if (bit == 1) EXTI1_IRQHandler(); else EXTI9_5_IRQHandler();
        w1c();
        if (pend & B(bit)) { puts("GAGAL  pending EXTI tidak dihapus di ISR"); bad++; pend = 0; }
    }
}
static void pin(int b, int low) {          // ubah hanya bila berbeda
    int now_low = b < 2 ? !(ga.IDR & B(b)) : !(gb.IDR & B(b + 3));
    if (now_low != low) set_pin(b, low);
}

static jmp_buf done;
static uint32_t limit = 60000, t_go, t_send, t_menu, t_play;
static int ntr, sc_go;
static game_state_t last = STATE_MENU;
static const char *NAMA[] = { "MENU", "PLAYING", "GAME_OVER", "SEND_SCORE" };

//---- skenario 1: tombol dan alur
static float x0;
static int sc0;
static void script(uint32_t t) {
    static const struct { uint32_t t; uint8_t b, low; } ev[] = {
        // Tembak di menu 1000-1100 ms, kontak bergetar saat ditekan dan dilepas
        {1000,BTN_FIRE,1},{1002,BTN_FIRE,0},{1003,BTN_FIRE,1},{1005,BTN_FIRE,0},{1006,BTN_FIRE,1},
        {1100,BTN_FIRE,0},{1101,BTN_FIRE,1},{1103,BTN_FIRE,0},
        {1200,BTN_UP,1},{1800,BTN_UP,0},          // tahan Atas
        {1900,BTN_RIGHT,1},{1940,BTN_RIGHT,0},    // ketuk Kanan 40 ms
    };
    for (unsigned i = 0; i < sizeof ev / sizeof ev[0]; i++)
        if (ev[i].t == t) set_pin(ev[i].b, ev[i].low);
    if (state == STATE_PLAYING && t < 2500) lv = 3;   // kebal dulu, supaya musuh acak tidak mengganggu
    if (t == 900) ok(lcd_on && beda_layar() == 0, "menu tampil di TFT: gambar penuh 320x240 sampai semua tepi");
    if (t == 1150) ok(state == STATE_PLAYING && !auto_fire, "Tembak dengan getaran kontak: game mulai");
    if (t == 1850) ok(py == ARENA_TOP, "tahan Atas: pesawat naik sampai batas atas (y = 15)");
    if (t == 1899) x0 = px;
    if (t == 1990) ok(px > x0, "ketuk Kanan 40 ms: pesawat bergeser");
    if (t == 2100) { ne = 0; nb = 0; en[ne++] = (enemy_t){ px + 20, py, 0, 0 }; sc0 = sc; set_pin(BTN_FIRE, 1); }
    if (t == 2400) { set_pin(BTN_FIRE, 0); ok(sc >= sc0 + 10 && kills >= 1, "tahan Tembak: musuh di depan hancur, skor +10"); }
    if (t == 2500) { lv = 1; shield = 0; ne = 0; en[ne++] = (enemy_t){ px, py, 0, 0 }; }   // tabrakan, nyawa terakhir
    if (!t_go) return;
    uint32_t r = t - t_go;                 // waktu sejak Game Over
    if (r == 500) set_pin(BTN_FIRE, 1);    // ditekan selama Game Over: harus diabaikan
    if (r == 600) set_pin(BTN_FIRE, 0);
    if (r == 1000) set_pin(BTN_UP, 1);
    if (r == 1100) set_pin(BTN_UP, 0);
    if (r == 1990) ok(state == STATE_GAME_OVER && un == 0, "1,99 detik setelah Game Over: masih Game Over, skor belum dikirim");
    if (r == 3500) set_pin(BTN_FIRE, 1);   // tekan Tembak, ditahan 200 ms
    if (r == 3502) set_pin(BTN_FIRE, 0);
    if (r == 3503) set_pin(BTN_FIRE, 1);
    if (r == 3600) set_pin(BTN_FIRE, 0);   // kontak goyang 3 ms saat ditahan
    if (r == 3603) set_pin(BTN_FIRE, 1);
    if (r == 3700) set_pin(BTN_FIRE, 0);
    if (r == 3701) set_pin(BTN_FIRE, 1);
    if (r == 3703) set_pin(BTN_FIRE, 0);
    if (r == 3800) ok(state == STATE_MENU && best_score == sc_go, "satu tekanan bergetar = satu perpindahan (ke MENU, tidak langsung main lagi)");
    if (r == 4500) set_pin(BTN_FIRE, 1);   // ketukan 10 ms: dianggap getaran
    if (r == 4510) set_pin(BTN_FIRE, 0);
    if (r == 4600) ok(state == STATE_MENU, "sentuhan 10 ms (di bawah 20 ms) diabaikan");
    if (r == 5000) longjmp(done, 1);
}

//---- skenario 2: pemain otomatis main satu ronde, layar direkam
static const char *dir;                    // folder gambar; NULL = tidak menyimpan
static int mode;                           // 0 tombol, 1 pemain otomatis, 2 uji fitur
static int beda_total, nfoto;
static void foto(const char *nama) {       // simpan isi layar tiruan sebagai PPM
    char p[300];
    beda_total += beda_layar();
    if (!dir) return;
    snprintf(p, sizeof p, "%s/%s.ppm", dir, nama);
    FILE *f = fopen(p, "wb");
    if (!f) { printf("GAGAL  tidak bisa menulis %s\n", p); bad++; return; }
    fprintf(f, "P6 320 240 255\n");
    for (int y = 0; y < 240; y++)
        for (int x = 0; x < 320; x++) {
            uint16_t v = lcd[y][x];
            uint8_t rgb[3] = { (uint8_t)((v >> 11) << 3 | v >> 13), (uint8_t)(((v >> 5) & 63) << 2 | ((v >> 9) & 3)),
                               (uint8_t)((v & 31) << 3 | (v >> 2 & 7)) };
            fwrite(rgb, 1, 3, f);
        }
    fclose(f); nfoto++;
}
static int lv_hits, level_max = 1, kills_max, boss_down, seen_t, seen_c, seen_life, seen_eb, prev_boss;
static int snap_lv, snap_pu, snap_hud, snap_boss, na, nbo;
static uint32_t t_boss;
static float x_min = 999, x_max = -1;
static void main_otomatis(uint32_t t) {
    if (t == 900) foto("menu");
    if (t == 1000) pin(BTN_FIRE, 1);
    if (t == 1080) pin(BTN_FIRE, 0);
    // kebal 85 detik pertama supaya sempat sampai ke bos; hitung berapa kali sebenarnya kena
    if (state == STATE_PLAYING && t - t_play < 85000 && lv < 3) { lv_hits += 3 - lv; lv = 3; }
    if (state == STATE_PLAYING && t > 1100) {
        int bidik = t - t_play < 85000;    // setelah itu diam sampai tertabrak
        float ty = -1, best = 1e9f;
        if (npu > 0) ty = pu[0].y;                         // ambil power-up dulu
        else if (boss_on && bx <= BOSS_STOP) ty = by + BOSS_H / 2 - SHIP_H / 2;  // lalu bos
        else for (int i = 0; i < ne; i++)                  // lalu musuh terdekat di depan
            if (en[i].x > px + SHIP_W && en[i].x < best) { best = en[i].x; ty = en[i].y; }
        pin(BTN_UP,   bidik && ty >= 0 && ty + 3 < py + 2);
        pin(BTN_DOWN, bidik && ty >= 0 && ty + 3 > py + 4);
        pin(BTN_FIRE, bidik);
        int maju = (t - t_play) / 1500 % 2;  // tiap 1,5 detik ganti: maju (Kanan), mundur (Kiri)
        pin(BTN_RIGHT, bidik && maju);
        pin(BTN_LEFT,  bidik && !maju);
        if (px < x_min) x_min = px;
        if (px > x_max) x_max = px;
        if (kills > kills_max) kills_max = kills;
        if (level > level_max) level_max = level;
        if (pw_triple > 0) seen_t = 1;
        if (pw_rapid > 0) seen_c = 1;
        if (lv > 3) seen_life = 1;
        if (neb > 0) seen_eb = 1;
        if (prev_boss && !boss_on && boss_hp <= 0) boss_down++;
        if (!prev_boss && boss_on) t_boss = t;
        prev_boss = boss_on;
        if (banner == 44 && level == 2 && !snap_lv) { snap_lv = 1; foto("level"); }
        if (npu > 0 && !snap_pu) { snap_pu = 1; foto("power-up-di-layar"); }
        if ((pw_triple > 0 || pw_rapid > 0) && nb > 2 && !snap_hud) { snap_hud = 1; foto("power-up-aktif"); }
        if (boss_on && neb > 0 && bx <= BOSS_STOP && boss_hp < boss_max && !snap_boss) { snap_boss = 1; foto("bos"); }
        if (t % 66 == 0) {                 // bahan GIF: 8 detik pertama dan 8 detik pertama melawan bos
            char n[16];
            if (t - t_play < 8000 && na < 130) { snprintf(n, sizeof n, "a%03d", na++); foto(n); }
            if (boss_on && t - t_boss < 8000 && nbo < 130) { snprintf(n, sizeof n, "b%03d", nbo++); foto(n); }
        }
    }
    if (!t_go) return;
    uint32_t r = t - t_go;
    if (r == 1) { pin(BTN_UP, 0); pin(BTN_DOWN, 0); pin(BTN_FIRE, 0); pin(BTN_LEFT, 0); pin(BTN_RIGHT, 0); }
    if (r == 1000) foto("game-over");
    if (r == 2600) foto("skor-terkirim");
    if (r == 3000) longjmp(done, 1);
}

//---- skenario 3: tiap fitur baru diuji satu per satu dengan kejadian yang kusuntikkan
static int lock_lv = 1, clear_ne = 1;
static int f_cd1, f_cd2, f_cd3, both_sign, f_by_ok = 1, f_seen_eb, f_hp0, f_sc0, f_k0, f_snap;
static void put_pu(int kind) { npu = 0; pu[npu++] = (pup_t){ px, py, (uint8_t)kind, 0 }; }
static void fitur(uint32_t t) {
    if (t == 1000) pin(BTN_FIRE, 1);
    if (t == 1080) pin(BTN_FIRE, 0);
    if (t < 1100) return;
    if (state == STATE_PLAYING && lock_lv && lv < 3) lv = 3;   // musuh acak tidak boleh menggagalkan uji
    if (clear_ne) ne = 0;
    // tombol Tembak ditahan di tiga jendela waktu; cd terbesar yang terlihat = jeda antar tembakan
    int w = (t >= 1300 && t < 1600) ? 1 : (t >= 1800 && t < 2100) ? 2 : (t >= 2300 && t < 2600) ? 3 : 0;
    if (t <= 2600) pin(BTN_FIRE, w != 0);
    if (w) { int *m = w == 1 ? &f_cd1 : w == 2 ? &f_cd2 : &f_cd3; if (cd > *m) *m = cd; }
    if (w == 2) { int up = 0, dn = 0; for (int i = 0; i < nb; i++) { up |= bl[i].vy < 0; dn |= bl[i].vy > 0; } if (up && dn) both_sign = 1; }

    if (t == 1200) ok(level == 1 && banner > 0 && !strcmp(banner_txt, "LEVEL 1"), "awal permainan: tulisan LEVEL 1 muncul");
    // power-up T (tembak 3 arah)
    if (t == 1700) put_pu(PU_TRIPLE);
    if (t == 1750) ok(pw_triple > 0 && npu == 0, "power-up T dipungut: tembak 3 arah aktif, kotaknya hilang");
    if (t == 1850) pu[npu++] = (pup_t){ 100, 20, PU_RAPID, 0 };   // hanya supaya ada di gambar
    if (t == 1900) foto("power-up");
    if (t == 2110) ok(both_sign && f_cd2 == 8, "tembak 3 arah: satu tembakan keluar 3 peluru (lurus, naik, turun)");
    if (t == 2150) npu = 0;
    // power-up C (tembak cepat)
    if (t == 2200) { pw_triple = 0; put_pu(PU_RAPID); }
    if (t == 2250) ok(pw_rapid > 0 && npu == 0, "power-up C dipungut: tembak cepat aktif");
    if (t == 2610) ok(f_cd1 == 8 && f_cd3 == 4, "jeda tembak 8 langkah biasa, 4 langkah dengan power-up C");
    // power-up + (nyawa)
    if (t == 2700) { lock_lv = 0; lv = 2; put_pu(PU_LIFE); }
    if (t == 2800) ok(lv == 3 && npu == 0, "power-up +: nyawa 2 jadi 3");
    if (t == 2900) { lv = LIFE_MAX; put_pu(PU_LIFE); }
    if (t == 3000) { ok(lv == LIFE_MAX && npu == 0, "power-up +: nyawa berhenti di 5"); lock_lv = 1; }
    if (t == 3050) pw_rapid = 3;
    if (t == 3300) ok(pw_rapid == 0, "power-up habis sendiri setelah waktunya");
    // level
    if (t == 3400) { level = 1; lvl_kills = Level_Need(); }
    if (t == 3500) {
        ok(level == 2 && lvl_kills == 0 && banner > 0 && !strcmp(banner_txt, "LEVEL 2"), "musuh yang hancur cukup: naik ke LEVEL 2, tulisan LEVEL 2 muncul");
        foto("level");
    }
    if (t == 3550) {
        float v1 = 0, v20 = 0; int g1, g8, g20;
        level = 1; g1 = Spawn_Gap(); level = 8; g8 = Spawn_Gap(); level = 20; g20 = Spawn_Gap();
        for (int i = 0; i < 300; i++) {
            level = 1;  float a = Enemy_Speed(); if (a > v1) v1 = a;
            level = 20; float b = Enemy_Speed(); if (b > v20) v20 = b;
        }
        level = 2;
        printf("       jarak muncul musuh: level 1 = %d, level 8 = %d langkah; kecepatan terbesar: level 1 = %.2f, level 20 = %.2f\n", g1, g8, v1, v20);
        ok(g1 == 22 && g8 == 8 && g20 == 8 && v1 <= 1.41f && v20 > 1.41f && v20 <= 2.39f,
           "level naik: musuh muncul makin rapat (22 sampai 8 langkah) dan makin cepat (paling cepat 1,7 kali)");
    }
    // bos di akhir level 3
    if (t == 3590) clear_ne = 0;
    if (t == 3600) { nb = 0; level = 3; lvl_kills = Level_Need(); }   // peluru sisa dibuang supaya darah bos awal pasti penuh
    if (t == 3700) {
        ok(boss_on && boss_hp == 12 && boss_max == 12 && banner > 0 && !strcmp(banner_txt, "BOSS"), "akhir level 3: bos muncul dengan 12 darah, tulisan BOSS");
        ne = 0;
    }
    if (boss_on && (by < ARENA_TOP || by > ARENA_END - BOSS_H)) f_by_ok = 0;
    if (t == 5000) ok(boss_on && ne == 0, "selama bos ada, musuh biasa tidak muncul");
    if (t >= 3700 && boss_on && neb > 0 && bx <= BOSS_STOP) f_seen_eb = 1;
    if (t == 6190) ok(f_seen_eb && bx <= BOSS_STOP && f_by_ok, "bos berhenti di x = 130, naik turun tanpa keluar layar, dan menembak");
    if (t == 6200) { lock_lv = 0; lv = 3; neb = 0; eb[neb++] = (ebul_t){ px + 10, py + 3, -2, 0, 0 }; }
    if (t == 6300) { ok(lv <= 2, "peluru bos kena pesawat: nyawa berkurang"); lock_lv = 1; }
    if (t == 6400) { f_hp0 = boss_hp; bl[nb++] = (bullet_t){ bx + 2, by + 5, 0, 0 }; }
    if (t == 6450) ok(boss_hp == f_hp0 - 1, "peluru pemain kena bos: darah bos berkurang 1");
    if (t >= 6450 && t < 7500 && boss_on && neb > 0 && !f_snap) { f_snap = 1; foto("bos"); }
    if (t == 6600) { f_sc0 = sc; f_k0 = kills; boss_hp = 1; bl[nb++] = (bullet_t){ bx + 2, by + 5, 0, 0 }; }
    if (t == 6700)
        ok(!boss_on && level == 4 && sc >= f_sc0 + 100 && kills == f_k0 + 1 && npu >= 1 && !strcmp(banner_txt, "LEVEL 4"),
           "bos kalah: skor +100, naik ke LEVEL 4, bos menjatuhkan power-up");
    if (t == 6800) {
        level = 6; neb = 0; bx = 100; by = 20; py = 50; Boss_Fire();
        ok(neb == 2 && eb[0].vy == 0 && eb[1].vy > 0, "bos level 6: satu peluru lurus dan satu membidik ke pesawat");
        neb = 0;
    }
    if (t == 6850) {
        int h6, h9;
        level = 6; Boss_Spawn(); h6 = boss_max; level = 9; Boss_Spawn(); h9 = boss_max; boss_on = 0; level = 4;
        ok(h6 == 18 && h9 == 24, "darah bos makin banyak: 12, 18, 24");
    }
    if (t == 6900) {
        lock_lv = 0;
        nb = ne = neb = npu = 0;
        shield = combo = combo_ticks = 0;
        lv = 3;
        f_sc0 = sc;
        clear_ne = 0;
        for (int i = 0; i < 5; i++) {
            en[ne++] = (enemy_t){ px + 20, py, 0, 0, 0 };
            bl[nb++] = (bullet_t){ px + 18, py + 3, 0, 0 };
        }
    }
    if (t == 6950) {
        ok(charge == CHARGE_MAX, "energi penuh setelah empat musuh");
        ok(combo == 4 && sc == f_sc0 + 140, "kombo 1x, 2x, 3x, 4x, 4x");
        ne = 0;
        en[ne++] = (enemy_t){ px, py, 0, 0, 0 };
        en[ne++] = (enemy_t){ px, py, 0, 0, 0 };
    }
    if (t == 7000) {
        ok(lv == 2 && shield > 0 && !combo_ticks, "dua tabrakan hanya mengurangi satu nyawa dan memutus kombo");
        clear_ne = 1;
    }
    if (t == 7900) {
        ok(shield == 0, "pelindung berakhir setelah 25 langkah");
        state = STATE_MENU;
        Input_Clear();
        pin(BTN_UP, 1);
    }
    if (t == 8000) pin(BTN_UP, 0);
    if (t == 8250) {
        ok(auto_fire && state == STATE_PLAYING && nb > 0, "Atas memulai mode otomatis tanpa Tembak");
        ok(!shield && !combo_ticks && !combo, "ronde baru membersihkan kombo dan pelindung");
        charge = CHARGE_MAX;
        clear_ne = 0;
        ne = nb = 0;
        en[ne++] = (enemy_t){ 79, py, 0, 0, 0 };
        en[ne++] = (enemy_t){ 117, py, 0, 0, 0 };
        lvl_kills = 2;
        pin(BTN_FIRE, 1);
    }
    if (t == 8400) {
        pin(BTN_FIRE, 0);
        ok(beam && !charge && kills == 2, "laser Nova menyapu dua musuh sekaligus");
        ok(pod_x > 0, "kapsul SOS muncul di tengah level");
        foto("laser");
        clear_ne = 1;
        pod_x = (int)px + 1;
        pod_y = (int)py;
        f_sc0 = sc;
    }
    if (t == 8500) ok(rescued == 1 && charge == CHARGE_MAX && sc == f_sc0 + 50,
                      "penyelamatan memberi 50 poin dan mengisi energi");
    if (t == 8800) {
        state = STATE_MENU;
        Input_Clear();
        pin(BTN_RIGHT, 1);
    }
    if (t == 8900) {
        pin(BTN_RIGHT, 0);
        ok(craft == ORBIT, "Kanan memilih Orbit");
        foto("orbit");
        pin(BTN_FIRE, 1);
    }
    if (t == 9000) pin(BTN_FIRE, 0);
    if (t == 9100) {
        ok(!auto_fire && !charge && !rescued && !beam && !field, "ronde baru membersihkan energi dan kapsul");
        charge = CHARGE_MAX;
        pin(BTN_FIRE, 1);
    }
    if (t == 9200) {
        pin(BTN_FIRE, 0);
        ok(field && !charge, "pelindung Orbit aktif");
        pu[npu++] = (pup_t){ 130, 23, PU_TRIPLE, 0 };
        eb[neb++] = (ebul_t){ px + 8, py + 2, -2, 0, 0 };
    }
    if (t == 9350) foto("magnet");
    if (t == 10000) ok(lv == 3 && pw_triple && !npu, "magnet menarik power-up dan menahan peluru");
    if (t == 12300) {
        ok(field == 0, "perisai berakhir setelah tiga detik");
        longjmp(done, 1);
    }
}

// Hitung byte RGB565 dan 11 byte per perintah jendela 2A/2B/2C.
// Pada 6 MHz, anggaran 33 ms adalah 24.750 byte sebelum overhead CPU.
static unsigned long last_pixels, total_bytes, max_bytes, nframes;
static int last_transfers;
void tick_1ms(void) {
    if (mode == 1 && sys_tick_ms % 33 == 32) {
        unsigned long bytes = 2 * (pixels - last_pixels) + 11 * (transfers - last_transfers);
        last_pixels = pixels;
        last_transfers = transfers;
        if (state == STATE_PLAYING && !repaint) {
            nframes++;
            total_bytes += bytes;
            if (bytes > max_bytes) max_bytes = bytes;
        }
    }
    t2.SR |= TIM_SR_UIF; TIM2_IRQHandler();
    uint32_t now = sys_tick_ms;
    if (mode == 2) fitur(now); else if (mode == 1) main_otomatis(now); else script(now);
    if (state != last) {
        printf("       %5u ms  %s -> %s\n", (unsigned)now, NAMA[last], NAMA[state]);
        if (state == STATE_PLAYING) t_play = now;
        if (state == STATE_GAME_OVER) { t_go = now; sc_go = sc; }
        if (state == STATE_SEND_SCORE) t_send = now;
        if (state == STATE_MENU) t_menu = now;
        last = state; ntr++;
    }
    if (now >= limit) { puts("GAGAL  waktu habis, alur macet"); bad++; longjmp(done, 1); }
}

int main(int argc, char **argv) {
    if (argc == 3 && !strcmp(argv[1], "--main")) { mode = 1; dir = argv[2]; limit = 300000; }
    if (argc >= 2 && !strcmp(argv[1], "--fitur")) { mode = 2; dir = argc > 2 ? argv[2] : NULL; limit = 20000; }
    puts(mode == 1 ? "Pemain otomatis main satu ronde sampai bos, layar TFT direkam:" :
         mode == 2 ? "Uji level, bos, dan power-up satu per satu:" : "Uji firmware Space Defender (5 tombol) dengan register tiruan:");
    if (!setjmp(done)) fw_main();
    flush(); uart[un] = 0;
    if (mode == 2) {
        ok(salah_spi == 0 && beda_total == 0, "gambar level, bos, dan power-up di TFT sama persis dengan framebuffer");
        printf("\n%s\n", bad ? "ADA YANG GAGAL" : "SEMUA LULUS");
        return bad;
    }
    int nl = 0; for (int i = 0; i < un; i++) nl += uart[i] == '\n';
    printf("       UART ke ESP: %s", uart);
    unsigned long s, k, d;                 // format yang sama dengan sscanf di program ESP-01S
    int n = sscanf(uart, "{\"score\":%lu,\"kills\":%lu,\"time\":%lu}", &s, &k, &d);
    ok(nl == 1 && n == 3 && s == (unsigned long)sc_go, "JSON dikirim tepat satu kali, terbaca format ESP, skornya sama dengan di layar");
    ok(t_send - t_go >= 2000 && t_send - t_go <= 2040 && t_uart - t_go <= 3000, "Game Over tampil 2 detik, skor terkirim kurang dari 3 detik");
    ok(salah_spi == 0, "semua byte SPI ke TFT terkirim saat CS = 0, mode 8/16 bit benar");
    if (mode == 1) {
        printf("       %lu frame di luar transisi, rata-rata %lu byte, maksimum %lu byte\n",
               nframes, nframes ? total_bytes / nframes : 0, max_bytes);
        ok(nframes > 1000 && max_bytes <= 24750, "transfer per frame muat dalam 33 ms pada SPI 6 MHz");
        printf("       %d gambar disimpan; skor %d, %d musuh hancur, level %d, bos kalah %d kali, kena %d kali, %u detik bermain\n",
               nfoto, sc_go, kills_max, level_max, boss_down, lv_hits, (unsigned)((t_go - t_play) / 1000));
        printf("       power-up terpungut: T=%d C=%d nyawa=%d\n", seen_t, seen_c, seen_life);
        ok(kills_max >= 20 && sc_go >= kills_max * 10, "pesawat menembak musuh, skor dasar 10 per musuh ditambah kombo dan bos");
        ok(x_min <= 1 && x_max >= MAX_X, "Kiri dan Kanan: pesawat maju sampai x = 90 dan mundur sampai x = 1");
        ok(level_max >= 4 && boss_down >= 1 && seen_eb, "level naik sampai 4, bos level 3 dikalahkan, peluru bos terlihat");
        ok(seen_t || seen_c || seen_life, "power-up terjatuh dari musuh dan terpungut");
        ok(lv_hits > 0, "pesawat bisa tertabrak, dan Game Over datang saat nyawa habis");
        ok(beda_total == 0, "setiap gambar di TFT sama persis dengan isi framebuffer game");
    } else {
        ok(ntr == 4 && t_menu > t_send && t_send > t_go, "alur MENU -> PLAYING -> GAME_OVER -> SEND_SCORE -> MENU");
        ok(t3.CCR4 == 0, "buzzer diam setelah nadanya habis");
        ok(transfers > 100 && irq_on[DMA2_Stream3_IRQn], "transfer blok memakai interupsi DMA");
        ok(pixels < (sys_tick_ms / 33) * 32768UL / 2, "transfer piksel turun lebih dari 50 persen dibanding layar lama");
        ok(ex.IMR == 0xE3 && ex.FTSR == 0xE3 && sys.EXTICR[0] == 0 && sys.EXTICR[1] == 0x1110,
           "EXTI 0, 1 (port A) dan 5, 6, 7 (port B), sisi turun");
        ok(prio[TIM2_IRQn] == 1 && prio[EXTI0_IRQn] == 3 && prio[EXTI9_5_IRQn] == 3 && irq_on[EXTI1_IRQn],
           "prioritas NVIC: TIM2 1, tombol 3");
        ok((dbg.CR & DBGMCU_CR_DBG_SLEEP) && rcc.PLLCFGR == 0x24403019, "clock 96 MHz, ST-Link tetap jalan saat WFI");
    }
    printf("\n%s\n", bad ? "ADA YANG GAGAL" : "SEMUA LULUS");
    return bad;
}
