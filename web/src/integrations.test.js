import { expect, test } from 'vitest';
import {
  entityIdError,
  fieldValueText,
  fieldsPayload,
  haFormView,
  haSavePayload,
  haStatusText,
  meterDeleteText,
  selectionSummary,
} from './integrations.js';

test('haStatusText', () => {
  expect(haStatusText({ status: 'off' })).toBe('wyłączone');
  expect(haStatusText({ status: 'connecting' })).toBe('łączenie…');
  expect(haStatusText({ status: 'connected' })).toBe('połączono');
  expect(haStatusText({ status: 'error', error: 'złe hasło lub brak uprawnień' })).toBe('błąd: złe hasło lub brak uprawnień');
});

test('haSavePayload: hasło i port', () => {
  const form = { enabled: true, host: 'ha.local', port: '1883', user: 'mqtt', password: '', prefix: 'homeassistant' };
  expect('password' in haSavePayload(form, false)).toBe(false);
  expect(haSavePayload(form, true).password).toBe('');
  expect(haSavePayload({ ...form, password: 'x' }, false).password).toBe('x');
  expect(haSavePayload(form, false).port).toBe(1883);
});

test('selectionSummary', () => {
  expect(selectionSummary([{ selected: true }, { selected: false }])).toBe('1 z 2 pól');
  expect(selectionSummary([{ selected: true }])).toBe('1 z 1 pola');
  expect(selectionSummary([])).toBe('0 z 0 pól');
});

test('fieldValueText', () => {
  expect(fieldValueText({ kind: 'number', value: 15694.05, unit: 'kWh' })).toBe('15\u00a0694,05 kWh');
  expect(fieldValueText({ kind: 'number', value: 236, unit: 'V' })).toBe('236 V');
  expect(fieldValueText({ kind: 'text', value: 'OK', unit: '' })).toBe('OK');
  expect(fieldValueText({ kind: 'number', value: null, unit: 'kWh' })).toBe('–');
});

test('fieldsPayload', () => {
  expect(fieldsPayload([{ field: 'a', selected: true }, { field: 'b', selected: false }], { a: ' sensor.x ' })).toEqual({
    fields: [{ field: 'a', entity_id: 'sensor.x' }],
  });
});

test('entityIdError', () => {
  expect(entityIdError('')).toBe('');
  expect(entityIdError('sensor.prad_energia')).toBe('');
  expect(entityIdError('Sensor.X')).toBe('Wpisz identyfikator w postaci sensor.nazwa (małe litery, cyfry i _).');
});

test('meterDeleteText', () => {
  expect(meterDeleteText({ id: '20202020', name: 'Prąd' }, false)).toBe(
    'Usunąć licznik Prąd? Znikną jego ustawienia, odczyty i cała historia.',
  );
  expect(meterDeleteText({ id: '20202020', name: '' }, true)).toBe(
    'Usunąć licznik 20202020? Znikną jego ustawienia, odczyty i cała historia. Jego encje znikną z Home Assistant.',
  );
});

test('meterDeleteText: przy włączonym Blynku dopisek o strumieniach po dopisku HA', () => {
  expect(meterDeleteText({ id: '20202020', name: 'Prąd' }, true, true)).toBe(
    'Usunąć licznik Prąd? Znikną jego ustawienia, odczyty i cała historia. Jego encje znikną z Home Assistant. Jego strumienie w Blynku przestaną się aktualizować.',
  );
  expect(meterDeleteText({ id: '20202020', name: 'Prąd' }, false, true)).toBe(
    'Usunąć licznik Prąd? Znikną jego ustawienia, odczyty i cała historia. Jego strumienie w Blynku przestaną się aktualizować.',
  );
});

test('haSavePayload: wpisane nowe hasło wygrywa z „usuń”', () => {
  const form = { enabled: true, host: 'ha.local', port: '1883', user: 'mqtt', password: 'nowe', prefix: 'homeassistant' };
  expect(haSavePayload(form, true).password).toBe('nowe');
});

test('haFormView: stan z urządzenia, zmiany użytkownika mają pierwszeństwo', () => {
  const ha = { enabled: false, host: 'ha.local', port: 1883, user: 'mqtt', password_set: true, prefix: 'homeassistant' };
  expect(haFormView(ha, {})).toEqual({ enabled: false, host: 'ha.local', port: '1883', user: 'mqtt', password: '', prefix: 'homeassistant' });
  expect(haFormView(ha, { enabled: true, host: 'x', password: 'p' })).toEqual({
    enabled: true, host: 'x', port: '1883', user: 'mqtt', password: 'p', prefix: 'homeassistant',
  });
});
