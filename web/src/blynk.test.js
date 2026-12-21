import { expect, test } from 'vitest';
import {
  blynkSavePayload,
  blynkStatusText,
  msgsMonth,
  msgsText,
  overFree,
  streamError,
  streamKey,
  streamsList,
  streamsPayload,
  suggestStream,
} from './blynk.js';

test('blynkStatusText', () => {
  expect(blynkStatusText({ status: 'off' })).toBe('wyłączone');
  expect(blynkStatusText({ status: 'connecting' })).toBe('łączenie…');
  expect(blynkStatusText({ status: 'connected' })).toBe('online w Blynku');
  expect(blynkStatusText({ status: 'error', error: 'nieprawidłowy token' })).toBe('błąd: nieprawidłowy token');
});

test('blynkSavePayload', () => {
  const form = { enabled: true, token: '', server: ' blynk.cloud ', interval: '60' };
  expect('token' in blynkSavePayload(form, false)).toBe(false);
  expect(blynkSavePayload(form, true).token).toBe('');
  expect(blynkSavePayload({ ...form, token: 'x' }, false).token).toBe('x');
  expect(blynkSavePayload(form, false)).toMatchObject({ interval_s: 60, server: 'blynk.cloud' });
});

test('msgs', () => {
  expect(msgsMonth(1, 60)).toBe(43200);
  expect(msgsText(1, 60)).toBe('ok. 43 tys. wiadomości miesięcznie');
  expect(overFree(3, 60)).toBe(true);
  expect(overFree(2, 60)).toBe(false);
});

test('suggestStream', () => {
  expect(suggestStream('Stan licznika', 'Woda', new Set())).toBe('Stan licznika');
  expect(suggestStream('Stan licznika', 'Woda', new Set(['stan licznika']))).toBe('Woda Stan licznika');
  expect(suggestStream('Stan licznika', 'Woda', new Set(['stan licznika', 'woda stan licznika']))).toBe('Woda Stan licznika 2');
});

test('streamError i streamKey', () => {
  expect(streamError('  ')).toBe('Wpisz nazwę strumienia.');
  expect(streamError('a'.repeat(65))).toBe('Nazwa strumienia może mieć najwyżej 64 bajty.');
  expect(streamError('Napięcie L1')).toBe('');
  expect(streamKey(' NAPIĘCIE l1 ')).toBe(streamKey('Napięcie L1'));
});

test('streamsPayload i streamsList', () => {
  expect(streamsPayload([{ field: 'a', selected: true }, { field: 'b', selected: false }], { a: ' A ' }))
    .toEqual({ fields: [{ field: 'a', stream: 'A' }] });
  const meters = [{ id: '1', name: 'Prąd', fields: [
    { field: 'e', kind: 'number', unit: 'kWh', stream: 'Energia pobrana' }, { field: 's', kind: 'text', unit: '', stream: 'Stan' },
    { field: 'x', kind: 'number', unit: 'V', stream: null }] }];
  expect(streamsList(meters)).toEqual([
    { stream: 'Energia pobrana', type: 'Double', unit: 'kWh', pin: 'V0' }, { stream: 'Stan', type: 'String', unit: '', pin: 'V1' }]);
});
