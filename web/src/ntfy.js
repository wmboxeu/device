// Powiadomienia ntfy w zakładce Integracje: czyste funkcje (testowane bez przeglądarki).
import { formatNumber, getLocale, t } from './i18n.js';
import { fwText } from './fwmsg.js';
import { ageText, unitText } from './format.js';

/** Klucze tekstów powiadomień w firmware (ntfy_texts.cpp); panel wysyła je w swoim języku przy zapisie ustawień. */
export const MSG_KEYS = [
  't_silent', 't_usage', 't_flow', 't_alarm', 't_value', 't_summary', 't_update', 't_boot', 't_test', 't_ok',
  'silent', 'silent_ok', 'usage_hour', 'usage_day', 'usage_month', 'flow', 'flow_ok', 'alarm', 'alarm_ok',
  'value_low', 'value_high', 'value_ok', 'summary_line', 'summary_none', 'update', 'boot',
  'boot_power', 'boot_brownout', 'boot_crash', 'boot_restart', 'boot_other', 'test',
];

export const RULE_KINDS = ['silent', 'usage', 'flow', 'alarm', 'value', 'summary', 'update', 'boot'];
/** Licznik w regule: wymagany, opcjonalny ("" = wszystkie) albo bez licznika (reguły urządzenia). */
export const KIND_METER = {
  silent: 'optional', usage: 'required', flow: 'required', alarm: 'optional', value: 'required', summary: 'optional',
  update: 'none', boot: 'none',
};
/** Reguły z powiadomieniem o powrocie do normy. */
export const KIND_RECOVERY = new Set(['silent', 'flow', 'alarm', 'value']);
export const PERIODS = ['hour', 'day', 'month'];
const MAX_RULES = 24;

/** Separator dziesiętny języka panelu (firmware zna tylko przecinek i kropkę). */
export function decimalSeparator(locale = getLocale()) {
  try {
    const part = new Intl.NumberFormat(locale).formatToParts(1.5).find((p) => p.type === 'decimal');
    return part && part.value === ',' ? ',' : '.';
  } catch {
    return '.';
  }
}

/** Teksty powiadomień w języku panelu do zapisania w urządzeniu. */
export function notificationTexts() {
  return {
    lang: getLocale(),
    decimal: decimalSeparator(),
    texts: Object.fromEntries(MSG_KEYS.map((k) => [k, t(`ntfy.msg.${k}`)])),
  };
}

export const timeText = (minutes) =>
  `${String(Math.floor(minutes / 60)).padStart(2, '0')}:${String(minutes % 60).padStart(2, '0')}`;

/** "7:30" → 450; zły zapis → -1 (firmware odpowie komunikatem o godzinach). */
export function parseTime(s) {
  const m = /^(\d{1,2}):(\d{2})$/.exec(String(s).trim());
  if (!m) return -1;
  const h = Number(m[1]);
  const min = Number(m[2]);
  return h < 24 && min < 60 ? h * 60 + min : -1;
}

/** Stan wysyłki do pokazania przy nagłówku i na kafelku. */
export function ntfyStatusText(n) {
  if (!n.enabled || n.status === 'off') return t('integ.status.off');
  if (n.status === 'error') return t('integ.error', { error: fwText(n.error) });
  if (n.status === 'connecting') return t('ntfy.status.pending', { n: n.queued });
  if (n.last_sent_age_s !== null && n.last_sent_age_s !== undefined) return t('ntfy.status.sent', { age: ageText(n.last_sent_age_s) });
  return t('ntfy.status.ready');
}

/** Wartości formularza ustawień: zmiany użytkownika (edits), a gdzie ich nie ma – stan z urządzenia. Hasło nie przychodzi. */
export function ntfyFormView(n, edits) {
  return {
    enabled: edits.enabled ?? n.enabled,
    server: edits.server ?? n.server,
    topic: edits.topic ?? n.topic,
    user: edits.user ?? n.user,
    password: edits.password ?? '',
    quiet: edits.quiet ?? n.quiet,
    quietFrom: edits.quietFrom ?? timeText(n.quiet_from),
    quietTo: edits.quietTo ?? timeText(n.quiet_to),
  };
}

/** Treść POST /api/integrations/ntfy. Hasło: wpisane = nowe, "" = usuń (passwordCleared), brak klucza = bez zmian. */
export function ntfySavePayload(form, passwordCleared, texts = notificationTexts()) {
  const out = {
    enabled: !!form.enabled,
    server: form.server.trim(),
    topic: form.topic.trim(),
    user: form.user.trim(),
    quiet: !!form.quiet,
    quiet_from: parseTime(form.quietFrom),
    quiet_to: parseTime(form.quietTo),
    ...texts,
  };
  if (form.password) out.password = form.password;
  else if (passwordCleared) out.password = '';
  return out;
}

const TOPIC_CHARS = 'abcdefghijklmnopqrstuvwxyz0123456789';

/** Temat trudny do odgadnięcia: na ntfy.sh temat działa jak hasło. */
export function randomTopic(rand) {
  let s = '';
  if (!rand && typeof crypto !== 'undefined' && crypto.getRandomValues) {
    const bytes = crypto.getRandomValues(new Uint8Array(12));
    for (const b of bytes) s += TOPIC_CHARS[b % TOPIC_CHARS.length];
  } else {
    const r = rand || Math.random;
    for (let i = 0; i < 12; i++) s += TOPIC_CHARS[Math.floor(r() * TOPIC_CHARS.length) % TOPIC_CHARS.length];
  }
  return `wmbox-${s}`;
}

/** "0,5" i "0.5" → 0.5; puste → null; inne → NaN. */
export function parseNumber(s) {
  const v = String(s ?? '').trim().replace(',', '.');
  if (v === '') return null;
  return /^-?\d+(\.\d+)?$/.test(v) ? Number(v) : NaN;
}

const numText = (v) => (v === null || v === undefined || Number.isNaN(v) ? '' : formatNumber(v, { maximumFractionDigits: 6, useGrouping: false }));

const isWater = (m) => String(m.media || '').toLowerCase().includes('water');
const isGas = (m) => String(m.media || '').toLowerCase() === 'gas';

/** Nowa reguła z rozsądnymi wartościami; wyciek domyślnie dla pierwszego wodomierza (albo gazomierza). */
export function newRule(kind, meters) {
  const list = meters ?? [];
  const leak = list.find(isWater) ?? list.find(isGas) ?? list[0];
  const r = { uid: 0, kind, enabled: true, meter: '', field: '', label: '', period: 'day', low: null, high: null,
    hours: 0, priority: 3, recovery: KIND_RECOVERY.has(kind) };
  if (KIND_METER[kind] === 'required') r.meter = (kind === 'flow' ? leak : list[0])?.id ?? '';
  if (kind === 'silent') r.hours = 12;
  if (kind === 'flow') Object.assign(r, { hours: 24, priority: 5 });
  if (kind === 'alarm' || kind === 'usage') r.priority = 4;
  if (kind === 'summary') Object.assign(r, { hours: 7, priority: 2 });
  return r;
}

/** Reguła → wartości pól formularza (napisy). */
export function ruleForm(r) {
  return { ...r, low: numText(r.low), high: numText(r.high), hours: String(r.hours), priority: String(r.priority) };
}

/** Formularz → reguła albo { error } przy złej liczbie (resztę sprawdza firmware). */
export function formRule(f) {
  const low = parseNumber(f.low);
  const high = parseNumber(f.high);
  if (Number.isNaN(low) || Number.isNaN(high)) return { error: t('ntfy.badNumber') };
  const hours = /^\d{1,5}$/.test(String(f.hours).trim()) ? Number(String(f.hours).trim()) : 0;
  return {
    rule: {
      uid: f.uid ?? 0, kind: f.kind, enabled: !!f.enabled, meter: f.meter ?? '', field: f.field ?? '', label: (f.label ?? '').trim(),
      period: f.period ?? 'day', low, high, hours, priority: Number(f.priority) || 3, recovery: !!f.recovery,
    },
  };
}

export function meterName(id, meters) {
  if (!id) return t('ntfy.allMeters');
  const m = (meters ?? []).find((x) => x.id === id);
  return m?.name || id;
}

/** Jednostka pola głównego licznika (po pierwszym telegramie). */
export function meterUnit(id, meters) {
  const m = (meters ?? []).find((x) => x.id === id);
  return unitText(m?.main?.unit ?? '');
}

/** Jednozdaniowy opis reguły na liście. */
export function ruleSummary(r, meters) {
  const meter = meterName(r.meter, meters);
  switch (r.kind) {
    case 'silent':
      return t('ntfy.sum.silent', { meter, hours: r.hours });
    case 'usage': {
      const unit = meterUnit(r.meter, meters);
      const limit = `${numText(r.high)}${unit ? ` ${unit}` : ''}`;
      return t('ntfy.sum.usage', { meter, period: t(`ntfy.period.${r.period}`), limit });
    }
    case 'flow':
      return t('ntfy.sum.flow', { meter, hours: r.hours });
    case 'alarm':
      return t('ntfy.sum.alarm', { meter });
    case 'value': {
      const low = r.low !== null && r.low !== undefined;
      const high = r.high !== null && r.high !== undefined;
      const range = low && high ? t('ntfy.sum.range', { low: numText(r.low), high: numText(r.high) })
        : low ? t('ntfy.sum.low', { low: numText(r.low) }) : t('ntfy.sum.high', { high: numText(r.high) });
      return t('ntfy.sum.value', { meter, field: r.label || r.field, range });
    }
    case 'summary':
      return t('ntfy.sum.summary', { meter, time: timeText(r.hours * 60) });
    case 'update':
      return t('ntfy.sum.update');
    case 'boot':
      return t('ntfy.sum.boot');
    default:
      return r.kind;
  }
}

/** Treść POST /api/integrations/ntfy/rules: cała lista. */
export function rulesPayload(rules) {
  return {
    rules: rules.map((r) => ({
      uid: r.uid ?? 0, kind: r.kind, enabled: !!r.enabled, meter: r.meter ?? '', field: r.field ?? '', label: r.label ?? '',
      period: r.period ?? 'day', low: r.low ?? null, high: r.high ?? null, hours: r.hours ?? 0, priority: r.priority ?? 3,
      recovery: !!r.recovery,
    })),
  };
}

/** Gotowe reguły, których jeszcze nie ma: cisza i alarmy wszystkich liczników, wyciek dla wody, restart (zanik prądu). */
export function suggestions(rules, meters) {
  const has = (kind, meter) => rules.some((r) => r.kind === kind && (meter === undefined || r.meter === meter));
  const out = [];
  const add = (rule) => out.push({ rule, label: ruleSummary(rule, meters) });
  if (!has('silent', '')) add(newRule('silent', meters));
  if (!has('alarm', '')) add(newRule('alarm', meters));
  for (const m of (meters ?? []).filter(isWater)) {
    if (!has('flow', m.id)) add({ ...newRule('flow', meters), meter: m.id });
  }
  if (!has('boot')) add(newRule('boot', meters));
  return out.slice(0, Math.max(0, MAX_RULES - rules.length));
}
