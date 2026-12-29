import { createHmac } from 'node:crypto';
import { readFileSync } from 'node:fs';
const [cara, a, tanda] = process.argv.slice(2);
const badan = readFileSync('badan.tmp');
if (cara === 'hmac') console.log(createHmac('sha256', a).update(badan).digest('hex').toUpperCase());
else console.log(await fetch(a, { method: 'POST', body: badan, headers: { 'Content-Type': 'application/json', 'X-Tanda': tanda } }).then((r) => r.status, () => -1));
