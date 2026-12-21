// Historia licznika z /api/history: dane do wykresu, wiersze tabeli i teksty (czyste funkcje).
import { t } from './i18n.js';

const DAY_S = 86400;

/** "2026-12-15" → północ UTC w sekundach; "2026-11" → 1. dzień miesiąca. */
export function periodX(label) {
  const [y, m, d = 1] = label.split('-').map(Number);
  return Date.UTC(y, m - 1, d) / 1000;
}

const finite = (v) => typeof v === 'number' && Number.isFinite(v);

/**
 * Słupki zużycia: top to pełna wysokość (razem), bottom to strefa T1 rysowana na wierzchu.
 * Bez stref bottom === null. Brak danych zostaje null (bez słupka).
 */
export function chartData(h) {
  const x = h.dates.map(periodX);
  const [all, t1, t2] = h.use;
  if (!h.tariffs) return { x, top: all.slice(), bottom: null };
  const top = all.map((v, i) => (finite(t1[i]) || finite(t2[i]) ? (t1[i] ?? 0) + (t2[i] ?? 0) : v));
  return { x, top, bottom: t1.slice() };
}

function periodsBetween(since, label, months) {
  if (months) {
    const [y1, m1] = since.split('-').map(Number);
    const [y2, m2] = label.split('-').map(Number);
    return y2 * 12 + m2 - (y1 * 12 + m1) + 1;
  }
  return Math.round((periodX(label) - periodX(since)) / DAY_S) + 1;
}

/** Zużycie rozłożone na kilka okresów (przerwa w odbiorze): liczba okresów od since do label włącznie. */
export function gapText(since, label, months) {
  const n = periodsBetween(since, label, months);
  return t(months ? 'history.gapMonths' : 'history.gapDays', { n });
}

/** Wiersze tabeli od najnowszego: otwarty okres (do teraz), potem zamknięte. */
export function tableRows(h, months) {
  const rows = [];
  let prev = null;  // ostatni skończony stan (wykrywanie wymiany licznika)
  const note = (state, use, since, label) => {
    if (!finite(state[0])) return t('history.noReading');
    if (since) return gapText(since, label, months);
    if (!finite(use[0]) && prev !== null && state[0] < prev) return t('history.replaced');
    return '';
  };
  h.dates.forEach((label, i) => {
    const state = h.state.map((s) => s[i]);
    const use = h.use.map((u) => u[i]);
    rows.push({ label, use, state, note: note(state, use, h.since[i], label) });
    if (finite(state[0])) prev = state[0];
  });
  if (h.current) {
    const c = h.current;
    rows.push({
      label: t(months ? 'history.curMonth' : 'history.curDay'),
      use: c.use,
      state: c.state,
      note: note(c.state, c.use, c.since, c.date),
    });
  }
  return rows.reverse();
}

export function csvUrl(id, period) {
  return `/api/history.csv?id=${encodeURIComponent(id)}&period=${period}`;
}

/** Tekst zamiast pustej historii albo "" gdy jest co pokazać (albo dane jeszcze się wczytują). */
export function historyNotice({ meters, timeValid, history, months }) {
  if (meters.length === 0) return t('history.addMeter');
  const empty = !history || history.dates.length === 0;
  if (!timeValid && empty) return t('history.noTime');
  if (history && history.dates.length === 0) {
    return t(months ? 'history.firstMonth' : 'history.firstDay');
  }
  return '';
}
