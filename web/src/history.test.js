import { describe, expect, test } from 'vitest';
import { chartData, csvUrl, gapText, historyNotice, periodX, tableRows } from './history.js';
import { h } from './history.fixture.js';


describe('periodX', () => {
  test('dzień i miesiąc jako sekundy UTC', () => {
    expect(periodX('2026-12-15')).toBe(1797292800);
    expect(periodX('2026-11')).toBe(1793491200);
  });
});

describe('chartData', () => {
  test('składa strefy', () => {
    const c = chartData(h);
    expect(c.bottom[3]).toBe(15);
    expect(c.top[3]).toBe(30);
    expect(c.top[0]).toBe(null);
    expect(c.x).toHaveLength(5);
  });
  test('bez stref', () => {
    const c = chartData({ ...h, tariffs: false });
    expect(c.bottom).toBe(null);
    expect(c.top[3]).toBe(30);
  });
});

describe('tableRows', () => {
  test('dziś, przerwa, brak odczytu, wymiana', () => {
    const r = tableRows(h, false);
    expect(r[0].label).toBe('dziś (do teraz)');
    expect(r[1].label).toBe('2026-12-16');
    expect(r[1].note).toBe('wymiana licznika?'); // 120 < 130
    expect(r[2].note).toBe('za 3 dni'); // 13, 14, 15
    expect(r[3].note).toBe('brak odczytu');
    expect(tableRows({ ...h, current: null }, false)[0].label).toBe('2026-12-16');
    expect(
      tableRows(
        { ...h, period: 'months', dates: ['2026-11'], state: [[1], [null], [null]], use: [[null], [null], [null]], since: [null] },
        true,
      )[0].label,
    ).toBe('ten miesiąc (do teraz)');
  });
});

describe('gapText', () => {
  test('dni i miesiące', () => {
    expect(gapText('2026-12-13', '2026-12-15', false)).toBe('za 3 dni');
    expect(gapText('2026-10', '2026-11', true)).toBe('za 2 mies.');
  });
});

describe('csvUrl', () => {
  test('adres pliku', () => {
    expect(csvUrl('20202020', 'days')).toBe('/api/history.csv?id=20202020&period=days');
  });
});

describe('historyNotice', () => {
  test('notice_texts', () => {
    expect(historyNotice({ meters: [], timeValid: true, history: null, months: false })).toBe(
      'Dodaj licznik w zakładce Liczniki. Jego historia pojawi się tutaj.',
    );
    expect(historyNotice({ meters: [{}], timeValid: false, history: null, months: false })).toBe(
      'Historia zacznie się, gdy wmbox dostanie czas z internetu.',
    );
    expect(historyNotice({ meters: [{}], timeValid: true, history: { ...h, dates: [] }, months: false })).toBe(
      'Pierwszy dzień zapisze się o północy.',
    );
    expect(historyNotice({ meters: [{}], timeValid: true, history: { ...h, dates: [] }, months: true })).toBe(
      'Pierwszy miesiąc zapisze się po jego zakończeniu.',
    );
    expect(historyNotice({ meters: [{}], timeValid: true, history: h, months: false })).toBe('');
  });
});
