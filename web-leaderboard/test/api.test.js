// npm test : memanggil handler asli dengan database di .env.local, lalu menghapus baris ujinya
import test, { after } from 'node:test';
import assert from 'node:assert/strict';
import { createHmac, randomBytes } from 'node:crypto';
import { neon } from '@neondatabase/serverless';
import { GET, POST } from '../api/scores.js';

const sql = neon(process.env.DATABASE_URL);
const id = randomBytes(4).toString('hex') + '-1';
const kirim = (isi, tanda) => {
  const body = typeof isi === 'string' ? isi : JSON.stringify(isi);
  tanda ??= createHmac('sha256', process.env.KUNCI_ESP).update(body).digest('hex');
  return POST(new Request('http://x/api/scores', { method: 'POST', body, headers: { 'X-Tanda': tanda } }));
};
const skor = { id, score: 9999999, kills: 141, time: 89 };
after(() => sql`DELETE FROM scores WHERE game_id = ${id}`);

test('tanda salah atau kosong ditolak', async () => {
  assert.equal((await kirim(skor, 'ab'.repeat(32))).status, 401);
  assert.equal((await kirim(skor, '')).status, 401);
});
test('data rusak ditolak', async () => {
  for (const isi of ['bukan json', 'null', { ...skor, score: -1 }, { ...skor, kills: 1.5 }, { ...skor, id: 'x' }, { ...skor, time: '89' }])
    assert.equal((await kirim(isi)).status, 400, JSON.stringify(isi));
  assert.equal((await kirim('x'.repeat(201))).status, 413);
});
test('skor tersimpan sekali walau dikirim dua kali, lalu tampil di papan', async () => {
  assert.equal((await kirim(skor)).status, 201);
  assert.equal((await kirim(skor)).status, 200);
  const d = await (await GET()).json();
  assert.equal(d.top.filter((r) => r.score === skor.score).length, 1);
  assert.deepEqual([d.top[0].score, d.last.rank, d.last.kills, d.last.time_s], [9999999, 1, 141, 89]);
});
