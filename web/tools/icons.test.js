import { describe, expect, test } from 'vitest';
import { inflateSync } from 'node:zlib';
import { BG, FG, iconPng, iconSvg, markLayout, polylines } from './icons.mjs';
import { MARK_PATH } from '../src/mark.js';

const rgb = (hex) => [1, 3, 5].map((i) => parseInt(hex.slice(i, i + 2), 16));

// Punkt ścieżki logo → punkt siatki ikony.
function onIcon(x, y) {
  const { scale, tx, ty } = markLayout();
  return [x * scale + tx, y * scale + ty];
}

// Fragmenty PNG: [typ, dane] po sygnaturze.
function chunks(png) {
  const out = [];
  let at = 8;
  while (at < png.length) {
    const len = png.readUInt32BE(at);
    out.push([png.toString('latin1', at + 4, at + 8), png.subarray(at + 8, at + 8 + len)]);
    at += 12 + len;
  }
  return out;
}

function decode(png) {
  const list = chunks(png);
  const ihdr = list.find(([t]) => t === 'IHDR')[1];
  const idat = Buffer.concat(list.filter(([t]) => t === 'IDAT').map(([, d]) => d));
  return { width: ihdr.readUInt32BE(0), height: ihdr.readUInt32BE(4), ihdr, raw: inflateSync(idat) };
}

// Piksel w punkcie siatki 64×64 (środek komórki).
function pixel({ width, raw }, gx, gy) {
  const x = Math.floor(((gx + 0.5) * width) / 64);
  const y = Math.floor(((gy + 0.5) * width) / 64);
  const at = y * (width * 3 + 1) + 1 + x * 3;
  return [raw[at], raw[at + 1], raw[at + 2]];
}

describe('iconPng', () => {
  test('192 px: sygnatura, IHDR, dane bez przeplotu', () => {
    const png = iconPng(192);
    expect([...png.subarray(0, 8)]).toEqual([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]);
    const img = decode(png);
    expect(img.width).toBe(192);
    expect(img.height).toBe(192);
    expect([img.ihdr[8], img.ihdr[9], img.ihdr[12]]).toEqual([8, 2, 0]);
    expect(img.raw.length).toBe(192 * (192 * 3 + 1));
  });

  test('logo: jasna linia na ciemnym tle, w środku głowy pusto', () => {
    const img = decode(iconPng(192));
    expect(pixel(img, 0, 0)).toEqual(rgb(BG));
    // punkt na ścieżce (bark postaci) i punkt wewnątrz głowy, z dala od linii
    expect(pixel(img, ...onIcon(19, 31))).toEqual(rgb(FG));
    expect(pixel(img, ...onIcon(30, 20))).toEqual(rgb(BG));
  });

  test('krawędzie linii wygładzone: są odcienie pośrednie', () => {
    const { raw } = decode(iconPng(192));
    const [bg, fg] = [rgb(BG), rgb(FG)];
    let between = 0;
    for (let i = 1; i < raw.length; i += 3) if (raw[i] > bg[0] && raw[i] < fg[0]) between++;
    expect(between).toBeGreaterThan(100);
  });

  test('postać mieści się w ikonie z marginesem', () => {
    const img = decode(iconPng(64));
    const bg = rgb(BG);
    for (let g = 0; g < 64; g++) {
      for (const [x, y] of [[g, 0], [g, 2], [g, 61], [g, 63], [0, g], [2, g], [61, g], [63, g]]) {
        expect(pixel(img, x, y)).toEqual(bg);
      }
    }
  });

  test('180 px dla apple-touch-icon', () => {
    const img = decode(iconPng(180));
    expect(img.width).toBe(180);
    expect(img.height).toBe(180);
  });
});

describe('iconSvg', () => {
  test('siatka 64×64, ciemne tło i ścieżka logo w jasnym kolorze', () => {
    const svg = iconSvg();
    expect(svg).toContain('viewBox="0 0 64 64"');
    expect(svg).toContain(`fill="${BG}"`);
    expect(svg).toContain(`d="${MARK_PATH}"`);
    expect(svg).toContain(`stroke="${FG}"`);
  });
});

describe('polylines', () => {
  test('M, L i C ze współrzędnymi bezwzględnymi; krzywa kończy się w swoim punkcie końcowym', () => {
    const [line] = polylines('M0 0L10 0C10 5 5 10 0 10');
    expect(line[0]).toEqual([0, 0]);
    expect(line[1]).toEqual([10, 0]);
    expect(line[line.length - 1]).toEqual([0, 10]);
  });

  test('ścieżka logo daje jedną łamaną', () => {
    expect(polylines(MARK_PATH)).toHaveLength(1);
  });
});
