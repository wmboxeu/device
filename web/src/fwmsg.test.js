import { readFileSync } from 'node:fs';
import { describe, expect, test } from 'vitest';
import { setLocale, t } from './i18n.js';
import { fwText } from './fwmsg.js';

const load = (code) => JSON.parse(readFileSync(new URL(`./locales/${code}.json`, import.meta.url), 'utf8'));

describe('fwText', () => {
  test('po polsku komunikaty zostają bez zmian', () => {
    for (const m of ['Nie ma takiego licznika.', 'Osiągnięto limit liczników (3).', 'Nazwa „x” jest już użyta: Prąd · Moc.', 'odmowa połączenia'])
      expect(fwText(m)).toBe(m);
  });

  test('w innym języku tłumaczy, podstawiając pola; nieznany tekst przechodzi bez zmian', async () => {
    const real = globalThis.fetch;
    globalThis.fetch = async (url) => ({ ok: true, json: async () => load(String(url).slice(6, 8)) });
    try {
      await setLocale('en', { persist: false });
      expect(fwText('Nie ma takiego licznika.')).toBe('No such meter.');
      expect(fwText('Osiągnięto limit liczników (3).')).toBe('The meter limit has been reached (3).');
      expect(fwText('Nazwa „Moc” jest już użyta: Prąd · Moc pobierana.')).toBe('The name “Moc” is already used: Prąd · Moc pobierana.');
      expect(fwText('Zły identyfikator encji: abc. Wpisz np. sensor.prad_energia.')).toContain('abc');
      expect(fwText('Wpisz nazwę strumienia.')).toBe(t('blynk.nameEnter'));
      expect(fwText('odmowa połączenia')).toBe('connection refused');
      expect(fwText('Coś nowego z firmware.')).toBe('Coś nowego z firmware.');
    } finally {
      await setLocale('pl', { persist: false });
      globalThis.fetch = real;
    }
  });
});

describe('komunikaty ntfy z firmware', () => {
  test('mają tłumaczenia i podstawiają kod HTTP', async () => {
    const real = globalThis.fetch;
    globalThis.fetch = async (url) => ({ ok: true, json: async () => load(String(url).slice(6, 8)) });
    try {
      await setLocale('en', { persist: false });
      expect(fwText('Podaj temat ntfy.')).toBe('Enter the ntfy topic.');
      expect(fwText('serwer odrzucił wiadomość (400)')).toBe('the server rejected the message (400)');
      expect(fwText('błąd serwera (503)')).toBe('server error (503)');
      expect(fwText('Za dużo reguł (najwyżej 24).')).toBe('Too many rules (at most 24).');
    } finally {
      await setLocale('pl', { persist: false });
      globalThis.fetch = real;
    }
  });
});

test('zmiana serwera ntfy bez hasła: komunikat ma tłumaczenie', async () => {
  const real = globalThis.fetch;
  globalThis.fetch = async (url) => ({ ok: true, json: async () => load(String(url).slice(6, 8)) });
  try {
    await setLocale('de', { persist: false });
    expect(fwText('Po zmianie serwera wpisz ponownie hasło lub token.')).toBe('Nach dem Serverwechsel gib das Passwort oder Token erneut ein.');
  } finally {
    await setLocale('pl', { persist: false });
    globalThis.fetch = real;
  }
});

test('zmiana brokera HA i serwera Blynka bez hasła: komunikaty mają tłumaczenie', async () => {
  const real = globalThis.fetch;
  globalThis.fetch = async (url) => ({ ok: true, json: async () => load(String(url).slice(6, 8)) });
  try {
    await setLocale('en', { persist: false });
    expect(fwText('Po zmianie brokera wpisz ponownie hasło.')).toBe('After changing the broker, enter the password again.');
    expect(fwText('Po zmianie serwera Blynka wpisz ponownie token.')).toBe('After changing the Blynk server, enter the token again.');
  } finally {
    await setLocale('pl', { persist: false });
    globalThis.fetch = real;
  }
});
