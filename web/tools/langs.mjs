// Paczki językowe poza polskim (który jest w panelu): src/locales/<kod>.json → dist/lang/<kod>.json (bez spacji).
// Użycie: node tools/langs.mjs  (po `vite build`, bo ten czyści dist/)
import { mkdirSync, readdirSync, readFileSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const root = join(dirname(fileURLToPath(import.meta.url)), '..');
const src = join(root, 'src', 'locales');
const out = join(root, 'dist', 'lang');

mkdirSync(out, { recursive: true });
let total = 0;
for (const file of readdirSync(src).filter((f) => f.endsWith('.json') && f !== 'pl.json')) {
  const min = JSON.stringify(JSON.parse(readFileSync(join(src, file), 'utf8')));
  writeFileSync(join(out, file), min);
  total += 1;
}
console.log(`dist/lang: ${total} języków`);
