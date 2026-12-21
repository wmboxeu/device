import { t } from './i18n.js';
import { fwText } from './fwmsg.js';

// Zapytania do API urządzenia. Błąd -> Error z komunikatem do pokazania użytkownikowi.

async function request(path, options) {
  let res;
  try {
    res = await fetch(path, options);
  } catch {
    throw new Error(t('api.noConnection'));
  }
  let data = null;
  try {
    data = await res.json();
  } catch {
    // treść nie jest JSON-em (np. strona błędu serwera)
  }
  if (!res.ok) {
    throw new Error(data && typeof data.error === 'string' ? fwText(data.error) : t('api.deviceError', { status: res.status }));
  }
  return data;
}

export function getJson(path) {
  return request(path, { cache: 'no-store' });
}

export function postJson(path, body = {}) {
  return request(path, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify(body),
  });
}
