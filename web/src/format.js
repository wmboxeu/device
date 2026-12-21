// Tekst i liczby do wyświetlenia w panelu (czyste funkcje).
import { formatList, formatNumber, t } from './i18n.js';

export function ageText(ageS) {
  if (ageS === null || ageS === undefined) return t('age.none');
  if (ageS < 60) return t('age.now');
  if (ageS < 3600) return t('age.min', { n: Math.floor(ageS / 60) });
  if (ageS < 86400) return t('age.hours', { n: Math.floor(ageS / 3600) });
  return t('age.days', { n: Math.floor(ageS / 86400) });
}

export function uptimeText(s) {
  const d = Math.floor(s / 86400);
  const h = Math.floor((s % 86400) / 3600);
  const m = Math.floor((s % 3600) / 60);
  if (d > 0) return t('uptime.dh', { d, h });
  if (h > 0) return t('uptime.hm', { h, m });
  return t('uptime.m', { m });
}

const MEDIA_LABELS = {
  electricity: 'media.electricity',
  water: 'media.water',
  'warm water': 'media.warmWater',
  'cold water': 'media.coldWater',
  'hot water': 'media.warmWater',
  heat: 'media.heat',
  'heat volume at inlet': 'media.heat',
  'heat cost allocation': 'media.allocator',
  'heat cost allocator': 'media.allocator',
  cooling: 'media.cooling',
  gas: 'media.gas',
  'smoke detector': 'media.smoke',
  'room sensor': 'media.room',
};

/** Rodzaj licznika w języku panelu i kolor (ta sama reguła co dioda LED w wmbox2.yaml). */
export function mediaInfo(media) {
  const m = String(media || '').toLowerCase();
  let tone = 'other';
  if (m.includes('electricity')) tone = 'el';
  else if (m.includes('water')) tone = 'water';
  else if (m.includes('heat')) tone = 'heat';
  const label = m ? (MEDIA_LABELS[m] ? t(MEDIA_LABELS[m]) : media) : t('media.unknown');
  return { label, tone };
}

const UNITS = { kwh: 'kWh', mwh: 'MWh', gj: 'GJ', m3: 'm³', l: 'L', w: 'W', kw: 'kW', c: '°C', hca: '' };

export function unitText(unit) {
  const u = String(unit || '').toLowerCase();
  return u in UNITS ? UNITS[u] : unit || '';
}

const DECIMALS = { m3: 3, mwh: 3, gj: 3, kwh: 2, l: 0, hca: 0 };
const REGISTER_DIGITS = 5;

function decimals(unit) {
  const u = String(unit || '').toLowerCase();
  return u in DECIMALS ? DECIMALS[u] : 2;
}

/** Cyfry liczydła: zera wiodące (do 5 cyfr), część całkowita, część ułamkowa (czerwona). */
export function registerDigits(value, unit) {
  const [int, frac = ''] = Math.abs(value).toFixed(decimals(unit)).split('.');
  const lead = '0'.repeat(Math.max(0, REGISTER_DIGITS - int.length));
  return { lead, int: (value < 0 ? '-' : '') + int, frac };
}

const STATUS = ['waiting', 'ok', 'decrypt_error', 'unknown_driver', 'no_driver', 'no_memory'];

export function statusText(status) {
  return STATUS.includes(status) ? t(`status.${status}`) : status;
}

/** Ilość z tyloma miejscami po przecinku co liczydło; brak wartości → "–". */
export function amountText(v, unit) {
  if (typeof v !== 'number' || !Number.isFinite(v)) return '–';
  const d = decimals(unit);
  return formatNumber(v, { minimumFractionDigits: d, maximumFractionDigits: d, useGrouping: false });
}

/** Stan przeniesienia historii ze starego firmware (status.history_import) albo "". */
export function importText(imp) {
  if (!imp) return '';
  const parts = [
    { state: imp.energy, d: imp.energy_days, m: imp.energy_months, name: t('import.energy'), meter: t('import.meterEnergy') },
    { state: imp.water, d: imp.water_days, m: imp.water_months, name: t('import.water'), meter: t('import.meterWater') },
  ];
  const span = (p) => (p.d || !p.m ? t('import.days', { n: p.d || 0 }) : t('import.months', { n: p.m }));
  const done = parts.filter((p) => p.state === 'done').map((p) => `${p.name} ${span(p)}`);
  const waiting = parts.filter((p) => p.state === 'waiting').map((p) => p.meter);
  if (done.length) {
    const tail = waiting.length ? t('import.waitTail', { list: formatList(waiting) }) : '';
    return t('import.done', { done: done.join(', ') }) + tail;
  }
  if (waiting.length) return t('import.waitOnly', { list: formatList(waiting) });
  return '';
}
