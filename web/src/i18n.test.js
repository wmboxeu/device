import { readFileSync, readdirSync } from 'node:fs';
import { describe, expect, test } from 'vitest';
import { LANGUAGES, getLocale, setLocale, t } from './i18n.js';

const dir = new URL('./locales/', import.meta.url);
const load = (code) => JSON.parse(readFileSync(new URL(`${code}.json`, dir), 'utf8'));
const pl = load('pl');
const PLURAL = /\.(one|two|few|many|other|zero)$/;
const placeholders = (s) => [...s.matchAll(/\{(\w+)\}/g)].map((m) => m[1]).sort().join(',');

describe('paczki językowe', () => {
  test('każdy język z listy ma plik i odwrotnie', () => {
    const files = readdirSync(dir).map((f) => f.replace('.json', '')).sort();
    expect(files).toEqual(LANGUAGES.map(([c]) => c).sort());
  });

  const codes = LANGUAGES.map(([c]) => c).filter((c) => c !== 'pl');
  const baseKeys = Object.keys(pl).filter((k) => !PLURAL.test(k));

  test.each(codes)('%s: komplet kluczy, te same {pola}, bez pustych wartości', (code) => {
    const pack = load(code);
    expect(baseKeys.filter((k) => !(k in pack))).toEqual([]);
    for (const [k, v] of Object.entries(pack)) {
      const base = k.replace(PLURAL, '');
      expect(pl[k] ?? pl[base], `nieznany klucz ${code}:${k}`).toBeDefined();
      expect(typeof v === 'string' && v.trim() !== '', `${code}:${k} puste`).toBe(true);
      // formy liczby mnogiej mogą pomijać {n} (np. „1 dzień”), pozostałe teksty muszą mieć wszystkie pola polskiego
      if (!PLURAL.test(k)) expect(placeholders(v), `${code}:${k}`).toBe(placeholders(pl[k]));
    }
  });
});

describe('t()', () => {
  test('podstawia pola i wybiera formę liczby mnogiej', async () => {
    expect(getLocale()).toBe('pl');
    expect(t('age.min', { n: 5 })).toBe('5 min temu');
    expect(t('age.days', { n: 1 })).toBe('1 dzień temu');
    expect(t('age.days', { n: 3 })).toBe('3 dni temu');
    expect(t('age.days', { n: 12 })).toBe('12 dni temu');
  });

  test('brak klucza zwraca klucz', () => {
    expect(t('nie.ma.takiego')).toBe('nie.ma.takiego');
  });

  test('przełączenie na język z paczki i powrót', async () => {
    const real = globalThis.fetch;
    globalThis.fetch = async (url) => ({ ok: true, json: async () => load(String(url).slice(6, 8)) });
    try {
      await setLocale('de', { persist: false });
      expect(t('tab.history')).toBe(load('de')['tab.history']);
      await setLocale('pl', { persist: false });
      expect(t('tab.history')).toBe('Historia');
    } finally {
      globalThis.fetch = real;
    }
  });

  test('błąd pobrania zostawia dotychczasowy język', async () => {
    const real = globalThis.fetch;
    globalThis.fetch = async () => ({ ok: false, status: 404 });
    try {
      await setLocale('fr', { persist: false });
      expect(getLocale()).toBe('pl');
    } finally {
      globalThis.fetch = real;
    }
  });
});
