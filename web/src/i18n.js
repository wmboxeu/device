// Tłumaczenia panelu. Polski jest w paczce panelu (i jest językiem zapasowym); pozostałe urządzenie serwuje jako /lang/<kod>.json.
import { useEffect, useState } from 'preact/hooks';
import pl from './locales/pl.json';

/** Kod → nazwa własna języka (do listy wyboru). Kolejność: polski, angielski, reszta alfabetycznie po kodzie. */
export const LANGUAGES = [
  ['pl', 'Polski'], ['en', 'English'], ['bg', 'Български'], ['cs', 'Čeština'], ['da', 'Dansk'], ['de', 'Deutsch'],
  ['el', 'Ελληνικά'], ['es', 'Español'], ['et', 'Eesti'], ['fi', 'Suomi'], ['fr', 'Français'], ['ga', 'Gaeilge'],
  ['hr', 'Hrvatski'], ['hu', 'Magyar'], ['is', 'Íslenska'], ['it', 'Italiano'], ['lt', 'Lietuvių'], ['lv', 'Latviešu'],
  ['mt', 'Malti'], ['nl', 'Nederlands'], ['no', 'Norsk'], ['pt', 'Português'], ['ro', 'Română'], ['sk', 'Slovenčina'],
  ['sl', 'Slovenščina'], ['sr', 'Српски'], ['sv', 'Svenska'], ['tr', 'Türkçe'], ['uk', 'Українська'],
];

const STORAGE_KEY = 'wmbox-lang';
const packs = { pl };
const listeners = new Set();
let locale = 'pl';

export const isSupported = (code) => LANGUAGES.some(([c]) => c === code);

export const getLocale = () => locale;

const rules = new Map();
function pluralCategory(n) {
  if (!rules.has(locale)) {
    try {
      rules.set(locale, new Intl.PluralRules(locale));
    } catch {
      rules.set(locale, { select: () => 'other' });
    }
  }
  return rules.get(locale).select(n);
}

/**
 * Tekst po kluczu; brak w bieżącym języku → polski → sam klucz. {nazwa} podstawia params.
 * Liczba mnoga jest opcjonalna: klucz "<klucz>.<one|few|many|other>" (kategoria Intl.PluralRules dla liczby count,
 * domyślnie params.n) wygrywa z samym "<klucz>", który działa jako forma ogólna.
 */
export function t(key, params, count = params?.n) {
  const pack = packs[locale];
  const cat = typeof count === 'number' ? pluralCategory(count) : null;
  const text = (cat && pack?.[`${key}.${cat}`]) ?? pack?.[key] ?? packs.pl[key] ?? key;
  return params ? text.replace(/\{(\w+)\}/g, (m, k) => (k in params ? String(params[k]) : m)) : text;
}

/** Liczba w formacie bieżącego języka. */
export function formatNumber(v, options) {
  try {
    return new Intl.NumberFormat(locale, options).format(v);
  } catch {
    return String(v);
  }
}

/** „a, b i c” w bieżącym języku. */
export function formatList(items) {
  try {
    return new Intl.ListFormat(locale, { style: 'long', type: 'conjunction' }).format(items);
  } catch {
    return items.join(', ');
  }
}

/** Skrót nazwy miesiąca (0–11) w bieżącym języku. */
export function monthShort(month) {
  try {
    return new Intl.DateTimeFormat(locale, { month: 'short', timeZone: 'UTC' }).format(Date.UTC(2000, month, 15));
  } catch {
    return String(month + 1);
  }
}

async function loadPack(code) {
  if (packs[code]) return;
  const res = await fetch(`/lang/${code}.json`);
  if (!res.ok) throw new Error(String(res.status));
  packs[code] = await res.json();
}

/** Przełącza język (pobiera paczkę, jeśli trzeba), zapamiętuje wybór i odświeża panel. Błąd pobrania = zostaje dotychczasowy. */
export async function setLocale(code, { persist = true } = {}) {
  if (!isSupported(code)) return;
  try {
    await loadPack(code);
  } catch {
    return;
  }
  locale = code;
  if (typeof document !== 'undefined') document.documentElement.lang = code;
  if (persist) {
    try {
      localStorage.setItem(STORAGE_KEY, code);
    } catch {
      // tryb prywatny: wybór obowiązuje do zamknięcia karty
    }
  }
  listeners.forEach((fn) => fn(code));
}

/** Język na starcie: zapamiętany wybór, potem język przeglądarki, na końcu angielski. */
export function initialLocale() {
  let saved = null;
  try {
    saved = localStorage.getItem(STORAGE_KEY);
  } catch {
    // brak dostępu do pamięci przeglądarki
  }
  if (saved && isSupported(saved)) return saved;
  const prefs = typeof navigator !== 'undefined' ? navigator.languages || [navigator.language] : [];
  for (const p of prefs) {
    const base = String(p || '').toLowerCase().split('-')[0];
    const code = base === 'nb' || base === 'nn' ? 'no' : base;
    if (isSupported(code)) return code;
  }
  return 'en';
}

/** Hook: komponent przerysowuje się po zmianie języka. */
export function useLocale() {
  const [code, setCode] = useState(locale);
  useEffect(() => {
    listeners.add(setCode);
    setCode(locale);
    return () => listeners.delete(setCode);
  }, []);
  return code;
}
