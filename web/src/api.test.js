import { afterEach, describe, expect, test, vi } from 'vitest';
import { getJson, postJson } from './api.js';

function respond(status, body) {
  return vi.fn(async () => new Response(typeof body === 'string' ? body : JSON.stringify(body), { status }));
}

afterEach(() => vi.unstubAllGlobals());

describe('api', () => {
  test('getJson zwraca dane', async () => {
    const f = respond(200, { meters: [] });
    vi.stubGlobal('fetch', f);
    await expect(getJson('/api/meters')).resolves.toEqual({ meters: [] });
    expect(f.mock.calls[0][0]).toBe('/api/meters');
  });

  test('postJson wysyła JSON metodą POST', async () => {
    const f = respond(200, { ok: true });
    vi.stubGlobal('fetch', f);
    await expect(postJson('/api/meters', { id: '12345678' })).resolves.toEqual({ ok: true });
    const [, opts] = f.mock.calls[0];
    expect(opts.method).toBe('POST');
    expect(opts.headers['Content-Type']).toBe('application/json');
    expect(JSON.parse(opts.body)).toEqual({ id: '12345678' });
  });

  test('błąd z urządzenia: Error z treścią pola error', async () => {
    vi.stubGlobal('fetch', respond(400, { error: 'Licznik o tym ID jest już dodany.' }));
    await expect(postJson('/api/meters', {})).rejects.toThrow('Licznik o tym ID jest już dodany.');
  });

  test('błąd bez JSON: kod HTTP', async () => {
    vi.stubGlobal('fetch', respond(500, '<html>'));
    await expect(getJson('/api/status')).rejects.toThrow('Błąd urządzenia (HTTP 500).');
  });

  test('brak połączenia', async () => {
    vi.stubGlobal('fetch', vi.fn(async () => { throw new TypeError('Failed to fetch'); }));
    await expect(getJson('/api/status')).rejects.toThrow('Brak połączenia z urządzeniem.');
  });
});
