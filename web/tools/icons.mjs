// Ikony panelu wmbox: logo z landing page (jasna linia) na ciemnym kwadracie, w siatce 64×64.
// Użycie: node tools/icons.mjs <katalog>  → favicon.svg, icon-192.png, icon-512.png, apple-touch-icon.png
import { mkdirSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { pathToFileURL } from 'node:url';
import { crc32, deflateSync, constants } from 'node:zlib';
import { MARK_PATH } from '../src/mark.js';

export const BG = '#1b2227';
export const FG = '#eceff1';
const STROKE = 5.2;     // grubość linii w jednostkach ścieżki; grubsza niż na stronie, żeby była czytelna w 16 px
const CONTENT = 48;     // tyle z 64 jednostek zajmuje wyższy bok postaci razem z linią
const CORNER = 12;      // zaokrąglenie kwadratu w favicon.svg (PNG zostają kwadratowe: system sam je przycina)
const CURVE_STEPS = 16; // odcinki na jedną krzywą Béziera przy rysowaniu PNG

/** Ścieżka SVG (tylko M, L, C, współrzędne bezwzględne) jako łamane. */
export function polylines(d) {
  const tokens = d.match(/[MLC]|-?(?:\d+\.?\d*|\.\d+)/g);
  const lines = [];
  let line = null;
  let cmd = '';
  let at = 0;
  const num = () => Number(tokens[at++]);
  while (at < tokens.length) {
    if (/[MLC]/.test(tokens[at])) cmd = tokens[at++];
    if (cmd === 'M') {
      line = [[num(), num()]];
      lines.push(line);
      cmd = 'L';  // kolejne pary po M to odcinki
    } else if (cmd === 'L') {
      line.push([num(), num()]);
    } else if (cmd === 'C') {
      const p0 = line[line.length - 1];
      const c1 = [num(), num()];
      const c2 = [num(), num()];
      const p3 = [num(), num()];
      for (let i = 1; i <= CURVE_STEPS; i++) {
        const t = i / CURVE_STEPS;
        const u = 1 - t;
        const k = [u * u * u, 3 * u * u * t, 3 * u * t * t, t * t * t];
        line.push([0, 1].map((j) => k[0] * p0[j] + k[1] * c1[j] + k[2] * c2[j] + k[3] * p3[j]));
      }
    } else {
      throw new Error(`Nieobsługiwane polecenie ścieżki: ${tokens[at]}`);
    }
  }
  return lines;
}

/** Skala i przesunięcie, które stawiają postać na środku ikony: punkt ikony = punkt ścieżki · scale + [tx, ty]. */
export function markLayout(d = MARK_PATH) {
  const pts = polylines(d).flat();
  const xs = pts.map((p) => p[0]);
  const ys = pts.map((p) => p[1]);
  const [x0, x1, y0, y1] = [Math.min(...xs), Math.max(...xs), Math.min(...ys), Math.max(...ys)];
  const scale = CONTENT / (Math.max(x1 - x0, y1 - y0) + STROKE);
  return { scale, tx: 32 - ((x0 + x1) / 2) * scale, ty: 32 - ((y0 + y1) / 2) * scale, stroke: STROKE * scale };
}

const r3 = (n) => Math.round(n * 1000) / 1000;

export function iconSvg() {
  const { scale, tx, ty } = markLayout();
  const m = [scale, 0, 0, scale, tx, ty].map(r3).join(' ');
  return (
    `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64">` +
    `<rect width="64" height="64" rx="${CORNER}" fill="${BG}"/>` +
    `<path d="${MARK_PATH}" transform="matrix(${m})" fill="none" stroke="${FG}" stroke-width="${STROKE}" ` +
    `stroke-linecap="round" stroke-linejoin="round"/></svg>\n`
  );
}

function rgb(hex) {
  return [1, 3, 5].map((i) => parseInt(hex.slice(i, i + 2), 16));
}

function chunk(type, data) {
  const head = Buffer.alloc(8);
  head.writeUInt32BE(data.length, 0);
  head.write(type, 4, 'latin1');
  const crc = Buffer.alloc(4);
  crc.writeUInt32BE(crc32(Buffer.concat([head.subarray(4), data])) >>> 0, 0);
  return Buffer.concat([head, data, crc]);
}

// Odległość punktu od odcinka; najmniejsza po wszystkich odcinkach daje zaokrąglone końce i łączenia, jak w SVG.
function segDistance(px, py, s) {
  const t = s.len2 ? Math.max(0, Math.min(1, ((px - s.ax) * s.dx + (py - s.ay) * s.dy) / s.len2)) : 0;
  return Math.hypot(px - s.ax - t * s.dx, py - s.ay - t * s.dy);
}

// PNG RGB 8 bit bez przeplotu. Krycie piksela z odległości jego środka od linii: wygładzone krawędzie.
export function iconPng(size) {
  const { scale, tx, ty, stroke } = markLayout();
  const segs = [];
  for (const line of polylines(MARK_PATH)) {
    const pts = line.map(([x, y]) => [x * scale + tx, y * scale + ty]);
    for (let i = 1; i < pts.length; i++) {
      const [ax, ay] = pts[i - 1];
      const dx = pts[i][0] - ax;
      const dy = pts[i][1] - ay;
      segs.push({ ax, ay, dx, dy, len2: dx * dx + dy * dy });
    }
  }
  const unit = 64 / size;  // bok piksela w jednostkach siatki
  const half = stroke / 2;
  const bg = rgb(BG);
  const fg = rgb(FG);
  const stride = size * 3 + 1;
  const raw = Buffer.alloc(size * stride);  // bajt filtra 0 na początku każdego wiersza
  for (let py = 0; py < size; py++) {
    const gy = (py + 0.5) * unit;
    for (let px = 0; px < size; px++) {
      const gx = (px + 0.5) * unit;
      let d = Infinity;
      for (const s of segs) d = Math.min(d, segDistance(gx, gy, s));
      const a = Math.max(0, Math.min(1, (half - d) / unit + 0.5));
      raw.set(bg.map((b, i) => Math.round(b + (fg[i] - b) * a)), py * stride + 1 + px * 3);
    }
  }
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(size, 0);
  ihdr.writeUInt32BE(size, 4);
  ihdr[8] = 8;  // bitów na kanał
  ihdr[9] = 2;  // RGB
  return Buffer.concat([
    Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]),
    chunk('IHDR', ihdr),
    chunk('IDAT', deflateSync(raw, { level: constants.Z_BEST_COMPRESSION })),
    chunk('IEND', Buffer.alloc(0)),
  ]);
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const dir = process.argv[2];
  if (!dir) {
    console.error('Użycie: node tools/icons.mjs <katalog>');
    process.exit(2);
  }
  mkdirSync(dir, { recursive: true });
  const files = {
    'favicon.svg': Buffer.from(iconSvg()),
    'icon-192.png': iconPng(192),
    'icon-512.png': iconPng(512),
    'apple-touch-icon.png': iconPng(180),
  };
  for (const [name, data] of Object.entries(files)) writeFileSync(join(dir, name), data);
  console.log(Object.entries(files).map(([n, d]) => `${n} ${d.length} B`).join(', '));
}
