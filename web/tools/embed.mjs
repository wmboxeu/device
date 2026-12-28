// Pakuje panel (gzip -9), paczki językowe dist/lang/*.json (każda osobno gzip -9) oraz manifest i ikony (surowo) do nagłówka C++ dla komponentu wmbox.
// Użycie: node web/tools/embed.mjs <wejście.html> <wyjście.h>
// Manifest i ikony są czytane z katalogu pliku wejściowego (vite kopiuje tam public/).
import { existsSync, readdirSync, readFileSync, writeFileSync } from 'node:fs';
import { gzipSync, constants } from 'node:zlib';
import { basename, dirname, join } from 'node:path';

// panel ponad tę wielkość po kompresji to sygnał, że coś ciężkiego trafiło do paczki
// (z zakładką powiadomień ntfy ok. 65 KB; serwowany prosto z flasha, bez kopii w RAM)
const PANEL_GZ_BUDGET = 73728;

const [input, output] = process.argv.slice(2);
if (!input || !output) {
  console.error('Użycie: node web/tools/embed.mjs <wejście.html> <wyjście.h>');
  process.exit(2);
}

const html = readFileSync(input);
const gz = gzipSync(html, { level: constants.Z_BEST_COMPRESSION });
// stały nagłówek gzip (bez czasu i systemu), żeby ten sam plik dawał ten sam wynik
gz.writeUInt32LE(0, 4);
gz[9] = 0xff;

if (gz.length > PANEL_GZ_BUDGET) {
  console.error(`Panel po kompresji ma ${gz.length} B, limit to ${PANEL_GZ_BUDGET} B. Nagłówek nie powstał.`);
  process.exit(1);
}

// PNG są już skompresowane; manifest i SVG są małe – wszystko idzie bez gzip
const dir = dirname(input);
const assets = [
  ['WMBOX_PANEL_GZ', gz, `${basename(input)} (${html.length} B, gzip)`],
  ['WMBOX_MANIFEST', readFileSync(join(dir, 'manifest.webmanifest')), 'manifest.webmanifest'],
  ['WMBOX_ICON_192_PNG', readFileSync(join(dir, 'icon-192.png')), 'icon-192.png'],
  ['WMBOX_ICON_512_PNG', readFileSync(join(dir, 'icon-512.png')), 'icon-512.png'],
  ['WMBOX_APPLE_TOUCH_PNG', readFileSync(join(dir, 'apple-touch-icon.png')), 'apple-touch-icon.png'],
  ['WMBOX_FAVICON_SVG', readFileSync(join(dir, 'favicon.svg')), 'favicon.svg'],
];

// paczki językowe (poza polskim, który jest w panelu): tools/langs.mjs tworzy je w dist/lang
const gzip = (buf) => {
  const g = gzipSync(buf, { level: constants.Z_BEST_COMPRESSION });
  g.writeUInt32LE(0, 4);
  g[9] = 0xff;
  return g;
};
const langDir = join(dir, 'lang');
const langs = existsSync(langDir)
  ? readdirSync(langDir)
      .filter((f) => /^[a-z]{2}\.json$/.test(f))
      .sort()
      .map((f) => ({ code: f.slice(0, 2), gz: gzip(readFileSync(join(langDir, f))) }))
  : [];

function bytes(buf) {
  const lines = [];
  for (let i = 0; i < buf.length; i += 16) {
    lines.push('    ' + Array.from(buf.subarray(i, i + 16), (b) => `0x${b.toString(16).padStart(2, '0')}`).join(', ') + ',');
  }
  return lines.join('\n');
}

const arrays = assets.map(
  ([name, buf, src]) => `// ${src}: ${buf.length} B
inline constexpr uint8_t ${name}[] = {
${bytes(buf)}
};
inline constexpr size_t ${name}_LEN = ${buf.length};
`,
);

const out = `// Plik generowany – nie edytuj. Źródło: ${basename(input)} (${html.length} B, gzip ${gz.length} B) i pliki z ${basename(dir)}/.
// Odtworzenie: node web/tools/embed.mjs ${input.replaceAll('\\', '/')} ${output.replaceAll('\\', '/')}
#pragma once

#include <cstddef>
#include <cstdint>

namespace esphome::wmbox {

${arrays.join('\n')}
// Paczki językowe: GET /lang/<code>.json, treść gzip
struct LangAsset {
  const char *code;
  const uint8_t *data;
  size_t len;
};
${langs.map((l) => `inline constexpr uint8_t WMBOX_LANG_${l.code.toUpperCase()}[] = {\n${bytes(l.gz)}\n};`).join('\n')}
inline constexpr LangAsset WMBOX_LANGS[] = {
${langs.map((l) => `    {"${l.code}", WMBOX_LANG_${l.code.toUpperCase()}, ${l.gz.length}},`).concat('    {nullptr, nullptr, 0},  // zapobiega pustej tablicy').join('\n')}
};
inline constexpr size_t WMBOX_LANGS_COUNT = ${langs.length};

}  // namespace esphome::wmbox
`;

writeFileSync(output, out);
const total = assets.slice(1).reduce((n, [, buf]) => n + buf.length, 0);
const langTotal = langs.reduce((n, l) => n + l.gz.length, 0);
console.log(`${output}: gzip ${gz.length} B (z ${html.length} B), manifest i ikony ${total} B, języki: ${langs.length} (${langTotal} B)`);
