// Normalizacja ID i klucza AES – te same reguły co components/wmbox/config.cpp (clean_hex).

function cleanHex(input) {
  let s = String(input ?? '').replace(/[ \t-]/g, '');
  if (/^0[xX]/.test(s)) s = s.slice(2);
  return /^[0-9a-fA-F]*$/.test(s) ? s : null;
}

/** 8 znaków hex, małe litery; null = niepoprawne. */
export function normalizeId(input) {
  const hex = cleanHex(input);
  return hex !== null && hex.length === 8 ? hex.toLowerCase() : null;
}

/** "" (bez klucza) albo 32 znaki hex, wielkie litery; null = niepoprawne. */
export function normalizeKey(input) {
  const hex = cleanHex(input);
  if (hex === null || (hex.length !== 0 && hex.length !== 32)) return null;
  return hex.toUpperCase();
}
