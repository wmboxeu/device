import { describe, expect, test } from 'vitest';
import { ageText, amountText, importText, mediaInfo, registerDigits, statusText, unitText, uptimeText } from './format.js';

describe('ageText', () => {
  test('brak telegramu i progi czasu', () => {
    expect(ageText(null)).toBe('jeszcze nic nie odebrano');
    expect(ageText(5)).toBe('przed chwilą');
    expect(ageText(59)).toBe('przed chwilą');
    expect(ageText(60)).toBe('1 min temu');
    expect(ageText(3599)).toBe('59 min temu');
    expect(ageText(7200)).toBe('2 h temu');
    expect(ageText(3 * 86400 + 5)).toBe('3 dni temu');
    expect(ageText(86400)).toBe('1 dzień temu');
  });
});

describe('uptimeText', () => {
  test('dni, godziny, minuty', () => {
    expect(uptimeText(42)).toBe('0 min');
    expect(uptimeText(3 * 3600 + 15 * 60)).toBe('3 h 15 min');
    expect(uptimeText(2 * 86400 + 3600)).toBe('2 d 1 h');
  });
});

describe('mediaInfo', () => {
  test('rodzaj i kolor jak dioda LED', () => {
    expect(mediaInfo('electricity')).toEqual({ label: 'prąd', tone: 'el' });
    expect(mediaInfo('water')).toEqual({ label: 'woda', tone: 'water' });
    expect(mediaInfo('warm water')).toEqual({ label: 'ciepła woda', tone: 'water' });
    expect(mediaInfo('heat')).toEqual({ label: 'ciepło', tone: 'heat' });
    expect(mediaInfo('gas')).toEqual({ label: 'gaz', tone: 'other' });
    expect(mediaInfo('')).toEqual({ label: 'nieznany', tone: 'other' });
    expect(mediaInfo('radio converter')).toEqual({ label: 'radio converter', tone: 'other' });
  });
});

describe('unitText', () => {
  test('jednostki z wmbusmeters', () => {
    expect(unitText('kwh')).toBe('kWh');
    expect(unitText('m3')).toBe('m³');
    expect(unitText('gj')).toBe('GJ');
    expect(unitText('l')).toBe('L');
    expect(unitText('hca')).toBe('');
    expect(unitText('xyz')).toBe('xyz');
  });
});

describe('registerDigits', () => {
  test('woda: 3 miejsca po przecinku (litry), zera wiodące do 5 cyfr', () => {
    expect(registerDigits(123.4567, 'm3')).toEqual({ lead: '00', int: '123', frac: '457' });
  });
  test('prąd: 2 miejsca po przecinku', () => {
    expect(registerDigits(15694.05, 'kwh')).toEqual({ lead: '', int: '15694', frac: '05' });
  });
  test('podzielnik bez części ułamkowej, duże liczby bez zer wiodących', () => {
    expect(registerDigits(812, 'hca')).toEqual({ lead: '00', int: '812', frac: '' });
    expect(registerDigits(1234567.5, 'kwh')).toEqual({ lead: '', int: '1234567', frac: '50' });
  });
  test('zero i zaokrąglenie przenoszące do części całkowitej', () => {
    expect(registerDigits(0, 'm3')).toEqual({ lead: '0000', int: '0', frac: '000' });
    expect(registerDigits(9.9996, 'm3')).toEqual({ lead: '000', int: '10', frac: '000' });
  });
});

describe('statusText', () => {
  test('komunikaty statusów', () => {
    expect(statusText('waiting')).toBe('czeka na telegram');
    expect(statusText('ok')).toBe('odbiera odczyty');
    expect(statusText('decrypt_error')).toBe('zły klucz AES');
    expect(statusText('unknown_driver')).toBe('nie rozpoznano – wybierz sterownik w Zaawansowanych');
    expect(statusText('no_driver')).toBe('brak sterownika');
    expect(statusText('no_memory')).toBe('za mało pamięci – usuń nieużywany licznik');
  });
});

describe('amountText', () => {
  test('miejsca po przecinku jak liczydło, przecinek dziesiętny', () => {
    expect(amountText(1.0702, 'kwh')).toBe('1,07');
    expect(amountText(0.37, 'm3')).toBe('0,370');
    expect(amountText(null, 'kwh')).toBe('–');
  });
});

describe('importText', () => {
  test('stan przeniesienia starej historii', () => {
    expect(importText({ energy: 'done', energy_days: 312, water: 'done', water_days: 298 })).toBe(
      'Przeniesiono historię: prąd 312 dni, woda 298 dni.',
    );
    expect(importText({ energy: 'done', energy_days: 312, water: 'waiting' })).toBe(
      'Przeniesiono historię: prąd 312 dni. Czeka na licznik wody.',
    );
    expect(importText({ energy: 'waiting', water: 'none' })).toBe('Stara historia czeka na licznik prądu.');
    expect(importText({ energy: 'waiting', water: 'waiting' })).toBe(
      'Stara historia czeka na licznik prądu i licznik wody.',
    );
    expect(importText({ energy: 'none', water: 'none' })).toBe('');
  });
});
