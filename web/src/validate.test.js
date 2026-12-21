// Te same przypadki co normalize_id_accepts_variants, normalize_id_rejects i normalize_key w tests/host/test_config.cpp.
import { describe, expect, test } from 'vitest';
import { normalizeId, normalizeKey } from './validate.js';

describe('normalizeId', () => {
  test('przyjmuje warianty zapisu', () => {
    expect(normalizeId('0x1234ABCD')).toBe('1234abcd');
    expect(normalizeId(' 20202020 ')).toBe('20202020');
    expect(normalizeId('1234 abcd')).toBe('1234abcd');
  });

  test('odrzuca złą długość i znaki', () => {
    expect(normalizeId('1234567')).toBeNull();
    expect(normalizeId('123456789')).toBeNull();
    expect(normalizeId('1234567g')).toBeNull();
    expect(normalizeId('')).toBeNull();
  });
});

describe('normalizeKey', () => {
  test('pusty klucz jest dozwolony', () => {
    expect(normalizeKey('')).toBe('');
  });

  test('usuwa spacje i myślniki, zamienia na wielkie litery', () => {
    expect(normalizeKey('00112233 44556677-8899aabb ccddeeff')).toBe('00112233445566778899AABBCCDDEEFF');
  });

  test('odrzuca 31 znaków i znaki spoza hex', () => {
    expect(normalizeKey('0011223344556677889AABBCCDDEEFF')).toBeNull();
    expect(normalizeKey('ZZ112233445566778899AABBCCDDEEFF')).toBeNull();
  });
});
