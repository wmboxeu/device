// Udawane API urządzenia do pracy nad panelem: node tools/mock-server.mjs (port 8787).
// Te same ścieżki i komunikaty błędów co components/wmbox/web_api.cpp. Dane w pamięci, zmyślone.
import { createServer } from 'node:http';
import { normalizeId, normalizeKey } from '../src/validate.js';

const PORT = 8787;
const MAX_METERS = 16;
const MAX_BODY = 8192;
const started = Date.now();
const elapsed = () => Math.floor((Date.now() - started) / 1000);

const DRIVERS = ['amiplus', 'apator08', 'apator162', 'aventieswm', 'elf', 'hydrus', 'iperl', 'itron', 'izar',
  'kamheat', 'multical21', 'multical403', 'qcaloric', 'sharky', 'supercom587', 'ultrimis'];

let panelPassword = '';
let updateState = 'up_to_date';
let autoUpdate = false;
let apPassword = '';
let wifiScanStart = 0;
let frames = 1207;

const meters = [
  {
    id: '20202020', name: 'Prąd', driver: 'auto', detected: 'amiplus', driver_in_use: 'amiplus', key_set: true,
    status: 'ok', media: 'electricity', main: { name: 'total_energy_consumption_kwh', value: 15694.05, unit: 'kwh' },
    rssi: -71, seen: -42, telegrams: 318, rejected: 2, hint: '', analyze_hex: '',
    fields: { media: 'electricity', meter: 'amiplus', name: 'Prąd', id: '20202020', total_energy_consumption_kwh: 15694.05,
      current_power_consumption_kw: 0.412, total_energy_production_kwh: 0, voltage_at_phase_1_v: 231 },
  },
  {
    id: '11223344', name: 'Woda zimna', driver: 'apator162', detected: '', driver_in_use: 'apator162', key_set: false,
    status: 'waiting', media: '', main: null, rssi: 0, seen: null, telegrams: 0, hint: '', analyze_hex: '', fields: null,
  },
  {
    id: '61070071', name: 'Woda ciepła', driver: 'auto', detected: 'aventieswm', driver_in_use: 'aventieswm', key_set: true,
    status: 'decrypt_error', media: 'warm water', main: null, rssi: -80, seen: -130, telegrams: 3, hint: '',
    analyze_hex: '', fields: null,
  },
  {
    id: '55667788', name: '', driver: 'auto', detected: '', driver_in_use: '', key_set: false, status: 'unknown_driver',
    media: 'electricity', main: null, rssi: -66, seen: -12, telegrams: 9, hint: 'ELG / electricity / v.66',
    analyze_hex: '4E4401065577665566027A2A0040052F2F0C0E', fields: null,
  },
];

const nearby = [
  { id: '20202020', mfct: 'ELG', media: 'electricity', version: 66, rssi: -71, seen: -42, count: 318, suggested: 'amiplus', encrypted: true },
  { id: '87654321', mfct: 'APA', media: 'water', version: 5, rssi: -84, seen: -20, count: 14, suggested: 'apator162', encrypted: false },
  { id: '13572468', mfct: 'TCH', media: 'heat cost allocation', version: 148, rssi: -91, seen: -300, count: 2, suggested: '', encrypted: true },
];

const age = (seen) => (seen === null ? null : elapsed() - seen);

// --- historia: stały wzór (40 dni z przerwą i wymianą licznika, 14 miesięcy), kształt jak history_json ---
const DAY_MS = 86400000;
const round3 = (v) => (v === null ? null : Math.round(v * 1000) / 1000);
const dayLabel = (ms) => new Date(ms).toISOString().slice(0, 10);
const monthLabel = (y, m) => `${y}-${String(m + 1).padStart(2, '0')}`;

// kind: 'el' (strefy T1/T2, kWh) albo 'water' (m3, bez stref)
function fakeHistory(id, months, kind) {
  const el = kind === 'el';
  const now = new Date();
  const labels = [];
  if (months) {
    for (let k = 14; k >= 1; k--) {
      const d = new Date(Date.UTC(now.getUTCFullYear(), now.getUTCMonth() - k, 1));
      labels.push(monthLabel(d.getUTCFullYear(), d.getUTCMonth()));
    }
  } else {
    const today = Date.UTC(now.getUTCFullYear(), now.getUTCMonth(), now.getUTCDate());
    for (let k = 40; k >= 1; k--) labels.push(dayLabel(today - k * DAY_MS));
  }
  const n = labels.length;
  const per = (i) => {
    const base = el ? (months ? 260 : 8.5) : months ? 9.5 : 0.31;
    return base * (1 + 0.35 * Math.sin(i * 0.9) + (months ? 0.25 * Math.cos(i * 0.52) : (i % 7 >= 5 ? 0.3 : 0)));
  };
  const gap = months ? [] : [n - 12, n - 11, n - 10];  // trzy dni bez odczytu
  const swap = months ? -1 : n - 6;                     // wymiana licznika: stan od zera
  const state = [[], [], []];
  const use = [[], [], []];
  const since = [];
  let total = el ? 15000 : 812.4;
  let prev = null;  // [razem, T1, T2] ostatniego odczytu
  let gapStart = null;
  for (let i = 0; i < n; i++) {
    if (i === swap) total = 0.5;
    total += per(i);
    const now3 = el ? [total, total * 0.62, total * 0.38] : [total, null, null];
    if (gap.includes(i)) {
      if (gapStart === null) gapStart = labels[i];
      state.forEach((s) => s.push(null));
      use.forEach((u) => u.push(null));
      since.push(null);
      continue;
    }
    const replaced = prev !== null && now3[0] < prev[0];
    now3.forEach((v, t) => {
      state[t].push(round3(v));
      use[t].push(prev === null || replaced || v === null ? null : round3(v - prev[t]));
    });
    since.push(gapStart && !replaced ? gapStart : null);
    gapStart = null;
    prev = now3;
  }
  const curUse = el ? [3.2, 2.1, 1.1] : [0.12, null, null];
  const current = {
    date: months ? monthLabel(now.getUTCFullYear(), now.getUTCMonth()) : dayLabel(Date.now()),
    state: prev.map((v, t) => (v === null ? null : round3(v + curUse[t]))),
    use: curUse,
    since: null,
  };
  return { id, unit: el ? 'kwh' : 'm3', tariffs: el, period: months ? 'months' : 'days', dates: labels, state, use, since, current };
}

function historyFor(id, months) {
  if (id === '20202020') return fakeHistory(id, months, 'el');
  if (id === '61070071') return fakeHistory(id, months, 'water');
  return { id, unit: '', tariffs: false, period: months ? 'months' : 'days', dates: [], state: [[], [], []], use: [[], [], []], since: [], current: null };
}

const csvNum = (v) => (v === null ? '' : v.toFixed(3).replace('.', ','));

function historyCsv(h) {
  const u = h.unit ? ` [${h.unit === 'm3' ? 'm³' : 'kWh'}]` : '';
  const head = `data;zużycie${u};zużycie T1${u};zużycie T2${u};stan${u};stan T1${u};stan T2${u}\r\n`;
  const rows = h.dates.map((d, i) => [d, ...h.use.map((x) => csvNum(x[i])), ...h.state.map((x) => csvNum(x[i]))].join(';'));
  return `﻿${head}${rows.reverse().join('\r\n')}${rows.length ? '\r\n' : ''}`;
}

function metersJson() {
  return {
    max: MAX_METERS,
    meters: meters.map(({ seen, ...m }) => ({ rejected: 0, ...m, age_s: m.telegrams ? age(seen) : null })),
  };
}

function nearbyJson() {
  const configured = new Set(meters.map((m) => m.id));
  return {
    nearby: nearby
      .map(({ seen, ...n }) => ({ ...n, age_s: age(seen), configured: configured.has(n.id) }))
      .sort((a, b) => b.rssi - a.rssi),
  };
}

function validate(cfg, ignoreId) {
  const id = normalizeId(cfg.id);
  if (!id) return [null, 'ID licznika musi mieć 8 znaków szesnastkowych (np. 12345678).'];
  const key = normalizeKey(cfg.key);
  if (key === null) return [null, 'Klucz AES musi mieć 32 znaki szesnastkowe albo zostać pusty.'];
  const driver = cfg.driver || 'auto';
  if (driver !== 'auto' && !DRIVERS.includes(driver)) return [null, `Nieznany sterownik: ${driver}.`];
  if (id !== ignoreId && meters.some((m) => m.id === id)) return [null, 'Licznik o tym ID jest już dodany.'];
  return [{ id, key, name: String(cfg.name || '').slice(0, 32), driver }, null];
}

function newMeter(c) {
  return {
    id: c.id, name: c.name, driver: c.driver, detected: '', driver_in_use: c.driver === 'auto' ? '' : c.driver,
    key_set: c.key !== '', status: 'waiting', media: '', main: null, rssi: 0, seen: null, telegrams: 0, hint: '',
    analyze_hex: '', fields: null,
  };
}

const str = (o, k, def = '') => (typeof o?.[k] === 'string' ? o[k] : def);

// --- Home Assistant: ustawienia w pamięci (hasło nigdy w odpowiedzi), komunikaty jak w integrations_config.cpp ---
const PORT_MSG = 'Port musi być liczbą od 1 do 65535.';
const NO_SUCH_METER = 'Nie ma takiego licznika.';
const ha = { enabled: false, host: '', port: 1883, user: '', password: '', prefix: 'homeassistant', since: Date.now() };

function haStatus() {
  if (!ha.enabled) return ['off', ''];
  return ha.host === 'zly.adres' ? ['error', 'nieznany adres'] : ['connected', ''];
}

function integrationsJson() {
  const [status, error] = haStatus();
  return {
    ha: {
      enabled: ha.enabled, host: ha.host, port: ha.port, user: ha.user, password_set: ha.password !== '', prefix: ha.prefix,
      status, error, status_age_s: Math.floor((Date.now() - ha.since) / 1000), dropped: 0,
    },
    blynk: blynkJson(),
    ntfy: ntfyJson(),
  };
}

// --- ntfy: ustawienia i reguły w pamięci (hasło nigdy w odpowiedzi), komunikaty jak w ntfy_config.cpp ---
const NT_DEFAULT_SERVER = 'https://ntfy.sh';
const NT_OK = [200, { ok: true }];
const ntfy = {
  enabled: false, server: NT_DEFAULT_SERVER, topic: '', user: '', password: '', quiet: false, quiet_from: 1320, quiet_to: 420,
  lang: 'pl', sent: 0, sentAt: null, queued: 0, rules: [],
};
const NT_KINDS = ['silent', 'usage', 'flow', 'alarm', 'value', 'summary', 'update', 'boot'];

function ntfyJson() {
  const status = !ntfy.enabled ? 'off' : ntfy.topic === 'zly' ? 'error' : ntfy.queued > 0 ? 'connecting' : 'connected';
  return {
    enabled: ntfy.enabled, server: ntfy.server, topic: ntfy.topic, user: ntfy.user, password_set: ntfy.password !== '',
    quiet: ntfy.quiet, quiet_from: ntfy.quiet_from, quiet_to: ntfy.quiet_to, lang: ntfy.lang, status,
    error: status === 'error' ? 'złe hasło lub brak uprawnień' : '',
    last_sent_age_s: ntfy.sentAt === null ? null : Math.floor((Date.now() - ntfy.sentAt) / 1000),
    sent: ntfy.sent, queued: ntfy.queued, dropped: 0, max_rules: 24, rules: ntfy.rules,
  };
}

function ntfySave(b) {
  if (typeof b.enabled !== 'boolean' || typeof b.server !== 'string' || typeof b.topic !== 'string' || typeof b.user !== 'string' ||
      typeof b.quiet !== 'boolean' || !Number.isInteger(b.quiet_from) || !Number.isInteger(b.quiet_to)) {
    return [400, { error: 'Niepoprawne dane.' }];
  }
  const server = b.server.trim().replace(/\/+$/, '') || NT_DEFAULT_SERVER;
  if (!/^https?:\/\/[a-z0-9.-]+(:\d{1,5})?(\/[A-Za-z0-9._~/-]*)?$/i.test(server)) {
    return [400, { error: 'Adres serwera ntfy: http:// albo https://, nazwa serwera, opcjonalnie port i ścieżka.' }];
  }
  const topic = b.topic.trim();
  if (b.enabled && !topic) return [400, { error: 'Podaj temat ntfy.' }];
  if (topic && !/^[A-Za-z0-9_-]{1,64}$/.test(topic)) return [400, { error: 'Temat ntfy: litery, cyfry, - i _, najwyżej 64 znaki.' }];
  if (b.quiet_from < 0 || b.quiet_from > 1439 || b.quiet_to < 0 || b.quiet_to > 1439) {
    return [400, { error: 'Godziny ciszy nocnej: od 00:00 do 23:59.' }];
  }
  if (b.quiet && b.quiet_from === b.quiet_to) return [400, { error: 'Początek i koniec ciszy nocnej muszą się różnić.' }];
  if (typeof b.password !== 'string' && ntfy.password && server !== ntfy.server) {
    return [400, { error: 'Po zmianie serwera wpisz ponownie hasło lub token.' }];
  }
  Object.assign(ntfy, {
    enabled: b.enabled, server, topic, user: b.user.trim(), quiet: b.quiet, quiet_from: b.quiet_from, quiet_to: b.quiet_to,
    password: typeof b.password === 'string' ? b.password : ntfy.password,
  });
  if (typeof b.lang === 'string') ntfy.lang = b.lang;
  return NT_OK;
}

function ntfyRulesSave(b) {
  if (!Array.isArray(b.rules)) return [400, { error: 'Niepoprawne dane.' }];
  if (b.rules.length > 24) return [400, { error: 'Za dużo reguł (najwyżej 24).' }];
  const used = new Set();
  const out = [];
  for (const r of b.rules) {
    if (!r || !NT_KINDS.includes(r.kind) || typeof r.enabled !== 'boolean') return [400, { error: 'Niepoprawne dane.' }];
    if (!(r.priority >= 1 && r.priority <= 5)) return [400, { error: 'Priorytet musi być od 1 do 5.' }];
    const needMeter = ['usage', 'flow', 'value'].includes(r.kind);
    if (needMeter && !r.meter) return [400, { error: 'Wybierz licznik.' }];
    if (r.meter && !meters.some((m) => m.id === r.meter)) return [400, { error: NO_SUCH_METER }];
    if (r.kind === 'silent' && !(r.hours >= 1 && r.hours <= 168)) return [400, { error: 'Czas bez telegramów: od 1 do 168 godzin.' }];
    if (r.kind === 'flow' && !(r.hours >= 2 && r.hours <= 72)) return [400, { error: 'Czas ciągłego zużycia: od 2 do 72 godzin.' }];
    if (r.kind === 'usage' && !(r.high > 0)) return [400, { error: 'Podaj próg zużycia większy od zera.' }];
    if (r.kind === 'value') {
      if (!r.field) return [400, { error: 'Wybierz pole.' }];
      if (r.low === null && r.high === null) return [400, { error: 'Podaj dolną albo górną granicę.' }];
      if (r.low !== null && r.high !== null && !(r.low < r.high)) return [400, { error: 'Dolna granica musi być mniejsza od górnej.' }];
    }
    if (r.kind === 'summary' && !(r.hours >= 0 && r.hours <= 23)) return [400, { error: 'Godzina podsumowania: od 0 do 23.' }];
    out.push({ ...r, meter: ['update', 'boot'].includes(r.kind) ? '' : r.meter });
  }
  for (const r of out) {
    if (r.uid && !used.has(r.uid)) used.add(r.uid);
    else r.uid = 0;
  }
  let next = 1;
  for (const r of out) {
    if (r.uid) continue;
    while (used.has(next)) next++;
    r.uid = next;
    used.add(next);
  }
  ntfy.rules = out;
  return NT_OK;
}

function ntfyTest() {
  if (!ntfy.enabled) return [400, { error: 'Włącz powiadomienia i zapisz ustawienia.' }];
  ntfy.queued += 1;
  setTimeout(() => {
    ntfy.queued = Math.max(0, ntfy.queued - 1);
    ntfy.sent += 1;
    ntfy.sentAt = Date.now();
  }, 1500);
  return NT_OK;
}

const validPrefix = (p) => p.length > 0 && p.length <= 32 && !p.startsWith('/') && !p.endsWith('/') && /^[A-Za-z0-9_/-]+$/.test(p);
const validEntityId = (e) => e === '' || (e.length <= 64 && /^sensor\.[a-z0-9]+(?:_[a-z0-9]+)*$/.test(e));

function haSave(b) {
  if (typeof b.enabled !== 'boolean' || typeof b.host !== 'string' || !Number.isInteger(b.port) || typeof b.user !== 'string') {
    return [400, { error: 'Niepoprawne dane.' }];
  }
  for (const k of ['password', 'prefix']) {
    if (b[k] !== undefined && b[k] !== null && typeof b[k] !== 'string') return [400, { error: 'Niepoprawne dane.' }];
  }
  if (b.port < 1 || b.port > 65535) return [400, { error: PORT_MSG }];
  const sameBroker = b.host.trim().toLowerCase() === ha.host.toLowerCase() && b.port === ha.port;
  if (typeof b.password !== 'string' && ha.password && !sameBroker) return [400, { error: 'Po zmianie brokera wpisz ponownie hasło.' }];
  const c = {
    enabled: b.enabled, host: b.host.trim(), port: b.port, user: b.user,
    password: typeof b.password === 'string' ? b.password : ha.password,
    prefix: typeof b.prefix === 'string' ? b.prefix : ha.prefix,
  };
  let err = '';
  if (c.enabled && !c.host) err = 'Podaj adres brokera.';
  else if (/[/: ]/.test(c.host)) err = 'Podaj sam adres brokera, bez mqtt:// i portu.';
  else if (c.host.length > 64) err = 'Adres brokera może mieć najwyżej 64 znaki.';
  else if (c.user.length > 64) err = 'Użytkownik może mieć najwyżej 64 znaki.';
  else if (c.password.length > 64) err = 'Hasło może mieć najwyżej 64 znaki.';
  else if (!validPrefix(c.prefix)) err = 'Prefiks wykrywania: litery, cyfry, _, - i /, bez / na początku i na końcu, najwyżej 32 znaki.';
  if (err) return [400, { error: err }];
  const before = haStatus().join();
  Object.assign(ha, c);
  if (haStatus().join() !== before) ha.since = Date.now();
  return [200, { ok: true }];
}

// pola jak z ha_fields_json: katalog z telegramów (AMI_JSON, WATER_JSON z tests/host/ha_samples.h), potem historia
const num = (field, label, value, unit, selected = false) => ({ field, label, value, unit, kind: 'number', selected, entity_id: '', group: 'meter' });
const txt = (field, label, value, selected = false) => ({ field, label, value, unit: '', kind: 'text', selected, entity_id: '', group: 'meter' });
const hist = (field, label, value, unit, selected = false) => ({ ...num(field, label, value, unit, selected), group: 'history' });

const haFields = {
  20202020: [
    num('total_energy_consumption_kwh', 'Energia pobrana', 15694.05, 'kWh', true),
    num('current_power_consumption_kw', 'Moc pobierana', 0.33, 'kW', true),
    num('total_energy_production_kwh', 'Energia oddana', 7.48, 'kWh', true),
    num('current_power_production_kw', 'Moc oddawana', 0, 'kW', true),
    num('voltage_at_phase_1_v', 'Napięcie L1', 236, 'V'),
    txt('device_date_time', 'Data i czas licznika', '2019-03-20 12:57:00'),
    num('rssi_dbm', 'Sygnał licznika', -60, 'dBm'),
    num('power_net_kw', 'Moc netto', 0.33, 'kW', true),
    hist('history_today', 'Energia pobrana dziś', 3.2, 'kWh', true),
    hist('history_yesterday', 'Energia pobrana wczoraj', 8.914, 'kWh'),
    hist('history_this_month', 'Energia pobrana ten miesiąc', 151.37, 'kWh'),
    hist('history_last_month', 'Energia pobrana poprzedni miesiąc', 262.7, 'kWh'),
  ],
  61070071: [
    num('total_m3', 'Stan licznika', 466.472, 'm³', true),
    ...[465.96, 458.88, 449.65, 442.35, 431.07, 423.98, 415.23, 409.03, 400.79, 393.2, 388.63, 379.26, 371.26, 357.84].map((v, i) =>
      num(`consumption_at_set_date_${i + 1}_m3`, `consumption_at_set_date_${i + 1}_m3`, v, 'm³')),
    txt('status', 'Stan', 'OK'),
    txt('error_flags', 'Flagi błędów', ''),
    num('rssi_dbm', 'Sygnał licznika', -60, 'dBm'),
    hist('history_today', 'Zużycie dziś', 0.12, 'm³', true),
    hist('history_yesterday', 'Zużycie wczoraj', 0.31, 'm³'),
    hist('history_this_month', 'Zużycie ten miesiąc', 5.06, 'm³'),
    hist('history_last_month', 'Zużycie poprzedni miesiąc', 9.81, 'm³'),
  ],
};

function haFieldsSave(id, b) {
  if (!Array.isArray(b.fields) || b.fields.some((f) => !f || typeof f !== 'object' || typeof f.field !== 'string')) {
    return [400, { error: 'Niepoprawne dane.' }];
  }
  if (b.fields.length > 64) return [400, { error: 'Za dużo wybranych pól.' }];
  const list = haFields[id] ?? [];
  for (const c of b.fields) {
    if (!list.some((f) => f.field === c.field)) return [400, { error: `Nieznane pole: ${c.field.slice(0, 64)}.` }];
    const e = typeof c.entity_id === 'string' ? c.entity_id : '';
    if (!validEntityId(e)) return [400, { error: `Zły identyfikator encji: ${e.slice(0, 64)}. Wpisz np. sensor.prad_energia.` }];
  }
  for (const f of list) {
    const c = b.fields.find((x) => x.field === f.field);
    f.selected = !!c;
    f.entity_id = c && typeof c.entity_id === 'string' ? c.entity_id : '';
  }
  return [200, { ok: true }];
}

// --- Blynk: ustawienia w pamięci (token nigdy w odpowiedzi), komunikaty jak w blynk_config.cpp i blynk_publisher.cpp ---
// Token zaczynający się od „zly” daje stan błędu „nieprawidłowy token”.
const BL_DEFAULT_SERVER = 'blynk.cloud';
const BL_TOO_MANY = 'Za dużo wybranych pól (najwyżej 50).';
const blynk = { enabled: false, token: '', server: BL_DEFAULT_SERVER, interval_s: 60, since: Date.now(), sentAt: null };

function blynkStatus() {
  if (!blynk.enabled || !blynk.token) return ['off', ''];
  return blynk.token.startsWith('zly') ? ['error', 'nieprawidłowy token'] : ['connected', ''];
}

// pola jak z blynk_fields_json: ten sam katalog co dla HA, wybór to nazwa strumienia (null = niewybrane)
const blynkFields = Object.fromEntries(
  Object.entries(haFields).map(([id, list]) => [id, list.map(({ selected, entity_id, ...f }) => ({ ...f, stream: null }))]),
);
const preset = { 20202020: { total_energy_consumption_kwh: 'Energia pobrana', current_power_consumption_kw: 'Moc pobierana' }, 61070071: { total_m3: 'Woda Stan licznika' } };
for (const [id, names] of Object.entries(preset)) for (const f of blynkFields[id]) f.stream = names[f.field] ?? null;

const blynkSelected = () => Object.values(blynkFields).flat().filter((f) => f.stream !== null);

function blynkJson() {
  const [status, error] = blynkStatus();
  const parts = blynkSelected().length > 0 ? 1 : 0;
  if (status === 'connected' && blynk.sentAt === null) blynk.sentAt = Date.now();
  return {
    enabled: blynk.enabled, server: blynk.server, interval_s: blynk.interval_s, token_set: blynk.token !== '',
    status, error, status_age_s: Math.floor((Date.now() - blynk.since) / 1000),
    last_send_age_s: status === 'connected' ? Math.floor((Date.now() - blynk.sentAt) / 1000) % blynk.interval_s : null,
    parts, msgs_month: Math.round((parts * 2592000) / blynk.interval_s), sent: 0, dropped: 0, diag: '', token_conflict: false,
  };
}

const validToken = (t) => /^[A-Za-z0-9_-]{32}$/.test(t);
const validServer = (v) => v.length > 0 && v.length <= 64 && !v.startsWith('.') && !v.endsWith('.') && !v.includes('..') && /^[a-z0-9.-]+$/.test(v);

function blynkSave(b) {
  if (typeof b.enabled !== 'boolean') return [400, { error: 'Niepoprawne dane.' }];
  for (const k of ['token', 'server']) {
    if (b[k] !== undefined && b[k] !== null && typeof b[k] !== 'string') return [400, { error: 'Niepoprawne dane.' }];
  }
  if (b.interval_s !== undefined && b.interval_s !== null && !Number.isInteger(b.interval_s)) return [400, { error: 'Niepoprawne dane.' }];
  const c = {
    enabled: b.enabled,
    token: typeof b.token === 'string' ? b.token.trim() : blynk.token,
    server: typeof b.server === 'string' ? b.server.trim().toLowerCase() || BL_DEFAULT_SERVER : blynk.server,
    interval_s: Number.isInteger(b.interval_s) ? b.interval_s : blynk.interval_s,
  };
  if (typeof b.token !== 'string' && blynk.token && c.server !== blynk.server) {
    return [400, { error: 'Po zmianie serwera Blynka wpisz ponownie token.' }];
  }
  if (c.interval_s < 30 || c.interval_s > 3600) return [400, { error: 'Odstęp musi być od 30 do 3600 s.' }];
  if (c.token && !validToken(c.token)) return [400, { error: 'Token Blynka ma 32 znaki: litery, cyfry, - i _.' }];
  if (!validServer(c.server)) return [400, { error: 'Zły adres serwera Blynka.' }];
  if (c.enabled && !c.token) return [400, { error: 'Podaj token Blynka.' }];
  const before = blynkStatus().join();
  Object.assign(blynk, c);
  if (blynkStatus().join() !== before) {
    blynk.since = Date.now();
    blynk.sentAt = null;
  }
  return [200, { ok: true }];
}

function streamError(t) {
  if (t === '') return 'Wpisz nazwę strumienia.';
  if (Buffer.byteLength(t) > 64) return 'Nazwa strumienia może mieć najwyżej 64 bajty.';
  if (/[\u0000-\u001f\u007f]/.test(t)) return 'Nazwa strumienia zawiera niedozwolone znaki.';
  return '';
}

function blynkFieldsSave(id, b) {
  if (!Array.isArray(b.fields) || b.fields.some((f) => !f || typeof f !== 'object' || typeof f.field !== 'string' || typeof f.stream !== 'string')) {
    return [400, { error: 'Niepoprawne dane.' }];
  }
  if (b.fields.length > 50) return [400, { error: BL_TOO_MANY }];
  const list = blynkFields[id] ?? [];
  const label = (mid, field) => (blynkFields[mid] ?? []).find((f) => f.field === field)?.label ?? field;
  const meterName = (mid) => meters.find((x) => x.id === mid)?.name || mid;
  const chosen = new Map();  // pole → nazwa
  const keys = new Map();    // klucz nazwy → pole (w tym liczniku)
  for (const c of b.fields) {
    if (chosen.has(c.field)) continue;
    if (!list.some((f) => f.field === c.field)) return [400, { error: `Nieznane pole: ${c.field.slice(0, 64)}.` }];
    const stream = c.stream.trim();
    const err = streamError(stream);
    if (err) return [400, { error: err }];
    const key = stream.toLocaleLowerCase('pl-PL');
    const taken = (mid, field) => [400, { error: `Nazwa „${stream}” jest już użyta: ${meterName(mid)} · ${label(mid, field)}.` }];
    if (keys.has(key)) return taken(id, keys.get(key));
    for (const [mid, other] of Object.entries(blynkFields)) {
      if (mid === id) continue;
      const hit = other.find((f) => f.stream !== null && f.stream.toLocaleLowerCase('pl-PL') === key);
      if (hit) return taken(mid, hit.field);
    }
    chosen.set(c.field, stream);
    keys.set(key, c.field);
  }
  const others = Object.entries(blynkFields).filter(([mid]) => mid !== id).flatMap(([, l]) => l).filter((f) => f.stream !== null).length;
  if (others + chosen.size > 50) return [400, { error: BL_TOO_MANY }];
  for (const f of list) f.stream = chosen.get(f.field) ?? null;
  return [200, { ok: true }];
}

// [kod, odpowiedź, nagłówki?] – odpowiedź tekstowa (CSV) idzie bez JSON.stringify
function handle(method, path, body, query) {
  const get = method === 'GET';
  const post = method === 'POST';
  const only = (ok, fn) => (ok ? fn() : [405, { error: 'Niedozwolona metoda.' }]);
  const needBody = (fn) => (body && typeof body === 'object' && !Array.isArray(body) ? fn(body) : [400, { error: 'Niepoprawne dane.' }]);
  const OK = [200, { ok: true }];

  switch (path) {
    case '/api/system/update/check':
      return only(post, () => { updateState = 'available'; return OK; });
    case '/api/system/update/install':
      return only(post, () => { updateState = 'installing'; return OK; });
    case '/api/system/update/auto':
      return only(post, () => needBody((b) => { autoUpdate = !!b.enabled; return OK; }));
    case '/api/status':
      return only(get, () => [200, {
        version: '1.0.0', uptime_s: 3 * 3600 + 940 + elapsed(), heap_free: 182344, heap_min: 151020,
        frames: (frames += 3), last_rssi: -71, password_set: panelPassword !== '', meters: meters.length, max_meters: MAX_METERS,
        time_valid: true, history_error: '', history_last_day: dayLabel(Date.now() - DAY_MS),
        history_import: { energy: 'done', energy_days: 312, energy_months: 14, water: 'waiting', water_days: 0, water_months: 0 },
        update: { supported: true, state: updateState, current: '1.0.0', latest: updateState === 'up_to_date' ? '1.0.0' : '1.1.0', summary: '', release_url: 'https://github.com/wmboxeu/device/releases/tag/v1.1.0', progress: null, auto: autoUpdate },
        nvs_used: 211, nvs_free: 1301,
      }]);
    case '/api/meters':
      if (get) return [200, metersJson()];
      return only(post, () => needBody((b) => {
        if (meters.length >= MAX_METERS) return [400, { error: `Osiągnięto limit liczników (${MAX_METERS}).` }];
        const [cfg, err] = validate({ id: str(b, 'id'), key: str(b, 'key'), name: str(b, 'name'), driver: str(b, 'driver', 'auto') });
        if (err) return [400, { error: err }];
        meters.push(newMeter(cfg));
        return OK;
      }));
    case '/api/nearby':
      return only(get, () => [200, nearbyJson()]);
    case '/api/drivers':
      return only(get, () => [200, { drivers: DRIVERS }]);
    case '/api/wifi':
      if (get) {
        return [200, {
          connected: true, ssid: 'Dom', ip: '192.168.1.57', rssi: -58, ap_active: false, ap_password_set: apPassword !== '',
          scanning: Date.now() - wifiScanStart < 3000,
          networks: [{ ssid: 'Dom', rssi: -58, secure: true }, { ssid: 'Sąsiad_5G', rssi: -77, secure: true }, { ssid: 'Kawiarnia', rssi: -86, secure: false }],
        }];
      }
      return only(post, () => needBody((b) => {
        const ssid = str(b, 'ssid');
        const pw = str(b, 'password');
        if (!ssid || Buffer.byteLength(ssid) > 32) return [400, { error: 'Podaj nazwę sieci (do 32 znaków).' }];
        if (pw && (pw.length < 8 || pw.length > 63)) return [400, { error: 'Hasło Wi-Fi musi być puste albo mieć od 8 do 63 znaków.' }];
        return OK;
      }));
    case '/api/wifi/scan':
      return only(post, () => {
        wifiScanStart = Date.now();
        return OK;
      });
    case '/api/system/password':
      return only(post, () => needBody((b) => {
        if (typeof b.password !== 'string') return [400, { error: 'Niepoprawne dane.' }];
        if (b.password.length < 6 || b.password.length > 64) return [400, { error: 'Hasło panelu musi mieć od 6 do 64 znaków.' }];
        panelPassword = b.password;
        return OK;
      }));
    case '/api/system/ap-password':
      return only(post, () => needBody((b) => {
        if (typeof b.password !== 'string') return [400, { error: 'Niepoprawne dane.' }];
        if (b.password && (b.password.length < 8 || b.password.length > 63)) return [400, { error: 'Hasło AP musi być puste albo mieć od 8 do 63 znaków.' }];
        apPassword = b.password;
        return [200, { ok: true, restart_required: true }];
      }));
    case '/api/history':
    case '/api/history.csv':
      return only(get, () => {
        const period = query.get('period');
        if (period !== 'days' && period !== 'months') return [400, { error: 'Niepoprawne dane.' }];
        const id = normalizeId(query.get('id') || '');
        if (!id || !meters.some((x) => x.id === id)) return [404, { error: 'Nie ma takiego licznika.' }];
        const h = historyFor(id, period === 'months');
        if (path === '/api/history') return [200, h];
        const name = `wmbox-${id}-${period === 'months' ? 'miesiace' : 'dni'}.csv`;
        return [200, historyCsv(h), { 'Content-Type': 'text/csv; charset=utf-8', 'Content-Disposition': `attachment; filename="${name}"` }];
      });
    case '/api/integrations':
      return only(get, () => [200, integrationsJson()]);
    case '/api/integrations/ha':
      return only(post, () => needBody(haSave));
    case '/api/integrations/ha/fields': {
      const id = normalizeId(query.get('id') || '');
      const meter = id && meters.find((x) => x.id === id);
      if (!meter) return get || post ? [404, { error: NO_SUCH_METER }] : [405, { error: 'Niedozwolona metoda.' }];
      if (get) return [200, { id, name: meter.name, fields: haFields[id] ?? [] }];
      return only(post, () => needBody((b) => haFieldsSave(id, b)));
    }
    case '/api/integrations/blynk':
      return only(post, () => needBody(blynkSave));
    case '/api/integrations/blynk/fields': {
      const id = normalizeId(query.get('id') || '');
      const meter = id && meters.find((x) => x.id === id);
      if (!meter) return get || post ? [404, { error: NO_SUCH_METER }] : [405, { error: 'Niedozwolona metoda.' }];
      if (get) return [200, { id, name: meter.name, fields: blynkFields[id] ?? [] }];
      return only(post, () => needBody((b) => blynkFieldsSave(id, b)));
    }
    case '/api/integrations/ntfy':
      return only(post, () => needBody(ntfySave));
    case '/api/integrations/ntfy/rules':
      return only(post, () => needBody(ntfyRulesSave));
    case '/api/integrations/ntfy/test':
      return only(post, ntfyTest);
    case '/api/integrations/ha/remove':
      return only(post, () => {
        if (!ha.enabled) return [400, { error: 'Integracja Home Assistant jest wyłączona.' }];
        if (haStatus()[0] !== 'connected') {
          return [400, { error: 'Brak połączenia z brokerem MQTT. Spróbuj ponownie, gdy stan to „połączono”.' }];
        }
        ha.enabled = false;
        ha.since = Date.now();
        return OK;
      });
    case '/api/system/restart':
      return only(post, () => OK);
    case '/api/system/factory-reset':
      return only(post, () => {
        if (str(body, 'confirm') !== 'USUN') return [400, { error: 'Potwierdź kasowanie.' }];
        meters.length = 0;
        panelPassword = '';
        apPassword = '';
        Object.assign(ha, { enabled: false, host: '', port: 1883, user: '', password: '', prefix: 'homeassistant', since: Date.now() });
        for (const k of Object.keys(haFields)) delete haFields[k];
        Object.assign(blynk, { enabled: false, token: '', server: BL_DEFAULT_SERVER, interval_s: 60, since: Date.now(), sentAt: null });
        for (const k of Object.keys(blynkFields)) delete blynkFields[k];
        Object.assign(ntfy, { enabled: false, server: NT_DEFAULT_SERVER, topic: '', user: '', password: '', quiet: false, rules: [] });
        return OK;
      });
  }

  const m = path.match(/^\/api\/meters\/([^/]+)(\/delete)?$/);
  if (m) {
    return only(post, () => {
      const idx = meters.findIndex((x) => x.id === normalizeId(decodeURIComponent(m[1])));
      if (m[2]) {
        if (idx < 0) return [400, { error: 'Nie ma takiego licznika.' }];
        meters.splice(idx, 1);
        delete haFields[normalizeId(decodeURIComponent(m[1]))];
        delete blynkFields[normalizeId(decodeURIComponent(m[1]))];
        return OK;
      }
      return needBody((b) => {
        if (idx < 0) return [400, { error: 'Nie ma takiego licznika.' }];
        const old = meters[idx];
        const [cfg, err] = validate({ id: str(b, 'id', old.id), key: str(b, 'key'), name: str(b, 'name'), driver: str(b, 'driver', 'auto') }, old.id);
        if (err) return [400, { error: err }];
        const reset = cfg.id !== old.id || cfg.driver !== old.driver || cfg.key !== '';
        meters[idx] = reset ? { ...newMeter(cfg), key_set: cfg.key !== '' || old.key_set } : { ...old, name: cfg.name };
        return OK;
      });
    });
  }
  return [404, { error: 'Nie ma takiego adresu.' }];
}

createServer((req, res) => {
  const chunks = [];
  let size = 0;
  req.on('data', (c) => {
    size += c.length;
    if (size <= MAX_BODY) chunks.push(c);
  });
  req.on('end', () => {
    const url = new URL(req.url, 'http://x');
    const path = url.pathname;
    let code;
    let out;
    let headers;
    if (size > MAX_BODY) {
      [code, out] = [413, { error: 'Za duże zapytanie.' }];
    } else {
      let body = null;
      const raw = Buffer.concat(chunks).toString('utf8');
      try {
        body = raw ? JSON.parse(raw) : null;
      } catch {
        body = undefined;
      }
      [code, out, headers] = body === undefined && req.method === 'POST'
        ? [400, { error: 'Niepoprawne dane.' }]
        : handle(req.method, path, body, url.searchParams);
    }
    // opóźnienie jak przez Wi-Fi
    setTimeout(() => {
      res.writeHead(code, { 'Content-Type': 'application/json', 'Cache-Control': 'no-store', ...headers });
      res.end(typeof out === 'string' ? out : JSON.stringify(out));
    }, 120);
  });
}).listen(PORT, () => console.log(`mock API wmbox: http://localhost:${PORT}/api/status`));
