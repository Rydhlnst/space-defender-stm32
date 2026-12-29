// GET  /api/scores : 10 skor tertinggi, permainan terakhir, dan jumlah permainan
// POST /api/scores : skor dari ESP-01S, badan JSON ditandatangani HMAC-SHA256 di header X-Tanda
import { createHmac, timingSafeEqual } from 'node:crypto';
import { neon } from '@neondatabase/serverless';

const sql = neon(process.env.DATABASE_URL);
const json = (data, status = 200, cache = 'no-store') =>
  Response.json(data, { status, headers: { 'Cache-Control': cache } });

function tandaBenar(badan, tanda) {
  const benar = createHmac('sha256', process.env.KUNCI_ESP).update(badan).digest();
  const kiriman = Buffer.from(tanda ?? '', 'hex');
  return kiriman.length === benar.length && timingSafeEqual(kiriman, benar);
}

const bulat = (n, maks) => Number.isInteger(n) && n >= 0 && n <= maks;

export async function GET() {
  const [top, last, total] = await sql.transaction([
    sql`SELECT no::int, score, kills, time_s, created_at FROM scores ORDER BY score DESC, no LIMIT 10`,
    sql`SELECT no::int, score, kills, time_s, created_at,
          (SELECT count(*)::int + 1 FROM scores b
            WHERE b.score > a.score OR (b.score = a.score AND b.no < a.no)) AS rank
        FROM scores a ORDER BY no DESC LIMIT 1`,
    sql`SELECT count(*)::int AS n FROM scores`,
  ]);
  return json({ top, last: last[0] ?? null, total: total[0].n }, 200, 'public, max-age=0, s-maxage=2');
}

export async function POST(request) {
  const badan = await request.text();
  if (badan.length > 200) return json({ error: 'terlalu panjang' }, 413);
  if (!tandaBenar(badan, request.headers.get('x-tanda'))) return json({ error: 'tanda salah' }, 401);
  let d;
  try { d = JSON.parse(badan); } catch { return json({ error: 'bukan JSON' }, 400); }
  if (!/^[0-9a-f]{8}-\d{1,10}$/.test(d?.id) || !bulat(d.score, 1e7) || !bulat(d.kills, 1e5) || !bulat(d.time, 86400))
    return json({ error: 'data skor salah' }, 400);
  // ESP mengirim ulang saat jawaban hilang, jadi id yang sama hanya disimpan sekali.
  const baru = await sql`INSERT INTO scores (game_id, score, kills, time_s)
    VALUES (${d.id}, ${d.score}, ${d.kills}, ${d.time}) ON CONFLICT (game_id) DO NOTHING RETURNING no`;
  return json({ ok: true, baru: baru.length === 1 }, baru.length ? 201 : 200);
}
