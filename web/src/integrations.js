// Zakładka Integracje: czyste funkcje (testowane bez przeglądarki).
import { formatNumber, t } from './i18n.js';
import { fwText } from './fwmsg.js';

const STATUS = ['off', 'connecting', 'connected'];

/** Stan połączenia z brokerem MQTT do pokazania przy nagłówku. */
export function haStatusText(ha) {
  if (ha.status === 'error') return t('integ.error', { error: fwText(ha.error) });
  return STATUS.includes(ha.status) ? t(`integ.status.${ha.status}`) : ha.status;
}

/**
 * Treść POST /api/integrations/ha. Hasło: wpisane = nowe (także po „usuń”), "" = usuń (passwordCleared), brak klucza = bez zmian.
 * Port spoza cyfr idzie jako 0, żeby firmware odpowiedział czytelnym komunikatem o porcie.
 */
export function haSavePayload(form, passwordCleared) {
  const port = String(form.port).trim();
  const out = {
    enabled: !!form.enabled,
    host: form.host.trim(),
    port: /^\d{1,5}$/.test(port) ? Number(port) : 0,
    user: form.user,
    prefix: form.prefix.trim(),
  };
  if (form.password) out.password = form.password;
  else if (passwordCleared) out.password = '';
  return out;
}

/**
 * Wartości formularza ustawień HA: zmiany użytkownika (edits), a gdzie ich nie ma – stan z urządzenia.
 * Po zapisie albo „Usuń wmbox z Home Assistant” formularz pokazuje to, co urządzenie naprawdę ma.
 */
export function haFormView(ha, edits) {
  return {
    enabled: edits.enabled ?? ha.enabled,
    host: edits.host ?? ha.host,
    port: edits.port ?? String(ha.port),
    user: edits.user ?? ha.user,
    password: edits.password ?? '',
    prefix: edits.prefix ?? ha.prefix,
  };
}

/** "4 z 14 pól". */
export function selectionSummary(fields) {
  const selected = fields.filter((f) => f.selected).length;
  return t('common.fieldsOf', { n: selected, total: fields.length }, fields.length);
}

/** Wartość pola z jednostką; brak wartości to kreska. */
export function fieldValueText(f) {
  if (f.value === null || f.value === undefined) return '–';
  if (f.kind === 'text') return String(f.value);
  const num = formatNumber(Number(f.value), { maximumFractionDigits: 3 });
  return f.unit ? `${num} ${f.unit}` : num;
}

/** Treść POST /api/integrations/ha/fields: tylko zaznaczone pola, ID encji przycięte. */
export function fieldsPayload(fields, entityIds) {
  return {
    fields: fields.filter((f) => f.selected).map((f) => ({ field: f.field, entity_id: (entityIds[f.field] ?? '').trim() })),
  };
}

const ENTITY_ID = /^sensor\.[a-z0-9]+(?:_[a-z0-9]+)*$/;

/** Te same zasady co w firmware (valid_entity_id): puste albo sensor.nazwa, najwyżej 64 znaki. */
export function entityIdError(v) {
  const s = v.trim();
  if (s === '' || (s.length <= 64 && ENTITY_ID.test(s))) return '';
  return t('integ.entityBad');
}

/** Pytanie przed usunięciem licznika; przy włączonym HA także o encjach, przy włączonym Blynku o strumieniach. */
export function meterDeleteText(meter, haEnabled, blynkEnabled = false) {
  let text = t('meters.deleteAsk', { name: meter.name || meter.id });
  if (haEnabled) text += t('meters.deleteHa');
  if (blynkEnabled) text += t('meters.deleteBlynk');
  return text;
}
