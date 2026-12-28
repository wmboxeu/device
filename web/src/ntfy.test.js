import { describe, expect, test } from 'vitest';
import {
  MSG_KEYS,
  decimalSeparator,
  formRule,
  newRule,
  notificationTexts,
  ntfyFormView,
  ntfySavePayload,
  ntfyStatusText,
  parseNumber,
  parseTime,
  randomTopic,
  ruleForm,
  ruleSummary,
  rulesPayload,
  suggestions,
  timeText,
} from './ntfy.js';

const METERS = [
  { id: '11111111', name: 'Woda', media: 'water', main: { unit: 'm3' } },
  { id: '22222222', name: '', media: 'electricity', main: null },
];

describe('ustawienia ntfy', () => {
  const dev = {
    enabled: true, server: 'https://ntfy.sh', topic: 'dom', user: '', password_set: true, quiet: true,
    quiet_from: 1320, quiet_to: 420, status: 'connected', error: '', last_sent_age_s: null, queued: 0,
  };

  test('stan przy nagłówku', () => {
    expect(ntfyStatusText({ ...dev, enabled: false, status: 'off' })).toBe('wyłączone');
    expect(ntfyStatusText(dev)).toBe('gotowe');
    expect(ntfyStatusText({ ...dev, last_sent_age_s: 120 })).toBe('wysłano 2 min temu');
    expect(ntfyStatusText({ ...dev, status: 'connecting', queued: 2 })).toBe('w kolejce: 2');
    expect(ntfyStatusText({ ...dev, status: 'error', error: 'brak połączenia z serwerem' })).toBe('błąd: brak połączenia z serwerem');
  });

  test('formularz: zmiany użytkownika, reszta z urządzenia', () => {
    const f = ntfyFormView(dev, { topic: 'inny' });
    expect(f).toEqual({
      enabled: true, server: 'https://ntfy.sh', topic: 'inny', user: '', password: '', quiet: true,
      quietFrom: '22:00', quietTo: '07:00',
    });
  });

  test('treść zapisu: hasło tylko wpisane albo usunięte, godziny w minutach, teksty powiadomień', () => {
    const texts = { lang: 'pl', decimal: ',', texts: { test: 'x' } };
    const form = { ...ntfyFormView(dev, {}), server: ' https://ntfy.sh ', topic: ' dom ' };
    expect(ntfySavePayload(form, false, texts)).toEqual({
      enabled: true, server: 'https://ntfy.sh', topic: 'dom', user: '', quiet: true, quiet_from: 1320, quiet_to: 420,
      lang: 'pl', decimal: ',', texts: { test: 'x' },
    });
    expect(ntfySavePayload({ ...form, password: 'tk_1' }, false, texts).password).toBe('tk_1');
    expect(ntfySavePayload(form, true, texts).password).toBe('');
    expect(ntfySavePayload({ ...form, quietFrom: '25:00' }, false, texts).quiet_from).toBe(-1);  // firmware odpowie komunikatem
  });

  test('godziny ciszy', () => {
    expect(timeText(0)).toBe('00:00');
    expect(timeText(7 * 60 + 5)).toBe('07:05');
    expect(parseTime('7:30')).toBe(450);
    expect(parseTime(' 23:59 ')).toBe(1439);
    expect(parseTime('24:00')).toBe(-1);
    expect(parseTime('ab')).toBe(-1);
  });

  test('losowy temat', () => {
    let i = 0;
    const seq = () => [0, 0.5, 0.99][i++ % 3];
    expect(randomTopic(seq)).toMatch(/^wmbox-[a-z0-9]{12}$/);
    expect(randomTopic()).not.toBe(randomTopic());
  });

  test('teksty powiadomień w języku panelu: wszystkie klucze firmware', () => {
    const n = notificationTexts();
    expect(n.lang).toBe('pl');
    expect(n.decimal).toBe(',');
    expect(Object.keys(n.texts)).toEqual(MSG_KEYS);
    expect(n.texts.silent).toBe('{meter}: brak telegramów od {hours} h.');
    expect(MSG_KEYS).toHaveLength(32);
    expect(decimalSeparator('en')).toBe('.');
    expect(decimalSeparator('de')).toBe(',');
  });
});

describe('reguły', () => {
  test('liczby z przecinkiem albo kropką', () => {
    expect(parseNumber('0,5')).toBe(0.5);
    expect(parseNumber(' 12.25 ')).toBe(12.25);
    expect(parseNumber('')).toBe(null);
    expect(parseNumber('abc')).toBeNaN();
    expect(parseNumber('1,2,3')).toBeNaN();
  });

  test('nowa reguła: rozsądne wartości startowe', () => {
    expect(newRule('silent', METERS)).toMatchObject({ kind: 'silent', meter: '', hours: 12, recovery: true, enabled: true });
    expect(newRule('usage', METERS)).toMatchObject({ kind: 'usage', meter: '11111111', period: 'day', high: null });
    expect(newRule('flow', METERS)).toMatchObject({ kind: 'flow', meter: '11111111', hours: 24, priority: 5 });  // woda pierwsza
    expect(newRule('summary', METERS)).toMatchObject({ kind: 'summary', meter: '', hours: 7, priority: 2 });
    expect(newRule('boot', METERS).meter).toBe('');
  });

  test('formularz reguły tam i z powrotem', () => {
    const r = { uid: 3, kind: 'value', enabled: true, meter: '11111111', field: 'battery_v', label: 'Bateria', period: 'day',
      low: 3.05, high: null, hours: 0, priority: 4, recovery: true };
    const f = ruleForm(r);
    expect(f.low).toBe('3,05');
    expect(f.high).toBe('');
    expect(formRule(f)).toEqual({ rule: r });
    expect(formRule({ ...f, low: 'x' })).toEqual({ error: 'Wpisz liczbę.' });
    expect(formRule({ ...f, kind: 'silent', hours: '6' }).rule.hours).toBe(6);
    expect(formRule({ ...f, kind: 'silent', hours: '6h' }).rule.hours).toBe(0);  // firmware odpowie komunikatem
  });

  test('opis reguły na liście', () => {
    expect(ruleSummary({ kind: 'silent', meter: '', hours: 12 }, METERS)).toBe('Wszystkie liczniki: brak telegramów przez 12 h');
    expect(ruleSummary({ kind: 'usage', meter: '11111111', period: 'hour', high: 0.25 }, METERS))
      .toBe('Woda: zużycie (ostatnia godzina) powyżej 0,25 m³');
    expect(ruleSummary({ kind: 'flow', meter: '11111111', hours: 24 }, METERS)).toBe('Woda: zużycie bez godzinnej przerwy przez 24 h');
    expect(ruleSummary({ kind: 'alarm', meter: '22222222' }, METERS)).toBe('22222222: alarm zgłoszony przez licznik');
    expect(ruleSummary({ kind: 'value', meter: '11111111', field: 'battery_v', label: '', low: 3, high: null }, METERS))
      .toBe('Woda: battery_v poniżej 3');
    expect(ruleSummary({ kind: 'value', meter: '11111111', field: 'x', label: 'Temp.', low: 5, high: 60 }, METERS))
      .toBe('Woda: Temp. poza 5–60');
    expect(ruleSummary({ kind: 'summary', meter: '', hours: 7 }, METERS)).toBe('Wszystkie liczniki: podsumowanie codziennie o 07:00');
    expect(ruleSummary({ kind: 'boot', meter: '' }, METERS)).toBe('Ponowne uruchomienie urządzenia');
    expect(ruleSummary({ kind: 'silent', meter: '99999999', hours: 1 }, METERS)).toBe('99999999: brak telegramów przez 1 h');
  });

  test('treść zapisu reguł', () => {
    const r = newRule('silent', METERS);
    expect(rulesPayload([r])).toEqual({
      rules: [{ uid: 0, kind: 'silent', enabled: true, meter: '', field: '', label: '', period: 'day', low: null, high: null,
        hours: 12, priority: 3, recovery: true }],
    });
  });

  test('propozycje: tylko brakujące, wyciek dla wody', () => {
    const all = suggestions([], METERS);
    expect(all.map((s) => s.rule.kind)).toEqual(['silent', 'alarm', 'flow', 'boot']);
    expect(all[2].rule.meter).toBe('11111111');
    expect(all[2].label).toBe('Woda: zużycie bez godzinnej przerwy przez 24 h');
    const some = suggestions([newRule('silent', METERS), { ...newRule('flow', METERS) }], METERS);
    expect(some.map((s) => s.rule.kind)).toEqual(['alarm', 'boot']);
  });
});
