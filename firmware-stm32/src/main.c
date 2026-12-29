// Space Defender rev C: STM32F411CEU6 BlackPill + TFT 2,2" ILI9341 (SPI)
// Pin dan alur sama dengan Rangkaian3D-SpaceDefender.html dan LAPORAN.md rev C:
//   TFT   : PA5 SCK, PA7 SDI (MOSI), PA4 CS, PA6 RESET, PB0 DC, VCC dan LED ke 3V3
//   Tombol: PA0 Tembak, PA1 Atas, PB5 Bawah, PB6 Kiri, PB7 Kanan (ke GND, EXTI)
//   Buzzer: PB1 TIM3 CH4 lewat R2 ke basis Q1
//   ESP-01S: PA2 USART2 TX, PA3 USART2 RX, 115.200 bps
// Versi ini memakai 5 tombol saja.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "stm32f4xx.h"

typedef struct { unsigned long score, kills, time_s; } game_stats_t;
typedef struct { uint16_t arr, ms; } sound_t;   // ARR TIM3 dan durasi

// Nada memakai ARR dari Tabel 4.3 (pencacah 1 MHz)
static const sound_t snd_start     = { 1135, 200 };  // 880 Hz
static const sound_t snd_fire      = {  799,  50 };  // 1.250 Hz
static const sound_t snd_boom      = { 1999,  70 };  // 500 Hz
static const sound_t snd_hit       = { 3999, 250 };  // 250 Hz
static const sound_t snd_game_over = { 3999, 400 };  // 250 Hz
static const sound_t snd_power     = {  799, 120 };  // 1.250 Hz

volatile uint32_t sys_tick_ms;
volatile uint8_t frame_33ms, btn_irq_flag[5];
static game_stats_t stats;

static void Delay_ms(uint32_t ms) {
    uint32_t t = sys_tick_ms;
    while (sys_tick_ms - t < ms) __WFI();  // tidur, bangun tiap tick 1 ms
}

//@RCC
void RCC_Init(void) {
    RCC->CR |= RCC_CR_HSEON;               // kristal 25 MHz di BlackPill
    while (!(RCC->CR & RCC_CR_HSERDY));
    RCC->APB1ENR |= RCC_APB1ENR_PWREN;
    PWR->CR |= PWR_CR_VOS;                 // regulator scale 1
    FLASH->ACR = FLASH_ACR_LATENCY_3WS | FLASH_ACR_PRFTEN
               | FLASH_ACR_ICEN | FLASH_ACR_DCEN;
    // 25 / 25 x 192 = 192 MHz; / 2 = 96 MHz (CPU); / 4 = 48 MHz (USB)
    RCC->PLLCFGR = (RCC->PLLCFGR & 0xF0000000U)   // bit cadangan tetap
                 | (4U << 24) | RCC_PLLCFGR_PLLSRC_HSE
                 | (0U << 16) | (192U << 6) | 25U;
    RCC->CFGR |= RCC_CFGR_PPRE1_DIV2;      // APB1 48 MHz (maksimal 50 MHz)
    RCC->CR |= RCC_CR_PLLON;
    while (!(RCC->CR & RCC_CR_PLLRDY));
    RCC->CFGR |= RCC_CFGR_SW_PLL;          // pindahkan clock sistem ke PLL
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL);
    SystemCoreClock = 96000000U;
    DBGMCU->CR |= DBGMCU_CR_DBG_SLEEP;     // ST-Link tetap tersambung saat WFI
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_GPIOBEN
                  | RCC_AHB1ENR_DMA2EN;    // DMA2: kirim gambar ke TFT
    RCC->APB1ENR |= RCC_APB1ENR_TIM2EN     // TIM2: tick 1 ms
                  | RCC_APB1ENR_TIM3EN     // TIM3: PWM buzzer
                  | RCC_APB1ENR_USART2EN;  // USART2: ESP-01S
    RCC->APB2ENR |= RCC_APB2ENR_SPI1EN     // SPI1: TFT
                  | RCC_APB2ENR_SYSCFGEN;  // SYSCFG: routing EXTI
}
//@GPIO
void GPIO_Init(void) {
    // tombol: PA0, PA1, PB5-PB7 input pull-up
    GPIOA->MODER &= ~((3U << (0 * 2)) | (3U << (1 * 2)));
    GPIOB->MODER &= ~((3U << (5 * 2)) | (3U << (6 * 2)) | (3U << (7 * 2)));
    GPIOA->PUPDR |= (1U << (0 * 2)) | (1U << (1 * 2));
    GPIOB->PUPDR |= (1U << (5 * 2)) | (1U << (6 * 2)) | (1U << (7 * 2));
    // output: PA4 CS, PA6 RESET, PB0 DC (semuanya ke TFT)
    GPIOA->BSRR = (1U << 4) | (1U << 6);   // CS dan RESET = 1
    GPIOA->MODER |= (1U << (4 * 2)) | (1U << (6 * 2));
    GPIOB->MODER |= (1U << (0 * 2));
    // AF: PA2/PA3 USART2 (AF7), PA5/PA7 SPI1 (AF5), PB1 TIM3_CH4 (AF2)
    GPIOA->AFR[0] |= (7U << (2 * 4)) | (7U << (3 * 4))
                   | (5U << (5 * 4)) | (5U << (7 * 4));
    GPIOB->AFR[0] |= (2U << (1 * 4));
    GPIOA->MODER |= (2U << (2 * 2)) | (2U << (3 * 2))
                  | (2U << (5 * 2)) | (2U << (7 * 2));
    GPIOB->MODER |= (2U << (1 * 2));
    // SCK dan MOSI kecepatan medium (01), lihat simulasi 4.2.1
    GPIOA->OSPEEDR |= (1U << (5 * 2)) | (1U << (7 * 2));
}
//@SPI
// 3 = 6 MHz. Gabungkan blok yang berubah tanpa menaikkan clock SPI.
#ifndef TFT_BR
#define TFT_BR 3U
#endif
#ifndef TFT_MADCTL
#define TFT_MADCTL 0x28                    // mendatar + BGR; terbalik? 0xE8. Merah-biru tertukar? 0x20
#endif

void SPI1_Init(void) {                     // TFT ILI9341, hanya mengirim
    SPI1->CR1 = SPI_CR1_MSTR | (TFT_BR << SPI_CR1_BR_Pos)
              | SPI_CR1_SSM | SPI_CR1_SSI; // CS diatur lewat PA4, mode 0
    SPI1->CR2 |= SPI_CR2_TXDMAEN;          // pengiriman boleh lewat DMA
    SPI1->CR1 |= SPI_CR1_SPE;
    // DMA2 Stream 3 kanal 3: memori ke SPI1->DR, 16 bit per transfer
    DMA2_Stream3->PAR = (uint32_t)&SPI1->DR;
    DMA2->LIFCR = 0x3DU << 22;
    NVIC_SetPriority(DMA2_Stream3_IRQn, 4);
    NVIC_EnableIRQ(DMA2_Stream3_IRQn);
    DMA2_Stream3->CR = DMA_SxCR_TCIE | DMA_SxCR_TEIE | (3U << DMA_SxCR_CHSEL_Pos) | DMA_SxCR_MSIZE_0
                     | DMA_SxCR_PSIZE_0 | DMA_SxCR_MINC | DMA_SxCR_DIR_0;
}
static int SPI1_Busy(void) { return (DMA2_Stream3->CR & DMA_SxCR_EN) != 0; }
static void SPI1_Wait(void) {              // tunggu DMA dan bit terakhir
    while (SPI1_Busy());
    while (!(SPI1->SR & SPI_SR_TXE));
    while (SPI1->SR & SPI_SR_BSY);
}
static void SPI1_Width(uint32_t dff) {     // 0 = 8 bit, SPI_CR1_DFF = 16 bit
    SPI1_Wait();
    SPI1->CR1 &= ~SPI_CR1_SPE;             // DFF hanya diubah saat SPE = 0
    SPI1->CR1 = (SPI1->CR1 & ~SPI_CR1_DFF) | dff;
    SPI1->CR1 |= SPI_CR1_SPE;
}
//@TFT
static const uint16_t palette[16] = {
#define RGB(r, g, b) (uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3))
    RGB(0x00, 0x00, 0x00),  // 0 latar
    RGB(0xff, 0xfb, 0xe8),  // 1 teks
    RGB(0x6f, 0x82, 0x96),  // 2 bintang
    RGB(0xff, 0x41, 0x63),  // 3 nyawa
    RGB(0x2f, 0x6e, 0xa3),  // 4 garis HUD
    RGB(0x4d, 0xd4, 0xff),  // 5 pesawat
    RGB(0xff, 0xe7, 0x69),  // 6 peluru
    RGB(0xff, 0x89, 0x43),  // 7 musuh
    RGB(0xff, 0xc0, 0x78),  // 8 ledakan
    RGB(0x7c, 0xf5, 0x8a),  // 9 power-up
    RGB(0xc7, 0x7d, 0xff),  // 10 bos
    RGB(0xff, 0x4d, 0x8d),  // 11 peluru bos
    RGB(0x0b, 0x0c, 0x22),  // 12 panel
    RGB(0x1b, 0x2a, 0x51),  // 13 bayangan
    RGB(0x38, 0xff, 0xd8),  // 14 aksen
    RGB(0x68, 0x46, 0xac),  // 15 ungu
};

void TFT_Write(uint8_t cmd, const uint8_t *d, int n) { // perintah + parameter
    SPI1_Wait();
    GPIOA->BSRR = (1U << 4);               // CS = 1: akhiri perintah lama
    GPIOB->BSRR = (1U << (0 + 16));        // DC = 0 (perintah)
    GPIOA->BSRR = (1U << (4 + 16));        // CS = 0
    SPI1->DR = cmd;
    SPI1_Wait();
    GPIOB->BSRR = (1U << 0);               // DC = 1 (data)
    while (n-- > 0) { while (!(SPI1->SR & SPI_SR_TXE)); SPI1->DR = *d++; }
}
void TFT_Window(int x, int y, int w, int h) {
    int a = x + w - 1, b = y + h - 1;
    uint8_t cx[4] = { x >> 8, x & 0xFF, a >> 8, a & 0xFF };
    uint8_t cy[4] = { y >> 8, y & 0xFF, b >> 8, b & 0xFF };
    TFT_Write(0x2A, cx, 4);                // batas kolom
    TFT_Write(0x2B, cy, 4);                // batas baris
    TFT_Write(0x2C, 0, 0);                 // mulai tulis memori gambar
}
// Urutan inisialisasi ILI9341 yang umum dipakai library (Adafruit_ILI9341), ditulis dari ingatan.
// Format: perintah, jumlah parameter, parameter...; diakhiri 0. Sebagian modul tidak menyala
// tanpa urutan lengkap ini (power control, timing, gamma).
static const uint8_t ili_init[] = {
    0xEF, 3, 0x03, 0x80, 0x02,
    0xCF, 3, 0x00, 0xC1, 0x30,
    0xED, 4, 0x64, 0x03, 0x12, 0x81,
    0xE8, 3, 0x85, 0x00, 0x78,
    0xCB, 5, 0x39, 0x2C, 0x00, 0x34, 0x02,
    0xF7, 1, 0x20,
    0xEA, 2, 0x00, 0x00,
    0xC0, 1, 0x23,                         // power control 1
    0xC1, 1, 0x10,                         // power control 2
    0xC5, 2, 0x3E, 0x28,                   // VCOM 1
    0xC7, 1, 0x86,                         // VCOM 2
    0x36, 1, TFT_MADCTL,                   // arah layar dan urutan warna
    0x3A, 1, 0x55,                         // 16 bit per piksel (RGB565)
    0xB1, 2, 0x00, 0x18,                   // frame rate
    0xB6, 3, 0x08, 0x82, 0x27,             // display function
    0xF2, 1, 0x00,
    0x26, 1, 0x01,                         // kurva gamma 1
    0xE0, 15, 0x0F, 0x31, 0x2B, 0x0C, 0x0E, 0x08, 0x4E, 0xF1, 0x37, 0x07, 0x10, 0x03, 0x0E, 0x09, 0x00,
    0xE1, 15, 0x00, 0x0E, 0x14, 0x03, 0x11, 0x07, 0x31, 0xC1, 0x48, 0x08, 0x0F, 0x0C, 0x31, 0x36, 0x0F,
    0,
};
void TFT_Init(void) {
    GPIOA->BSRR = (1U << (6 + 16)); Delay_ms(10);     // RESET = 0
    GPIOA->BSRR = (1U << 6);        Delay_ms(120);    // RESET = 1
    for (const uint8_t *p = ili_init; *p; p += 2 + p[1]) TFT_Write(p[0], p + 2, p[1]);
    TFT_Write(0x11, 0, 0);          Delay_ms(120);    // keluar mode tidur
    TFT_Window(0, 0, 320, 240);            // hitamkan seluruh layar
    for (int i = 0; i < 320 * 240 * 2; i++) {
        while (!(SPI1->SR & SPI_SR_TXE)); SPI1->DR = 0;
    }
    TFT_Write(0x29, 0, 0);          Delay_ms(20);     // nyalakan tampilan
}
// Satu kanvas 4-bit penuh + pita kerja. Perbandingan per blok selalu eksak.
enum { WIDTH = 160, HEIGHT = 120, STRIDE = WIDTH / 2, TILE_W = 2, TILE_H = 2,
       BAND_H = 12, TILE_COLS = WIDTH / TILE_W, TILE_COUNT = TILE_COLS * (HEIGHT / TILE_H),
       MAX_RUN = 8 };
static uint8_t fb[HEIGHT * STRIDE], band[BAND_H * STRIDE];
static int band_top;
static uint8_t dirty[(TILE_COUNT + 7) / 8];
static uint16_t tx[4 * TILE_W * TILE_H * MAX_RUN];
static unsigned next_tile = TILE_COUNT;
static volatile uint8_t dma_error;
static uint8_t repaint;
static uint8_t scene = 255;
#include "horizon.h"

void DMA2_Stream3_IRQHandler(void) {
    if (DMA2->LISR & DMA_LISR_TEIF3) dma_error = 1;
    DMA2->LIFCR = 0x3DU << 22;             // bangunkan loop utama setelah transfer
}

static void Commit_Band(void) {
    for (int row = 0; row < BAND_H; row += TILE_H) {
        int tile = (band_top + row) / TILE_H * TILE_COLS;
        uint8_t *previous = fb + (band_top + row) * STRIDE;
        const uint8_t *current = band + row * STRIDE;
        // Satu byte memuat dua piksel. Bandingkan kedua baris sebelum menyalin.
        for (int col = 0; col < TILE_COLS; col++) {
            if (previous[col] != current[col] || previous[col + STRIDE] != current[col + STRIDE])
                dirty[(tile + col) / 8] |= 1U << ((tile + col) % 8);
        }
    }
    memcpy(fb + band_top * STRIDE, band, sizeof band);
}

static uint16_t Pixel_Color(int ink, int x, int y) {
    return ink ? palette[ink] : Horizon(x, y, scene);
}

// fb tetap utuh hingga semua blok terkirim. Jangan timpa tx selama DMA aktif.
static void TFT_NextTile(void) {
    if (dma_error) {
        dma_error = 0;
        repaint = 1;
        next_tile = 0;
    }
    while (next_tile < TILE_COUNT) {
        unsigned tile = next_tile;
        if (!repaint && !(dirty[tile / 8] & (1U << (tile % 8)))) {
            next_tile += dirty[tile / 8] ? 1 : 8 - tile % 8;
            continue;
        }
        // Satu jendela TFT untuk satu deret, tanpa melewati ujung baris.
        unsigned run = 1;
        while (run < MAX_RUN && tile % TILE_COLS + run < TILE_COLS &&
               (repaint || (dirty[(tile + run) / 8] & (1U << ((tile + run) % 8))))) run++;
        next_tile += run;
        int width = run * TILE_W;
        int x = (tile % TILE_COLS) * TILE_W;
        int y = (tile / TILE_COLS) * TILE_H;
        int offset = y * STRIDE + x / 2;

        uint16_t *out = tx;
        for (int row = 0; row < TILE_H; row++, offset += STRIDE) {
            uint16_t *line = out;
            for (int k = 0; k < width / 2; k++) {
                uint8_t pair = fb[offset + k];
                uint16_t left = Pixel_Color(pair >> 4, x + 2 * k, y + row);
                uint16_t right = Pixel_Color(pair & 15, x + 2 * k + 1, y + row);
                *out++ = left;
                *out++ = left;
                *out++ = right;
                *out++ = right;
            }
            memcpy(out, line, 2 * width * sizeof *out);
            out += 2 * width;
        }
        SPI1_Width(0);
        TFT_Window(2 * x, 2 * y, 2 * width, 2 * TILE_H);
        SPI1_Width(SPI_CR1_DFF);
        DMA2_Stream3->M0AR = (uint32_t)tx;
        DMA2_Stream3->NDTR = out - tx;
        DMA2->LIFCR = 0x3DU << 22;
        __DMB();
        DMA2_Stream3->CR |= DMA_SxCR_EN;
        return;
    }
}
//@USART
void USART2_Init(void) {                   // ESP-01S, 115.200 bps, 8-N-1
    USART2->BRR = 0x1A1;                   // 48 MHz / 115.200 = 416,7 -> 417
    USART2->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE;
}
void USART2_SendScore(const game_stats_t *s) {
    char buf[64];
    int n = snprintf(buf, sizeof buf,
                     "{\"score\":%lu,\"kills\":%lu,\"time\":%lu}\n",
                     s->score, s->kills, s->time_s);
    for (int i = 0; i < n; i++) {
        while (!(USART2->SR & USART_SR_TXE));
        USART2->DR = (uint8_t)buf[i];
    }
}
//@TIM
void TIM2_Init(void) {                    // tick 1 ms
    TIM2->PSC = 95;                        // 96 MHz / 96 = 1 MHz
    TIM2->ARR = 999;                       // 1 MHz / 1000 = 1 kHz
    TIM2->EGR = TIM_EGR_UG;                // muat PSC dan ARR
    TIM2->SR &= ~TIM_SR_UIF;               // hapus flag akibat UG
    TIM2->DIER |= TIM_DIER_UIE;
    TIM2->CR1 |= TIM_CR1_CEN;
}
void TIM3_PWM_Init(void) {                // PWM nada di PB1 (CH4)
    TIM3->PSC = 95;                        // pencacah 1 MHz
    TIM3->ARR = 1999;                      // awal 500 Hz (Tabel 4.3)
    TIM3->CCR4 = 0;                        // buzzer diam
    TIM3->CCMR2 |= (6U << TIM_CCMR2_OC4M_Pos) | TIM_CCMR2_OC4PE; // PWM 1
    TIM3->CCER |= TIM_CCER_CC4E;
    TIM3->EGR = TIM_EGR_UG;
    TIM3->CR1 |= TIM_CR1_ARPE | TIM_CR1_CEN;
}
static uint32_t tone_end;                  // 0 = tidak ada nada
void Buzzer_Play(const sound_t *s) {
    TIM3->ARR = s->arr;
    TIM3->CCR4 = (s->arr + 1) / 2;         // duty 50%
    tone_end = sys_tick_ms + s->ms;
}
void Buzzer_Update(void) {
    if (tone_end && (int32_t)(sys_tick_ms - tone_end) >= 0) {
        TIM3->CCR4 = 0;
        tone_end = 0;
    }
}
//@EXTI
void EXTI_Init(void) {
    SYSCFG->EXTICR[0] &= ~((0xFU << 0) | (0xFU << 4)); // EXTI0, 1 <- PA0, PA1
    SYSCFG->EXTICR[1] |= (1U << 4) | (1U << 8) | (1U << 12); // EXTI5-7 <- PB
    uint32_t m = (1U << 0) | (1U << 1) | (7U << 5);
    EXTI->IMR  |= m;
    EXTI->FTSR |= m;                       // picu pada sisi turun (ditekan)
    NVIC_SetPriority(TIM2_IRQn, 1);        // tick paling didahulukan
    NVIC_SetPriority(EXTI0_IRQn, 3);
    NVIC_SetPriority(EXTI1_IRQn, 3);
    NVIC_SetPriority(EXTI9_5_IRQn, 3);
    NVIC_EnableIRQ(TIM2_IRQn);      NVIC_EnableIRQ(EXTI0_IRQn);
    NVIC_EnableIRQ(EXTI1_IRQn);     NVIC_EnableIRQ(EXTI9_5_IRQn);
}
//@ISR
void TIM2_IRQHandler(void) {
    if (TIM2->SR & TIM_SR_UIF) {
        TIM2->SR &= ~TIM_SR_UIF;
        sys_tick_ms++;
        if (sys_tick_ms % 33 == 0) frame_33ms = 1;   // ~30 langkah game per detik
    }
}
void EXTI0_IRQHandler(void) {             // Tembak/Start (PA0)
    if (EXTI->PR & EXTI_PR_PR0) { EXTI->PR = EXTI_PR_PR0; btn_irq_flag[0] = 1; }
}
void EXTI1_IRQHandler(void) {             // Atas (PA1)
    if (EXTI->PR & EXTI_PR_PR1) { EXTI->PR = EXTI_PR_PR1; btn_irq_flag[1] = 1; }
}
void EXTI9_5_IRQHandler(void) {           // Bawah, Kiri, Kanan (PB5-PB7)
    for (int n = 5; n <= 7; n++)
        if (EXTI->PR & (1U << n)) { EXTI->PR = (1U << n); btn_irq_flag[n - 3] = 1; }
}
//@INPUT
// Debounce 20 ms: EXTI mencatat sisi turun, loop utama memastikan pin masih
// rendah 20 ms kemudian. Dilepas juga harus stabil 20 ms, jadi kontak yang
// bergetar saat ditahan tidak terhitung sebagai tekanan baru.
enum { BTN_FIRE, BTN_UP, BTN_DOWN, BTN_LEFT, BTN_RIGHT };
static uint8_t held[5], pressed[5], waiting[5];
static uint32_t t_edge[5], t_low[5];

static int Btn_Low(int i) {                // tombol ke GND, pull-up: ditekan = 0
    if (i == BTN_FIRE) return !(GPIOA->IDR & (1U << 0));
    if (i == BTN_UP)   return !(GPIOA->IDR & (1U << 1));
    return !(GPIOB->IDR & (1U << (i + 3)));  // Bawah PB5, Kiri PB6, Kanan PB7
}
static void Input_Update(void) {           // dipanggil di setiap putaran loop
    uint32_t now = sys_tick_ms;
    for (int i = 0; i < 5; i++) {
        int low = Btn_Low(i);
        if (low) t_low[i] = now;
        if (btn_irq_flag[i]) { btn_irq_flag[i] = 0; t_edge[i] = now; waiting[i] = 1; }
        if (waiting[i] && now - t_edge[i] >= 20) {
            waiting[i] = 0;
            if (low && !held[i]) { held[i] = 1; pressed[i] = 1; }
        }
        if (held[i] && now - t_low[i] >= 20) held[i] = 0;   // dilepas 20 ms
    }
}
static int Input_Pressed(int i) {          // 1 sekali untuk setiap tekanan
    int p = pressed[i];
    pressed[i] = 0;
    return p;
}
static void Input_Clear(void) {            // buang tekanan yang belum dibaca
    for (int i = 0; i < 5; i++) { pressed[i] = 0; waiting[i] = 0; btn_irq_flag[i] = 0; }
}
//@GAME  (dasar sama dengan tick() di Rangkaian3D-SpaceDefender.html, layar 128x64;
//        level, bos, dan power-up ditambahkan di sini)
#define MAXB 32
#define MAXE 16
#define MAXP 64
#define MAXEB 8                            // peluru bos
#define MAXU 4                             // power-up di layar
#define NSTAR 28
enum { ARENA_TOP = 15, ARENA_END = 99, SHIP_W = 12, SHIP_H = 9, MAX_X = 90,
       ENEMY_W = 9, ENEMY_H = 7, BOSS_W = 24, BOSS_H = 17 };
#define BOSS_STOP 130                      // bos berhenti masuk di x ini
#define PU_TICKS 300                       // lama power-up: 300 langkah = 10 detik
#define LIFE_MAX 5
typedef struct { float x, y, vy; uint8_t dead; } bullet_t;
typedef struct { float x, y, v; uint8_t dead; int8_t drift; } enemy_t;
typedef struct { float x, y, vx, vy; uint8_t dead; } ebul_t;
typedef struct { float x, y; uint8_t kind, dead; } pup_t;
typedef struct { float x, y, vx, vy; int l; } part_t;
typedef struct { float x, y, s; } star_t;
enum { PU_TRIPLE, PU_RAPID, PU_LIFE };

static bullet_t bl[MAXB]; static int nb;
static enemy_t  en[MAXE]; static int ne;
static ebul_t   eb[MAXEB]; static int neb;
static pup_t    pu[MAXU]; static int npu;
static part_t   pt[MAXP]; static int np;
static star_t   st[NSTAR];
static float px, py;
static int sc, lv, cd, kills;
static int level, lvl_kills;               // level dan musuh yang hancur di level ini
static int boss_on, boss_hp, boss_max, bcd;
static float bx, by, bvy;
static int pw_triple, pw_rapid, banner;    // sisa langkah
static char banner_txt[12];
static uint32_t t, t_start;
static uint8_t auto_fire;
enum { NOVA, ORBIT, CHARGE_MAX = 4, BEAM_TICKS = 12, FIELD_TICKS = 90 };
static uint8_t craft, charge, beam, field, beam_y;
static int pod_x, pod_y, rescued;
static int best_score;                    // rekor sesi, tanpa penulisan flash
static int combo, combo_ticks, shield, boss_flash;
enum { COMBO_TIME = 75, SHIELD_TIME = 25 };

static uint32_t rng = 2463534242U;
static uint32_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
static float frand(void) { return (rnd() & 0xFFFF) / 65536.0f; }

static void boom(float x, float y, int n) {
    for (int i = 0; i < n && np < MAXP; i++)
        pt[np++] = (part_t){ x, y, frand() * 2 - 1, frand() * 2 - 1, 10 + (int)(frand() * 8) };
}
static void Stars_Init(void) {
    for (int i = 0; i < NSTAR; i++)
        st[i] = (star_t){ frand() * WIDTH, ARENA_TOP + frand() * (ARENA_END - ARENA_TOP), frand() < .3f ? 1 : .5f };
}
static void Stars_Update(void) {
    for (int i = 0; i < NSTAR; i++) {
        st[i].x -= st[i].s;
        if (st[i].x < 0) { st[i].x = WIDTH - 1; st[i].y = ARENA_TOP + frand() * (ARENA_END - ARENA_TOP); }
    }
}

//---- level: makin lama makin rapat dan cepat
static int Level_Need(void) { return 6 + 2 * level; }       // musuh yang harus hancur
static int Spawn_Gap(void) { int g = 22 - 2 * (level - 1); return g < 8 ? 8 : g; }
static float Enemy_Speed(void) {
    float f = 1 + 0.08f * (level - 1);
    return (.6f + frand() * .8f) * (f > 1.7f ? 1.7f : f);   // paling cepat 1,7 kali
}
static void Level_Up(void) {
    level++; lvl_kills = 0;
    pod_x = -12;
    snprintf(banner_txt, sizeof banner_txt, "LEVEL %d", level); banner = 45;
    Buzzer_Play(&snd_start);
}

//---- power-up: T tembak 3 arah, C tembak cepat, + nyawa
static void Pu_Drop(float x, float y, int sure) {
    if (npu >= MAXU || (!sure && rnd() % 100 >= 12)) return;  // 12% dari musuh biasa
    pu[npu++] = (pup_t){ x, y, (uint8_t)(rnd() % 3), 0 };
}

//---- bos: di akhir level 3, 6, 9, ...
static void Boss_Spawn(void) {
    boss_on = 1; bx = WIDTH; by = 43; bvy = .8f; bcd = 30;
    boss_max = boss_hp = 12 + 6 * (level / 3 - 1);            // 12, 18, 24, ...
    strcpy(banner_txt, "BOSS"); banner = 45;
    Buzzer_Play(&snd_hit);
}
static void Boss_Fire(void) {
    if (neb < MAXEB) eb[neb++] = (ebul_t){ bx - 3, by + BOSS_H / 2, -2, 0, 0 };
    if (level >= 6 && neb < MAXEB) {       // bos kedua dan seterusnya: satu peluru membidik
        float tk = (bx - px) / 2;          // langkah sampai peluru tiba
        float vy = tk > 1 ? (py + SHIP_H / 2 - (by + BOSS_H / 2)) / tk : 0;
        vy = vy > 1.2f ? 1.2f : vy < -1.2f ? -1.2f : vy;
        eb[neb++] = (ebul_t){ bx - 3, by + BOSS_H / 2, -2, vy, 0 };
    }
}

static void Game_Reset(void) {
    px = 13; py = 52; nb = ne = np = neb = npu = 0;
    sc = 0; lv = 3; cd = 0; kills = 0; t = 0;
    combo = combo_ticks = shield = boss_flash = 0;
    charge = beam = field = 0;
    pod_x = -12;
    rescued = 0;
    level = 1; lvl_kills = 0; boss_on = 0; pw_triple = pw_rapid = 0;
    strcpy(banner_txt, "LEVEL 1"); banner = 45;
    t_start = sys_tick_ms;
}
static void Shoot(void) {
    static const float vy3[3] = { 0, -.8f, .8f };
    int n = pw_triple > 0 ? 3 : 1;
    for (int i = 0; i < n; i++) bl[nb++] = (bullet_t){ px + SHIP_W, py + SHIP_H / 2, vy3[i], 0 };
    cd = pw_rapid > 0 ? 4 : 8;
    Buzzer_Play(&snd_fire);
}
static void Take_Hit(void) {
    if (shield || field) return;
    lv--;
    shield = SHIELD_TIME;
    combo = combo_ticks = 0;
    boom(px + SHIP_W / 2, py + SHIP_H / 2, 10);
    Buzzer_Play(&snd_hit);
}

static void Charge_Core(void) {
    if (!field && !beam && charge < CHARGE_MAX) charge++;
}

static void Core_Burst(void) {
    charge = 0;
    if (craft == ORBIT) {
        field = FIELD_TICKS;
    } else {
        beam_y = (uint8_t)py + SHIP_H / 2;
        beam = BEAM_TICKS;
    }
    Buzzer_Play(&snd_power);
}

static int Beam_Hit(float x, float y, int height) {
    return beam && x >= px && y <= beam_y + 2 && y + height > beam_y - 2;
}

static void Enemy_Killed(enemy_t *e) {
    e->dead = 1;
    if (combo < 4) combo++;
    combo_ticks = COMBO_TIME;
    sc += 10 * combo;
    kills++;
    lvl_kills++;
    if (!boss_on && lvl_kills == Level_Need() / 2) {
        pod_x = WIDTH;
        pod_y = py < 53 ? 78 : 29;
    }
    Charge_Core();
    boom(e->x + 4, e->y + 3, 7);
    Buzzer_Play(&snd_boom);
    Pu_Drop(e->x, e->y, 0);
}

static void Game_Update(void) {
    int fire_tap = pressed[BTN_FIRE];
    uint8_t k[5];                          // ditahan, atau ditekan singkat sejak frame lalu
    for (int i = 0; i < 5; i++) k[i] = held[i] | Input_Pressed(i);
    t++;
    if (k[BTN_UP] && k[BTN_DOWN]) k[BTN_UP] = k[BTN_DOWN] = 0;
    if (k[BTN_LEFT] && k[BTN_RIGHT]) k[BTN_LEFT] = k[BTN_RIGHT] = 0;
    if (k[BTN_UP])    py = py - 2 < ARENA_TOP ? ARENA_TOP : py - 2;
    if (k[BTN_DOWN])  py = py + 2 > ARENA_END - SHIP_H ? ARENA_END - SHIP_H : py + 2;
    if (k[BTN_LEFT])  px = px - 2 < 1 ? 1 : px - 2;
    if (k[BTN_RIGHT]) px = px + 2 > MAX_X ? MAX_X : px + 2;
    if (beam) beam--;
    if (field) field--;
    if (charge == CHARGE_MAX && fire_tap && !beam && !field) Core_Burst();
    if (beam) py = beam_y - SHIP_H / 2;
    if (shield > 0) shield--;
    if (boss_flash > 0) boss_flash--;
    if (combo_ticks && --combo_ticks == 0) combo = 0;
    if (cd > 0) cd--;
    if (pw_triple > 0) pw_triple--;
    if (pw_rapid > 0) pw_rapid--;
    if (banner > 0) banner--;
    if (!beam && (auto_fire || k[BTN_FIRE]) && !cd && nb <= MAXB - 3) Shoot();   // tahan = tembak beruntun
    for (int i = 0; i < nb; i++) { bl[i].x += 4; bl[i].y += bl[i].vy; }
    if (!boss_on && t % Spawn_Gap() == 0 && ne < MAXE) {
        int y = ARENA_TOP + rnd() % (ARENA_END - ARENA_TOP - ENEMY_H + 1);
        int drift = 0;
        if (level >= 2 && (t / Spawn_Gap()) % 3 == 0) drift = y < 54 ? 1 : -1;
        en[ne++] = (enemy_t){ WIDTH, y, Enemy_Speed(), 0, drift };
    }
    for (int i = 0; i < ne; i++) {
        enemy_t *e = &en[i];
        e->x -= e->v;
        if (e->drift) {
            e->y += e->drift * .5f;
            if (e->y <= ARENA_TOP || e->y >= ARENA_END - ENEMY_H) e->drift = -e->drift;
        }
        if (Beam_Hit(e->x, e->y, ENEMY_H)) Enemy_Killed(e);
        for (int j = 0; !e->dead && j < nb; j++) {
            bullet_t *b = &bl[j];
            if (!b->dead && b->x >= e->x && b->x < e->x + ENEMY_W
                && b->y >= e->y && b->y < e->y + ENEMY_H) {
                b->dead = 1;
                Enemy_Killed(e);
            }
        }
        if (!e->dead && e->x < px + SHIP_W && e->x + ENEMY_W > px
            && e->y < py + SHIP_H && e->y + ENEMY_H > py) {
            e->dead = 1;
            Take_Hit();
        }
    }
    if (!boss_on && lvl_kills >= Level_Need()) {
        if (level % 3 == 0) Boss_Spawn(); else Level_Up();
    }
    if (boss_on) {
        if (bx > BOSS_STOP) bx -= .8f;                   // masuk dari kanan
        if (bcd > 8) by += bvy;            // berhenti membidik saat garis peringatan menyala
        if (by < ARENA_TOP) { by = ARENA_TOP; bvy = -bvy; }
        if (by > ARENA_END - BOSS_H) { by = ARENA_END - BOSS_H; bvy = -bvy; }
        if (bx <= BOSS_STOP && --bcd <= 0) {
            Boss_Fire();
            bcd = 46 - 3 * level; if (bcd < 18) bcd = 18;
        }
        if (Beam_Hit(bx, by, BOSS_H) && beam % 3 == 0) {
            boss_hp--;
            boss_flash = 3;
        }
        for (int j = 0; j < nb; j++) {
            bullet_t *b = &bl[j];
            if (!b->dead && b->x + 3 >= bx && b->x <= bx + BOSS_W && b->y >= by && b->y <= by + BOSS_H) {
                b->dead = 1;
                boss_hp--;
                boss_flash = 3;
                Charge_Core();
                boom(b->x, b->y, 2);
            }
        }
        if (boss_hp <= 0) {
            boom(bx + BOSS_W / 2, by + BOSS_H / 2, 24);
            sc += 100; kills++; Pu_Drop(bx, by + 2, 1);  // bos selalu menjatuhkan power-up
            boss_on = 0; Level_Up();
        }
    }
    for (int i = 0; i < neb; i++) {                      // peluru bos
        ebul_t *e = &eb[i];
        e->x += e->vx; e->y += e->vy;
        if (Beam_Hit(e->x, e->y, 1)) e->dead = 1;
        if (!e->dead && e->x < px + SHIP_W && e->x + 3 > px && e->y < py + SHIP_H && e->y + 1 > py) {
            e->dead = 1;
            Take_Hit();
        }
    }
    // Kapsul SOS harus disentuh sendiri. Medan magnet hanya menarik power-up.
    if (pod_x > -12) {
        pod_x--;
        if (pod_x < px + SHIP_W && pod_x + 10 > px && pod_y < py + SHIP_H && pod_y + 8 > py) {
            pod_x = -12;
            rescued++;
            sc += 50;
            charge = CHARGE_MAX;
            Buzzer_Play(&snd_power);
        }
    }
    for (int i = 0; i < npu; i++) {                      // power-up kena pesawat
        pup_t *u = &pu[i];
        if (field) {
            u->x += (px - u->x) * .14f;
            u->y += (py - u->y) * .14f;
        } else u->x -= .8f;
        if (u->x < px + SHIP_W && u->x + 7 > px && u->y < py + SHIP_H && u->y + 7 > py) {
            u->dead = 1; Buzzer_Play(&snd_power);
            if (u->kind == PU_TRIPLE) pw_triple = PU_TICKS;
            else if (u->kind == PU_RAPID) pw_rapid = PU_TICKS;
            else if (lv < LIFE_MAX) lv++;
        }
    }
    int n = 0;
    for (int i = 0; i < nb; i++)
        if (!bl[i].dead && bl[i].x < WIDTH && bl[i].y >= ARENA_TOP && bl[i].y < ARENA_END) bl[n++] = bl[i];
    nb = n; n = 0;
    for (int i = 0; i < ne; i++) if (!en[i].dead && en[i].x > -ENEMY_W) en[n++] = en[i];
    ne = n; n = 0;
    for (int i = 0; i < neb; i++)
        if (!eb[i].dead && eb[i].x > -4 && eb[i].y >= ARENA_TOP && eb[i].y < ARENA_END) eb[n++] = eb[i];
    neb = n; n = 0;
    for (int i = 0; i < npu; i++) if (!pu[i].dead && pu[i].x > -8) pu[n++] = pu[i];
    npu = n; n = 0;
    for (int i = 0; i < np; i++) {
        pt[i].x += pt[i].vx; pt[i].y += pt[i].vy;
        if (--pt[i].l > 0) pt[n++] = pt[i];
    }
    np = n;
}
//@RENDER
static const char FONT_CH[] = "0123456789SKORIMPACEDFNTBLV+GUHXW";
static const uint16_t FONT[] = {           // 3x5, baris atas di bit 14
    0x7B6F, 0x2C97, 0x73E7, 0x73CF, 0x5BC9, 0x79CF, 0x79EF, 0x7249, 0x7BEF, 0x7BCF,
    0x79CF, 0x5BAD, 0x7B6F, 0x6BAD, 0x7497, 0x5FED, 0x6BA4, 0x2BED, 0x7927, 0x79A7,
    0x6B6E, 0x79A4, 0x6B6D, 0x7492, 0x6BAE,
    0x4927, 0x5B6A, 0x5D0,   // L V +
    0x79EB, 0x5B6F, 0x5BED, 0x5AAD, 0x5BFD, // G U H X W
};
enum { C_BG, C_TXT, C_STAR, C_LIFE, C_LINE, C_PL, C_BUL, C_EN, C_PART, C_PU, C_BOSS, C_EBUL,
       C_PANEL, C_SHADE, C_MINT, C_VIOLET };

static void pxl(int x, int y, int c) {
    y -= band_top;
    if ((unsigned)x >= WIDTH || (unsigned)y >= BAND_H) return;
    uint8_t *b = &band[y * STRIDE + x / 2];
    *b = (x & 1) ? (uint8_t)((*b & 0xF0) | c) : (uint8_t)((*b & 0x0F) | (c << 4));
}
static void rect(int x, int y, int w, int h, int c) {
    int end_y = y + h, end_x = x + w;
    if (y < band_top) y = band_top;
    if (end_y > band_top + BAND_H) end_y = band_top + BAND_H;
    if (x < 0) x = 0;
    if (end_x > WIDTH) end_x = WIDTH;
    for (; y < end_y; y++) for (int i = x; i < end_x; i++) pxl(i, y, c);
}
static void spr(const uint8_t *rows, int h, int x, int y, int c) {
    for (int r = 0; r < h; r++) for (int k = 0; k < 8; k++)
        if (rows[r] & (0x80 >> k)) pxl(x + k, y + r, c);
}
static void txt(const char *s, int x, int y, int k, int c) {
    if (y + 5 * k <= band_top || y >= band_top + BAND_H) return;
    for (; *s; s++, x += 4 * k) {
        const char *f = strchr(FONT_CH, *s);
        if (!f || !*s) continue;           // spasi atau huruf tak dikenal: kosong
        uint16_t m = FONT[f - FONT_CH];
        for (int i = 0; i < 15; i++)
            if (m & (1U << (14 - i))) rect(x + (i % 3) * k, y + (i / 3) * k, k, k, c);
    }
}

static void pu_icon(int x, int y, int kind) {   // kotak hijau 7x7, huruf hitam
    const char g[2] = { "TC+"[kind], 0 };
    rect(x, y, 7, 7, C_PU);
    txt(g, x + 2, y + 1, 1, C_PANEL);
}

typedef enum { STATE_MENU, STATE_PLAYING, STATE_GAME_OVER, STATE_SEND_SCORE } game_state_t;
static game_state_t state = STATE_MENU;
// Statistik SWD terpisah untuk menu dan permainan, di luar penggantian latar.
typedef struct { uint32_t frames, total_ms, peak_ms, missed; } frame_stats_t;
static volatile frame_stats_t timing[2];

// Huruf judul 5x7 di flash. Setiap baris dibaca dari bit 4 ke bit 0.
static const char title_letters[] = "SPACE DFNR";
static const uint8_t title_rows[][7] = {
    {15,16,16,14, 1, 1,30}, {30,17,17,30,16,16,16},
    {14,17,17,31,17,17,17}, {15,16,16,16,16,16,15},
    {31,16,16,30,16,16,31}, { 0, 0, 0, 0, 0, 0, 0},
    {30,17,17,17,17,17,30}, {31,16,16,30,16,16,16},
    {17,25,25,21,19,19,17}, {30,17,17,30,20,18,17}
};

// Lambung 12x9, drone 9x7 dan kapal induk 24x17. Titik berarti transparan.
static const char fighter[2][SHIP_H][SHIP_W + 1] = {
    {".CC.........", "..WWC.......", ".DDCWWC.....", "CCCWWWTTC...",
     "DWWWWWWWWWWW", "CCCDCCCCC...", ".DDCWWC.....", "..WWC.......", ".CC........."},
    {"...GGGG.....", "..GWW..GG...", ".GDWWGG..G..", "DDWWWTTC....",
     "GWWWWWWWWGGG", "DDWCGGCC....", ".GDCCGG..G..", "..GCC..GG...", "...GGGG....."}
};
static const char drones[2][ENEMY_H][ENEMY_W + 1] = {
    {"..OO...OO", ".OORRRRO.", "OOOWWWROO", "RRRTWWRO.", "OOORRRROO", ".OORRRRO.", "..OO...OO"},
    {"....M..MM", "..MMPPMM.", ".MPPWMMP.", "MWTWWPMMM", ".MPPWMMP.", "..MMPPMM.", "....M..MM"}
};
static int Sprite_Color(char ink) {
    switch (ink) {
    case 'W': return C_TXT;
    case 'C': return C_PL;
    case 'D': return C_LINE;
    case 'T': return C_PANEL;
    case 'G': return C_MINT;
    case 'O': return C_EN;
    case 'R': return C_LIFE;
    case 'P': return C_VIOLET;
    default:  return C_BOSS;
    }
}
static void Sprite(int w, int h, const char cells[][w + 1], int x, int y, int scale) {
    if (y + h * scale < band_top || y > band_top + BAND_H) return;
    for (int row = 0; row < h; row++) {
        for (int col = 0; col < w; col++) {
            char ink = cells[row][col];
            if (ink == '.') continue;
            int left = x + col * scale, top = y + row * scale;
            if (row == 0 || cells[row - 1][col] == '.')
                rect(left, top - 1, scale, 1, C_PANEL);
            if (row + 1 == h || cells[row + 1][col] == '.')
                rect(left, top + scale, scale, 1, C_PANEL);
            if (col == 0 || cells[row][col - 1] == '.')
                rect(left - 1, top, 1, scale, C_PANEL);
            if (col + 1 == w || cells[row][col + 1] == '.')
                rect(left + scale, top, 1, scale, C_PANEL);
            rect(left, top, scale, scale, Sprite_Color(ink));
        }
    }
}

static void Ship(int x, int y, int scale, uint32_t step) {
    int length = (4 + step % 4) * scale;
    int flame = craft == NOVA ? C_EN : C_PL;
    rect(x - length, y + 4 * scale, length + scale, scale, flame);
    rect(x - 3 * scale, y + 3 * scale, 4 * scale, 3 * scale, C_BUL);
    rect(x - 2 * scale, y + 4 * scale, 3 * scale, scale, C_TXT);
    Sprite(SHIP_W, SHIP_H, fighter[craft], x, y, scale);
}

static void Carrier(int x, int y) {
    static const uint8_t wing[9] = {8, 12, 16, 20, 19, 15, 18, 21, 22};
    for (int r = 0; r < BOSS_H; r++) {
        int d = r < 9 ? r : BOSS_H - 1 - r;
        int width = wing[d];
        int start = x + BOSS_W - 2 - width;
        rect(start, y + r, width, 1, boss_flash ? C_TXT : C_VIOLET);
        rect(start, y + r, 3, 1, C_BOSS);
        if (d < 4) rect(x + 18, y + r, 5, 1, C_PANEL);
        if (d == 1 || d == 2) rect(x + 20, y + r, 4, 1, C_EBUL);
        if (d == 4) rect(start, y + r, 12, 1, C_TXT);
    }
    rect(x + 5, y + 6, 12, 5, C_PANEL);
    rect(x + 6, y + 7, 9, 3, C_LIFE);
    rect(x + 8, y + 7, 3, 2, C_TXT);
    if (bcd <= 8 && bx <= BOSS_STOP) {
        for (int k = 0; k < x; k += 5) pxl(k, y + 8, C_EBUL);
        rect(x - 1, y + 7, 4, 3, C_BUL);
    }
}

static void Label(const char *word, int x, int y, int scale, int color) {
    if (y >= 55 && y <= 99) {
        txt(word, x - 1, y, scale, C_PANEL);
        txt(word, x, y - 1, scale, C_PANEL);
        txt(word, x + 1, y, scale, C_PANEL);
        txt(word, x, y + 1, scale, C_PANEL);
    }
    txt(word, x + 1, y + 1, scale, C_PANEL);
    txt(word, x, y, scale, color);
}
static void Center(const char *word, int y, int size, int ink) {
    Label(word, (WIDTH - ((int)strlen(word) * 4 - 1) * size) / 2, y, size, ink);
}

static void Logo(const char *word, int y, int scale, int warm) {
    int origin = (WIDTH - ((int)strlen(word) * 6 - 1) * scale) / 2 - 2;
    if (y + 7 * scale + 4 <= band_top || y - 1 >= band_top + BAND_H) return;
    for (int shadow = 1; shadow >= 0; shadow--) {
        for (int i = 0; word[i]; i++) {
            const char *letter = strchr(title_letters, word[i]);
            if (!letter) continue;
            const uint8_t *rows = title_rows[letter - title_letters];
            for (int r = 0; r < 7; r++) {
                int ink = C_TXT;
                if (r >= 3) ink = warm ? C_BUL : C_MINT;
                if (r >= 5) ink = warm ? C_EN : C_PL;
                for (int c = 0; c < 5; c++) {
                    if (!(rows[r] & (16 >> c))) continue;
                    int left = origin + (6 * i + c) * scale + (6 - r) * scale / 4;
                    int top = y + r * scale;
                    if (shadow) rect(left - 1, top - 1, scale + 2, scale + 5, C_PANEL);
                    else rect(left, top, scale, scale, ink);
                }
            }
        }
    }
}

static void Menu(uint32_t clock_ms) {
    char score[24];
    snprintf(score, sizeof score, "REKOR %05d", best_score);
    Center(score, 3, 1, C_TXT);
    Logo("SPACE", 12, 2, 0);
    Logo("DEFENDER", 30, 3, 1);
    int bob = (clock_ms / 140) % 6;
    if (bob > 3) bob = 6 - bob;
    int y = 56 + bob;
    for (int i = 0; i < 4; i++) {
        int x = 67 - (int)((clock_ms / 15 + i * 13) % 66);
        rect(x, y + 5 + i * 3, 5 + i, 1, i & 1 ? C_PART : C_BUL);
    }
    Ship(68, y, 2, clock_ms / 80);
    int ink = craft == NOVA ? C_BUL : C_MINT;
    Center(craft == NOVA ? "NOVA" : "ORBIT", 81, 2, ink);
    int shift = clock_ms / 350 % 2;
    for (int k = 0; k < 4; k++) {
        int x = 50 + k - shift;
        pxl(x, 85 - k, C_TXT); pxl(x, 85 + k, C_TXT);
        pxl(159 - x, 85 - k, C_TXT); pxl(159 - x, 85 + k, C_TXT);
    }
    Center(craft == NOVA ? "LASER ION" : "PERISAI MAGNET", 95, 1, C_TXT);
    Label("TEMBAK", 9, 108, 1, C_BUL);
    Label("MANUAL", 38, 108, 1, C_TXT);
    Label("ATAS", 101, 108, 1, C_MINT);
    Label("AUTO", 123, 108, 1, C_TXT);
}

static void Status_Lights(void) {
    static const uint8_t keys[5] = { BTN_LEFT, BTN_UP, BTN_DOWN, BTN_RIGHT, BTN_FIRE };
    static const uint8_t icons[5][5] = {
        {0x20,0x60,0xF8,0x60,0x20}, {0x20,0x70,0xF8,0x20,0x20},
        {0x20,0x20,0xF8,0x70,0x20}, {0x20,0x30,0xF8,0x30,0x20},
        {0x20,0x70,0xF8,0x70,0x20}
    };
    if (band_top != HEIGHT - BAND_H) return;
    for (int i = 0; i < 5; i++)
        spr(icons[i], 5, 113 + 9 * i, 109, Btn_Low(keys[i]) ? C_BUL : C_STAR);
}

static void Hud(void) {
    if (band_top >= 14 && band_top + BAND_H <= 106) return;
    char num[24];
    static const uint8_t heart[5] = { 0x50, 0xF8, 0xF8, 0x70, 0x20 };
    int ink = craft == NOVA ? C_BUL : C_MINT;
    snprintf(num, sizeof num, "%05d", sc);
    Label(num, 4, 3, 2, C_TXT);
    snprintf(num, sizeof num, boss_on ? "BOS %d" : "LV %d", level);
    Center(num, 3, 1, boss_on ? C_EBUL : C_MINT);
    rect(61, 10, 38, 2, C_SHADE);
    if (boss_on) rect(61, 10, 38 * boss_hp / boss_max, 2, C_EBUL);
    else rect(61, 10, 38 * lvl_kills / Level_Need(), 2, C_MINT);
    for (int i = 0; i < LIFE_MAX; i++) spr(heart, 5, 119 + i * 8, 5, i < lv ? C_LIFE : C_SHADE);
    if (combo_ticks) {
        snprintf(num, sizeof num, "X%d", combo);
        Label(num, 47, 4, 1, C_BUL);
        rect(47, 11, 8 * combo_ticks / COMBO_TIME, 1, C_BUL);
    }
    Label(craft == NOVA ? "NOVA" : "ORBIT", 4, 108, 1, ink);
    for (int i = 0; i < CHARGE_MAX; i++) {
        int x = 28 + 6 * i;
        for (int j = 0; j < 5; j++)
            rect(x - j / 2, 108 + j, 4, 1, i < charge ? ink : C_SHADE);
    }
    if (field) rect(27, 108, 23 * field / FIELD_TICKS, 5, C_MINT);
    if (charge == CHARGE_MAX && !field && !beam) Label("TEMBAK", 54, 108, 1, C_BUL);
    else if (auto_fire) Label("AUTO", 54, 108, 1, C_PL);
    if (pw_triple) {
        pu_icon(85, 106, PU_TRIPLE);
        rect(85, 115, (7 * pw_triple + PU_TICKS - 1) / PU_TICKS, 1, C_PU);
    }
    if (pw_rapid) {
        pu_icon(97, 106, PU_RAPID);
        rect(97, 115, (7 * pw_rapid + PU_TICKS - 1) / PU_TICKS, 1, C_PU);
    }
    Status_Lights();
}

static void Battle(void) {
    for (int i = 0; i < nb; i++) {
        int x = (int)bl[i].x, y = (int)bl[i].y;
        rect(x - 2, y, 5, 1, C_BUL);
        rect(x + 1, y, 2, 1, C_TXT);
    }
    for (int i = 0; i < ne; i++) {
        int kind = en[i].drift != 0;
        Sprite(ENEMY_W, ENEMY_H, drones[kind], (int)en[i].x, (int)en[i].y, 1);
    }
    if (pod_x > -12) {
        Label("SOS", pod_x, pod_y - 7, 1, t % 16 < 8 ? C_MINT : C_TXT);
        rect(pod_x, pod_y + 1, 10, 6, C_PANEL);
        rect(pod_x + 1, pod_y, 8, 8, C_MINT);
        rect(pod_x + 2, pod_y + 1, 6, 6, C_PANEL);
        rect(pod_x + 4, pod_y + 2, 2, 4, C_TXT);
        rect(pod_x + 3, pod_y + 3, 4, 2, C_TXT);
    }
    for (int i = 0; i < npu; i++) pu_icon((int)pu[i].x, (int)pu[i].y, pu[i].kind);
    for (int i = 0; i < neb; i++) {
        int x = (int)eb[i].x, y = (int)eb[i].y;
        rect(x, y - 1, 4, 3, C_EBUL);
        rect(x, y, 2, 1, C_TXT);
    }
    if (boss_on) Carrier((int)bx, (int)by);
    for (int i = 0; i < np; i++)
        pxl((int)pt[i].x, (int)pt[i].y, pt[i].l > 8 ? C_BUL : C_PART);
    if (beam) {
        int x = (int)px + SHIP_W;
        rect(x, beam_y - 2, WIDTH - x, 5, C_EN);
        rect(x, beam_y - 1, WIDTH - x, 3, C_BUL);
        rect(x, beam_y, WIDTH - x, 1, C_TXT);
    }
    Ship((int)px, (int)py, 1, t);
    if ((field || (shield && (shield / 3) % 2 == 0)) &&
        (int)py + 13 >= band_top && (int)py - 5 < band_top + BAND_H) {
        int x = (int)px + 5, y = (int)py + 4;
        for (int dy = -9; dy <= 9; dy++) {
            for (int dx = -9; dx <= 9; dx++) {
                int d = dx * dx + dy * dy;
                if (d >= 72 && d <= 88) pxl(x + dx, y + dy, field ? C_MINT : C_TXT);
            }
        }
    }
    if (banner > 0) Center(banner_txt, 18, 1, boss_on ? C_LIFE : C_TXT);
    Hud();
}

static void Debrief(int sent) {
    char text[36];
    Center("GAME OVER", 14, 2, C_LIFE);
    snprintf(text, sizeof text, "%05d", sc);
    int scale = strlen(text) <= 7 ? 4 : 3;
    Center(text, 34, scale, C_TXT);
    snprintf(text, sizeof text, "LV %d  KILL %d  SOS %d  %lu S", level, kills, rescued, stats.time_s);
    Center(text, 61, 1, C_TXT);
    snprintf(text, sizeof text, "REKOR %d", best_score);
    Center(text, 86, 2, C_BUL);
    if (sent) Center(auto_fire ? "ATAS KE MENU" : "TEMBAK KE MENU", 108, 1, C_MINT);
}

static void Render(game_state_t current, int sent) {
    uint8_t new_scene = current == STATE_PLAYING ? 1 + (level - 1) % 3 : 0;
    repaint = new_scene != scene;
    scene = new_scene;
    uint32_t now = sys_tick_ms;
    memset(dirty, 0, sizeof dirty);
    for (band_top = 0; band_top < HEIGHT; band_top += BAND_H) {
        memset(band, 0, sizeof band);
        for (int i = 0; i < NSTAR; i++)
            pxl((int)st[i].x, (int)st[i].y, st[i].s == 1 ? C_STAR : C_SHADE);
        if (current == STATE_MENU) Menu(now);
        else if (current == STATE_PLAYING) Battle();
        else Debrief(sent);
        Commit_Band();
    }
}
#ifdef TES_LAYAR
// Program uji layar (pio run -e tes_layar -t upload): seluruh layar merah, hijau, biru, putih
// bergantian tiap 1 detik, tanpa game. LED biru BlackPill (PC13) berganti nyala tiap warna.
volatile uint8_t tft_id_up[4], tft_id_dn[4];   // jawaban ID layar lewat SDO -> PB4, dibaca lewat SWD
static void bb_clk(int level) {            // SCK digerakkan program, pelan (sekitar 250 kHz)
    GPIOA->BSRR = level ? (1U << 5) : (1U << (5 + 16));
    for (volatile int i = 0; i < 40; i++);
}
static void bb_out(uint8_t v) {            // kirim 8 bit, layar membaca di sisi naik SCK
    for (int b = 7; b >= 0; b--) {
        GPIOA->BSRR = (v >> b) & 1 ? (1U << 7) : (1U << (7 + 16));
        bb_clk(0); bb_clk(1);
    }
}
// Tanya ID layar (perintah 0xD3). ILI9341 asli menjawab 0x00 0x93 0x41. Kabel SDO layar harus
// ke PB4. pupd: 1 = pull-up, 2 = pull-down: tanpa jawaban terbaca 0xFF (pull-up) atau 0x00 (pull-down).
static void TFT_ReadId(volatile uint8_t *id, uint32_t pupd) {
    SPI1_Wait();
    GPIOA->MODER = (GPIOA->MODER & ~((3U << 10) | (3U << 14))) | (1U << 10) | (1U << 14);  // PA5, PA7 keluaran biasa
    GPIOB->MODER &= ~(3U << 8);                                                            // PB4 masukan
    GPIOB->PUPDR = (GPIOB->PUPDR & ~(3U << 8)) | (pupd << 8);
    GPIOA->BSRR = (1U << 4);                // CS = 1
    GPIOB->BSRR = (1U << (0 + 16));         // DC = 0 (perintah)
    GPIOA->BSRR = (1U << (4 + 16));         // CS = 0
    GPIOA->BSRR = (1U << (5 + 16));         // SCK = 0
    bb_out(0xD3);
    GPIOB->BSRR = (1U << 0);                // DC = 1
    for (int bit = -1; bit < 32; bit++) {   // bit -1 = satu clock dummy sebelum data
        bb_clk(0);
        int in = (GPIOB->IDR >> 4) & 1;
        bb_clk(1);
        if (bit < 0) continue;
        if (bit % 8 == 0) id[bit / 8] = 0;
        id[bit / 8] = (uint8_t)((id[bit / 8] << 1) | in);
    }
    GPIOA->BSRR = (1U << 4);                // CS = 1
    GPIOA->MODER = (GPIOA->MODER & ~((3U << 10) | (3U << 14))) | (2U << 10) | (2U << 14);  // kembali ke SPI
}
static void Tes_Layar(void) {
    static const uint16_t warna[4] = { 0xF800, 0x07E0, 0x001F, 0xFFFF };
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOCEN;
    GPIOC->MODER |= (1U << (13 * 2));
    for (int i = 0;; i = (i + 1) & 3) {
        TFT_Window(0, 0, 320, 240);
        for (int n = 0; n < 320 * 240; n++) {
            while (!(SPI1->SR & SPI_SR_TXE)); SPI1->DR = warna[i] >> 8;
            while (!(SPI1->SR & SPI_SR_TXE)); SPI1->DR = warna[i] & 0xFF;
        }
        GPIOC->ODR ^= (1U << 13);
        TFT_ReadId(tft_id_up, 1); TFT_ReadId(tft_id_dn, 2);
        Delay_ms(1000);
    }
}
#endif
//@MAIN
int main(void) {
    RCC_Init(); GPIO_Init(); SPI1_Init(); USART2_Init();
    TIM2_Init(); TIM3_PWM_Init(); EXTI_Init(); TFT_Init();
#ifdef TES_LAYAR
    Tes_Layar();
#endif
    uint32_t t_over = 0;                   // waktu nyawa terakhir habis
    uint8_t sent = 0;                      // 1 = skor sudah dikirim
    uint32_t draw_start = 0;
    volatile frame_stats_t *sample = NULL;
    Stars_Init(); Game_Reset();
    while (1) {
        Input_Update();                    // debounce, tiap 1 ms
        Buzzer_Update();                   // matikan nada yang habis
        if (!SPI1_Busy() && (next_tile < TILE_COUNT || dma_error)) {
            TFT_NextTile();
        }
        if (sample && next_tile == TILE_COUNT && !SPI1_Busy()) {
            uint32_t elapsed = sys_tick_ms - draw_start;
            sample->frames++;
            sample->total_ms += elapsed;
            if (elapsed > sample->peak_ms) sample->peak_ms = elapsed;
            sample = NULL;
        }
        if (!frame_33ms) {
            // IRQ DMA membangunkan CPU untuk blok berikutnya, TIM2 tiap 1 ms.
            if (next_tile == TILE_COUNT || SPI1_Busy()) __WFI();
            continue;
        }
        frame_33ms = 0;
        switch (state) {
        case STATE_MENU:
            if (Input_Pressed(BTN_LEFT)) craft = NOVA;
            if (Input_Pressed(BTN_RIGHT)) craft = ORBIT;
            if (pressed[BTN_FIRE] || pressed[BTN_UP]) {
                auto_fire = pressed[BTN_UP] && !pressed[BTN_FIRE];
                rng ^= sys_tick_ms;        // musuh berbeda tiap permainan
                Input_Clear();
                Game_Reset(); Buzzer_Play(&snd_start);
                state = STATE_PLAYING;
            }
            break;
        case STATE_PLAYING:
            Game_Update();                 // gerak, peluru, musuh, skor
            if (lv <= 0) {
                Buzzer_Play(&snd_game_over);
                if (sc > best_score) best_score = sc;
                t_over = sys_tick_ms; sent = 0;
                stats = (game_stats_t){ sc, kills, (t_over - t_start) / 1000 };
                state = STATE_GAME_OVER;
            }
            break;
        case STATE_GAME_OVER:
            Input_Clear();                 // tombol diabaikan selama 2 detik
            if (sys_tick_ms - t_over >= 2000) state = STATE_SEND_SCORE;
            break;
        case STATE_SEND_SCORE:
            if (!sent) {                   // kirim tepat satu kali
                USART2_SendScore(&stats);  // JSON ke ESP-01S
                sent = 1; Input_Clear();
            }
            if (Input_Pressed(BTN_FIRE) || (auto_fire && Input_Pressed(BTN_UP))) {
                Input_Clear();
                state = STATE_MENU;
            }
            break;
        }
        Stars_Update();
        // Game tetap 30 langkah per detik; gambar dikirim saat DMA kosong,
        // jadi SPI lambat hanya menurunkan FPS, bukan kecepatan game.
        if (next_tile == TILE_COUNT && !SPI1_Busy() && !dma_error) {
            draw_start = sys_tick_ms;
            Render(state, sent);
            if (!repaint && state <= STATE_PLAYING) sample = &timing[state];
            next_tile = 0;
        } else if (sample) {
            sample->missed++;
        }
    }
}
