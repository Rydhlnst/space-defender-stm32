// Penerus skor di laptop: ESP-01S (firmware AT bawaan, TCP biasa) -> laptop -> HTTPS -> website.
// Jalankan: node --env-file=.env.local penerus.mjs   Biarkan terbuka selama bermain.
import net from 'node:net';
import { createHmac, randomBytes } from 'node:crypto';

const URL_SKOR = process.env.URL_SKOR ?? 'https://space-defender-leaderboard.vercel.app/api/scores';
const PORT = 5050;
const awal = randomBytes(4).toString('hex');
const jam = () => new Date().toLocaleTimeString('id-ID');
const antre = [];                          // shortcut: di RAM, skor yang belum terkirim hilang bila program ditutup
let nomor = 0, sibuk = false;

async function kirim() {
  if (sibuk) return;
  sibuk = true;
  while (antre.length) {
    const badan = antre[0];
    const tanda = createHmac('sha256', process.env.KUNCI_ESP).update(badan).digest('hex');
    const kode = await fetch(URL_SKOR, { method: 'POST', body: badan, headers: { 'X-Tanda': tanda }, signal: AbortSignal.timeout(8000) })
      .then((r) => r.status, () => 0);
    console.log(jam(), kode === 201 || kode === 200 ? 'Masuk website' : `Gagal (${kode})`, badan);
    if ([200, 201, 400].includes(kode)) antre.shift();
    else await new Promise((r) => setTimeout(r, 5000));
  }
  sibuk = false;
}

net.createServer((s) => {
  console.log(jam(), 'ESP tersambung', s.remoteAddress);
  s.setKeepAlive(true, 10000);
  let sisa = '';
  s.on('data', (d) => {
    const baris = (sisa + d.toString('latin1')).split('\n');
    sisa = baris.pop().slice(-200);
    for (const b of baris) {
      // Format sama dengan USART2_SendScore() di firmware STM32
      const m = b.match(/\{"score":(\d{1,8}),"kills":(\d{1,6}),"time":(\d{1,5})\}/);
      if (!m) continue;
      antre.push(JSON.stringify({ id: `${awal}-${++nomor}`, score: +m[1], kills: +m[2], time: +m[3] }));
      kirim();
    }
  });
  s.on('error', () => {});
  s.on('close', () => console.log(jam(), 'ESP terputus'));
}).on('error', (e) => {
  console.log(e.code === 'EADDRINUSE' ? 'Penerus sudah berjalan di jendela lain, tidak perlu dijalankan lagi.' : e.message);
  process.exit(1);
}).listen(PORT, '0.0.0.0', () => console.log(`Menunggu ESP di port ${PORT}`));
