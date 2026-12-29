// Pemeriksaan konfigurasi digital Space Defender rev C.
// Angka acuan: RM0383 (STM32F411 reference manual) dan datasheet STM32F411xC/E (tabel AF),
// ILI9341 datasheet (siklus tulis SPI >= 100 ns), modul LCD wiki MSP2202.
const out = [];
const ok = (cond, msg) => { out.push((cond ? 'LULUS ' : 'GAGAL ') + msg); return cond; };

// ---------------- peta pin ----------------
const pins = {
  PA0: { fn: 'BTN_FIRE', mode: 'in-pu', exti: 0 }, PA1: { fn: 'BTN_UP', mode: 'in-pu', exti: 1 },
  PB5: { fn: 'BTN_DOWN', mode: 'in-pu', exti: 5 }, PB6: { fn: 'BTN_LEFT', mode: 'in-pu', exti: 6 },
  PB7: { fn: 'BTN_RIGHT', mode: 'in-pu', exti: 7 },
  PA5: { fn: 'SPI1_SCK', af: 5 }, PA7: { fn: 'SPI1_MOSI', af: 5 }, PA4: { fn: 'TFT_CS', mode: 'out' },
  PA6: { fn: 'TFT_RESET', mode: 'out' }, PB0: { fn: 'TFT_DC', mode: 'out' },
  PA11: { fn: 'OTG_FS_DM', af: 10 }, PA12: { fn: 'OTG_FS_DP', af: 10 },
  PA2: { fn: 'USART2_TX', af: 7 }, PA3: { fn: 'USART2_RX', af: 7, in5v: true }, PB1: { fn: 'TIM3_CH4', af: 2 },
};
// fungsi alternatif yang valid (datasheet STM32F411xC/E, Table 9 "Alternate function mapping")
const afTable = {
  'PA5/5': 'SPI1_SCK', 'PA7/5': 'SPI1_MOSI', 'PA2/7': 'USART2_TX', 'PA3/7': 'USART2_RX', 'PB1/2': 'TIM3_CH4',
  'PA11/10': 'OTG_FS_DM', 'PA12/10': 'OTG_FS_DP',
};
// pin five-volt tolerant yang sudah dicek di DS10314 Table 8 (kolom I/O structure = FT); PA0 dan PB5 = TC (tidak tahan 5 V)
const FT = ['PA2', 'PA3', 'PA4', 'PA5', 'PA6', 'PA7', 'PA9', 'PA10', 'PB12', 'PB13'];
for (const [p, c] of Object.entries(pins)) if (c.in5v) ok(FT.includes(p), `${p} menerima 5 V dari level shifter adapter ESP, harus pin FT`);
for (const [p, c] of Object.entries(pins)) if (c.af !== undefined)
  ok(afTable[`${p}/${c.af}`] === c.fn, `${p} AF${c.af} = ${c.fn}`);

// pin yang tidak boleh dipakai di BlackPill (SWD, BOOT1; PA11/PA12 sengaja dipakai sebagai USB host, kristal, flash opsional dibahas terpisah)
const reserved = { PA13: 'SWDIO', PA14: 'SWCLK', PB2: 'BOOT1', PC14: 'OSC32_IN', PC15: 'OSC32_OUT', PH0: 'HSE', PH1: 'HSE' };
for (const p of Object.keys(pins)) ok(!(p in reserved), `${p} tidak memakai pin khusus board (${reserved[p] || 'bebas'})`);

// header BlackPill V3 (dari simbol KiCad resmi WeAct)
const header = ['PB12','PB13','PB14','PB15','PA8','PA9','PA10','PA11','PA12','PA15','PB3','PB4','PB5','PB6','PB7','PB8','PB9','PC13','PC14','PC15','PA0','PA1','PA2','PA3','PA4','PA5','PA6','PA7','PB0','PB1','PB10'];
for (const p of Object.keys(pins)) ok(header.includes(p), `${p} tersedia di header BlackPill`);

// EXTI: satu nomor line hanya untuk satu port
const lines = {}; for (const [p, c] of Object.entries(pins)) if (c.exti !== undefined) {
  ok(+p.slice(2) === c.exti, `${p} -> EXTI${c.exti}`);
  ok(!(c.exti in lines), `EXTI${c.exti} tidak dipakai dua kali` + (lines[c.exti] ? ` (bentrok ${lines[c.exti]})` : ''));
  lines[c.exti] = p;
}
const irq = (l) => (l <= 4 ? `EXTI${l}_IRQn` : l <= 9 ? 'EXTI9_5_IRQn' : 'EXTI15_10_IRQn');
out.push('INFO  handler: ' + Object.entries(lines).map(([l, p]) => `${p}->${irq(+l)}`).join(', '));

// ---------------- clock ----------------
const HSE = 25e6, M = 25, N = 192, PP = 2, PQ = 4; // PLL dari kristal 25 MHz BlackPill
const vco = (HSE / M) * N, HCLK = vco / PP, PCLK2 = HCLK, PCLK1 = HCLK / 2, TIMCLK = PCLK1 * 2;
ok(HSE / M >= 1e6 && HSE / M <= 2e6, `PLL masukan = ${HSE / M / 1e6} MHz (batas 1-2 MHz)`);
ok(vco >= 100e6 && vco <= 432e6, `PLL VCO = ${vco / 1e6} MHz (batas 100-432 MHz)`);
ok(vco / PQ === 48e6, `Clock USB = ${vco / PQ / 1e6} MHz, harus tepat 48 MHz`);
ok(HCLK <= 100e6 && PCLK1 <= 50e6 && PCLK2 <= 100e6, `HCLK = ${HCLK / 1e6}, APB1 = ${PCLK1 / 1e6}, APB2 = ${PCLK2 / 1e6} MHz dalam batas F411 (flash 3 wait state, VOS scale 1)`);
const spiDiv = (pclk, br) => pclk / 2 ** (br + 1);
const spiSafe = spiDiv(PCLK2, 3), spiFast = spiDiv(PCLK2, 1);
ok(spiSafe <= 1 / 100e-9, `SPI1 awal BR=3: ${spiSafe / 1e6} MHz <= 10 MHz (batas tulis datasheet ILI9341)`);
out.push(`INFO  SPI1 cepat BR=1: ${spiFast / 1e6} MHz, DI ATAS batas datasheet ILI9341 (10 MHz); uji di layar asli`);

// USART2 115200, OVER8 = 0
const div = PCLK1 / (16 * 115200); let mant = Math.floor(div); let frac = Math.round((div - mant) * 16);
if (frac === 16) { mant++; frac = 0; }
const baud = PCLK1 / (16 * (mant + frac / 16)); const err = Math.abs(baud - 115200) / 115200 * 100;
ok(err < 1, `USART2 BRR = 0x${((mant << 4) | frac).toString(16).toUpperCase()} (mantissa ${mant}, fraction ${frac}) -> ${baud.toFixed(1)} bps, galat ${err.toFixed(3)} %`);

// TIM2 tick 1 ms
const psc2 = TIMCLK / 1e6 - 1, arr2 = 999; const tick = ((psc2 + 1) * (arr2 + 1)) / TIMCLK;
ok(Math.abs(tick - 1e-3) < 1e-9, `TIM2 PSC=${psc2} ARR=${arr2} -> ${tick * 1e3} ms`);

// TIM3 PWM nada 250..1250 Hz, 16-bit
const tones = [250, 500, 880, 1250];
for (const f of tones) { const arr = Math.round(1e6 / f) - 1; const real = 1e6 / (arr + 1);
  ok(arr <= 65535, `TIM3 ${f} Hz: PSC=${psc2} ARR=${arr} CCR4=${Math.round((arr + 1) / 2)} (duty 50 %) -> ${real.toFixed(2)} Hz`); }

// ---------------- anggaran waktu per frame (33 ms) ----------------
const ms = (w, h, hz) => (w * h * 16) / hz * 1e3;   // RGB565
ok(320 * 240 * 2 > 128 * 1024, `Framebuffer penuh ${320 * 240 * 2} byte tidak muat di RAM ${128 * 1024} byte, jadi dipakai buffer 128x64 16 warna (4 bit, 4 KB) yang diperbesar 2x`);
out.push(`INFO  layar penuh 320x240: ${ms(320, 240, spiSafe).toFixed(1)} ms di ${spiSafe / 1e6} MHz, ${ms(320, 240, spiFast).toFixed(1)} ms di ${spiFast / 1e6} MHz`);
const area = ms(256, 128, spiFast);
ok(area < 33, `Area game 256x128: ${area.toFixed(1)} ms di ${spiFast / 1e6} MHz (< 33 ms, 30 FPS)`);
const safeRows = Math.floor(33 * 0.8 / ms(256, 2, spiSafe));
out.push(`INFO  di ${spiSafe / 1e6} MHz maksimal ${safeRows} dari 64 baris game per frame (80 % waktu), jadi kirim hanya baris yang berubah`);

console.log(out.join('\n'));
const fails = out.filter((l) => l.startsWith('GAGAL')).length;
console.log(`\nRingkasan: ${out.filter((l) => l.startsWith('LULUS')).length} lulus, ${fails} gagal`);
process.exit(fails ? 1 : 0);
