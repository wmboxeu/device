// Sekcja Blynk w zakładce Integracje: czyste funkcje (testowane bez przeglądarki).
import { t } from './i18n.js';
import { fwText } from './fwmsg.js';

const STATUS = { off: 'integ.status.off', connecting: 'integ.status.connecting', connected: 'blynk.status.connected' };
const MONTH_S = 2592000;  // 30 dni
const FREE_MSGS = 100000;  // plan Free Blynka: wiadomości miesięcznie
const STREAM_MAX = 64;     // bajty UTF-8, jak BL_STREAM_MAX w firmware

/** Stan połączenia z Blynkiem do pokazania przy nagłówku. */
export function blynkStatusText(b) {
  if (b.status === 'error') return t('integ.error', { error: fwText(b.error) });
  return STATUS[b.status] ? t(STATUS[b.status]) : b.status;
}

/**
 * Wartości formularza ustawień Blynka: zmiany użytkownika (edits), a gdzie ich nie ma – stan z urządzenia.
 * Token nigdy nie przychodzi z urządzenia, więc pole tokenu jest puste, dopóki użytkownik czegoś nie wpisze.
 */
export function blynkFormView(b, edits) {
  return {
    enabled: edits.enabled ?? b.enabled,
    token: edits.token ?? '',
    server: edits.server ?? b.server,
    interval: edits.interval ?? String(b.interval_s),
  };
}

/**
 * Treść POST /api/integrations/blynk. Token: wpisany = nowy (także po „usuń”), "" = usuń (tokenCleared), brak klucza = bez zmian.
 * Odstęp spoza cyfr idzie jako 0, żeby firmware odpowiedział czytelnym komunikatem o odstępie.
 */
export function blynkSavePayload(form, tokenCleared) {
  const interval = String(form.interval).trim();
  const out = {
    enabled: !!form.enabled,
    server: form.server.trim(),
    interval_s: /^\d{1,5}$/.test(interval) ? Number(interval) : 0,
  };
  const token = form.token.trim();
  if (token) out.token = token;
  else if (tokenCleared) out.token = '';
  return out;
}

/** Wiadomości miesięcznie: każda część wysyłki to jedna wiadomość co odstęp. */
export function msgsMonth(parts, intervalS) {
  if (!(intervalS > 0)) return 0;
  return Math.round((parts * MONTH_S) / intervalS);
}

/** "ok. 43 tys. wiadomości miesięcznie"; poniżej tysiąca dokładna liczba. */
export function msgsText(parts, intervalS) {
  const m = msgsMonth(parts, intervalS);
  return m >= 1000 ? t('blynk.msgsK', { n: Math.round(m / 1000) }) : t('blynk.msgs', { n: m });
}

export function overFree(parts, intervalS) {
  return msgsMonth(parts, intervalS) > FREE_MSGS;
}

/** Klucz do porównań nazw strumieni: bez spacji na brzegach i bez rozróżniania wielkości liter. */
export function streamKey(s) {
  return s.trim().toLocaleLowerCase('pl-PL');
}

const utf8Bytes = (s) => new TextEncoder().encode(s).length;

/** Te same zasady co w firmware (stream_error): 1–64 B UTF-8 po przycięciu, bez znaków sterujących. */
export function streamError(s) {
  const name = s.trim();
  if (name === '') return t('blynk.nameEnter');
  if (utf8Bytes(name) > STREAM_MAX) return t('blynk.nameLong');
  // eslint-disable-next-line no-control-regex
  if (/[\u0000-\u001f\u007f]/.test(name)) return t('blynk.nameChars');
  return '';
}

// obcięcie do max bajtów UTF-8 bez rozcinania znaku
function clipBytes(s, max) {
  let out = '';
  for (const ch of s) {
    if (utf8Bytes(out + ch) > max) break;
    out += ch;
  }
  return out.trimEnd();
}

/**
 * Podpowiedź nazwy strumienia (spec 6.2): etykieta pola; gdy zajęta – „<licznik> <etykieta>”; gdy i ta – dopisek „ 2”, „ 3”…
 * takenKeys: klucze (streamKey) nazw zajętych w urządzeniu. Podpowiedź mieści się w 64 B.
 */
export function suggestStream(label, meterName, takenKeys) {
  const free = (s) => !takenKeys.has(streamKey(s));
  const own = clipBytes(label, STREAM_MAX);
  if (free(own)) return own;
  const base = clipBytes(`${meterName} ${label}`, STREAM_MAX);
  if (free(base)) return base;
  for (let n = 2; ; n++) {
    const suffix = ` ${n}`;
    const s = clipBytes(base, STREAM_MAX - suffix.length) + suffix;
    if (free(s)) return s;
  }
}

/** Treść POST /api/integrations/blynk/fields: tylko zaznaczone pola, nazwy przycięte. */
export function streamsPayload(fields, streams) {
  return {
    fields: fields.filter((f) => f.selected).map((f) => ({ field: f.field, stream: (streams[f.field] ?? '').trim() })),
  };
}

/** Zapisane strumienie wszystkich liczników w kolejności wysyłki, z typem Blynka i proponowanym pinem. */
export function streamsList(meters) {
  const out = [];
  for (const m of meters) {
    for (const f of m.fields ?? []) {
      if (f.stream === null || f.stream === undefined) continue;
      out.push({ stream: f.stream, type: f.kind === 'text' ? 'String' : 'Double', unit: f.unit, pin: `V${out.length}` });
    }
  }
  return out;
}
