import { describe, expect, test } from 'vitest';
import { renderToString } from 'preact-render-to-string';
import { LanguageSwitch, PasswordBanner, TABS, TopBar } from './App.jsx';
import { LANGUAGES } from './i18n.js';
import { ErrorText, Notice } from './ui.jsx';
import { MeterReading } from './tabs/Readings.jsx';
import { DriverField, MeterRow, NearbyTable } from './tabs/Meters.jsx';
import { HistoryTable } from './tabs/History.jsx';
import { HaFieldList, HaSettings } from './tabs/Integrations.jsx';
import { BlynkFieldList, BlynkSettings, BlynkStreams } from './tabs/Blynk.jsx';
import { NtfyRules, NtfySettings } from './tabs/Ntfy.jsx';
import { h } from './history.fixture.js';

const okMeter = {
  id: '20202020', name: 'Prąd', driver: 'auto', detected: 'amiplus', driver_in_use: 'amiplus', key_set: true,
  status: 'ok', media: 'electricity', main: { name: 'total_energy_consumption_kwh', value: 15694.05, unit: 'kwh' },
  rssi: -71, age_s: 42, telegrams: 318, hint: '', analyze_hex: '',
  fields: { total_energy_consumption_kwh: 15694.05, current_power_consumption_kw: 0.412 },
};

const text = (html) => html.replace(/<[^>]+>/g, '');

describe('Odczyty', () => {
  test('karta licznika: nazwa, cyfry liczydła, jednostka, wiek', () => {
    const html = renderToString(<MeterReading meter={okMeter} />);
    expect(text(html)).toContain('Prąd');
    expect(text(html)).toContain('15694');
    expect(text(html)).toContain('05');
    expect(text(html)).toContain('kWh');
    expect(text(html)).toContain('przed chwilą');
    expect(text(html)).toContain('current_power_consumption_kw');
  });

  test('licznik bez odczytu pokazuje stan zamiast liczydła', () => {
    const html = renderToString(<MeterReading meter={{ ...okMeter, name: '', status: 'decrypt_error', main: null, fields: null }} />);
    expect(text(html)).toContain('20202020');
    expect(text(html)).toContain('zły klucz AES');
  });
});

describe('Liczniki', () => {
  test('nierozpoznany licznik: komunikat i link do analizy telegramu', () => {
    const m = { ...okMeter, status: 'unknown_driver', main: null, hint: 'ELG / electricity / v.66', analyze_hex: '4E44AB' };
    const html = renderToString(<MeterRow meter={m} onEdit={() => {}} onDelete={() => {}} />);
    expect(text(html)).toContain('nie rozpoznano – wybierz sterownik w Zaawansowanych');
    expect(text(html)).toContain('ELG / electricity / v.66');
    expect(html).toContain('href="https://wmbusmeters.org/analyze/4E44AB"');
  });

  test('wiersz licznika nie pokazuje klucza, tylko czy jest ustawiony', () => {
    const html = renderToString(<MeterRow meter={okMeter} onEdit={() => {}} onDelete={() => {}} />);
    expect(text(html)).toContain('klucz AES ustawiony');
    expect(text(html)).toContain('automatycznie (amiplus)');
  });

  test('wykryte w pobliżu: dodane oznaczone, pozostałe z przyciskiem Dodaj', () => {
    const entries = [
      { id: '20202020', mfct: 'ELG', media: 'electricity', version: 66, rssi: -71, age_s: 5, count: 3, suggested: 'amiplus', encrypted: true, configured: true },
      { id: '87654321', mfct: 'APA', media: 'water', version: 5, rssi: -84, age_s: 90, count: 1, suggested: '', encrypted: false, configured: false },
    ];
    const html = renderToString(<NearbyTable entries={entries} onAdd={() => {}} />);
    expect(text(html)).toContain('dodany');
    expect(html.match(/<button[^>]*><svg[^>]*lucide-plus[\s\S]*?<\/svg>Dodaj<\/button>/g)).toHaveLength(1);
    expect(text(html)).toContain('zaszyfrowany');
    expect(text(html)).toContain('woda');
  });
});

describe('Sterownik w Zaawansowanych', () => {
  const field = (props) => renderToString(<DriverField value="auto" drivers={null} error="" onChange={() => {}} {...props} />);

  test('lista sterowników, automatycznie jako pierwsza i domyślna', () => {
    const html = field({ drivers: ['amiplus', 'apator162'] });
    const options = html.match(/<option[^>]*>[^<]*<\/option>/g);
    expect(options).toHaveLength(3);
    expect(options[0]).toContain('automatycznie');
    expect(options[0]).toContain('selected');
    expect(text(html)).toContain('amiplus');
    expect(text(html)).toContain('Zmień tylko wtedy, gdy licznik nie został rozpoznany.');
  });

  test('lista jeszcze się wczytuje', () => {
    expect(text(field({}))).toContain('Wczytywanie listy sterowników…');
  });

  test('lista się nie wczytała: komunikat zamiast pustej listy', () => {
    expect(text(field({ error: 'Brak połączenia z urządzeniem.' }))).toContain(
      'Nie udało się wczytać listy sterowników. Ponawiam co kilka sekund.',
    );
  });

  test('wybrany sterownik widać, nawet gdy lista się nie wczytała', () => {
    const html = field({ value: 'apator162' });
    expect(html).toMatch(/<option[^>]*value="apator162"[^>]*selected|<option[^>]*selected[^>]*value="apator162"/);
  });
});

describe('Odrzucone odczyty', () => {
  test('licznik pokazuje liczbę odrzuconych odczytów tylko, gdy są', () => {
    const some = renderToString(<MeterRow meter={{ ...okMeter, rejected: 3 }} onEdit={() => {}} onDelete={() => {}} />);
    expect(text(some)).toContain('odrzucone odczyty: 3');
    const none = renderToString(<MeterRow meter={{ ...okMeter, rejected: 0 }} onEdit={() => {}} onDelete={() => {}} />);
    expect(text(none)).not.toContain('odrzucone');
  });
});

describe('Historia', () => {
  test('tabela: dziś, przerwa, brak odczytu, wymiana, zużycie', () => {
    const html = text(renderToString(<HistoryTable history={h} months={false} />));
    expect(html).toContain('dziś (do teraz)');
    expect(html).toContain('za 3 dni');
    expect(html).toContain('brak odczytu');
    expect(html).toContain('wymiana licznika?');
    expect(html).toContain('30,00');
  });
});

describe('Baner hasła', () => {
  test('bez hasła: link do Systemu', () => {
    const html = renderToString(<PasswordBanner status={{ password_set: false }} />);
    expect(text(html)).toContain('Ustaw hasło panelu');
    expect(html).toContain('href="#system"');
  });

  test('z hasłem albo przed odczytem stanu: nic', () => {
    expect(renderToString(<PasswordBanner status={{ password_set: true }} />)).toBe('');
    expect(renderToString(<PasswordBanner status={null} />)).toBe('');
  });
});

describe('Nagłówek', () => {
  const tabs = TABS;
  const historia = tabs[1];

  test('logo, nazwa i przycisk menu z bieżącą sekcją; zamknięte menu jest ukryte', () => {
    const html = renderToString(<TopBar tabs={tabs} current={historia} />);
    expect(html).toMatch(/<svg class="mark"[^>]*aria-hidden="true"/);
    expect(text(html)).toContain('wmbox');
    expect(html).toMatch(/<button[^>]*aria-expanded="false"[^>]*aria-controls="menu"/);
    expect(html).toMatch(/<nav id="menu"[^>]*hidden/);
    expect(text(html)).toContain('Historia – menu sekcji');
  });

  test('otwarte menu: wszystkie sekcje, bieżąca oznaczona', () => {
    const html = renderToString(<TopBar tabs={tabs} current={historia} open />);
    expect(html).toMatch(/aria-expanded="true"/);
    expect(html).not.toMatch(/<nav id="menu"[^>]*hidden/);
    for (const t of tabs) expect(html).toContain(`href="#${t.id}"`);
    expect(html).toMatch(/<a href="#historia" aria-current="page"><svg[^>]*class="lucide[^"]*"[^>]*aria-hidden="true"[\s\S]*?<\/svg>Historia<\/a>/);
    expect(html.match(/aria-current="page"/g)).toHaveLength(1);
    // każda pozycja menu ma piktogram; przycisk ma ikonę menu, a po otwarciu krzyżyk
    expect(html.match(/<li><a [^>]*><svg/g)).toHaveLength(tabs.length);
    expect(html).toMatch(/lucide-x/);
    expect(renderToString(<TopBar tabs={tabs} current={historia} />)).toMatch(/lucide-menu/);
  });
});

describe('Wybór języka', () => {
  test('ikona języków z listą wszystkich języków, bieżący zaznaczony, nazwy własne', () => {
    const html = renderToString(<LanguageSwitch />);
    expect(html).toMatch(/lucide-languages/);
    expect(text(html)).toContain('Język');
    expect(html.match(/<option /g)).toHaveLength(LANGUAGES.length);
    expect(html).toMatch(/<option (?=[^>]*selected)[^>]*value="pl"/);
    for (const name of ['Polski', 'English', 'Deutsch', 'Ελληνικά', 'Български', 'Gaeilge']) expect(html).toContain(name);
  });

  test('nagłówek zawiera przełącznik języka obok przycisku menu', () => {
    expect(renderToString(<TopBar tabs={TABS} current={TABS[0]} />)).toMatch(/class="lang"/);
  });
});

describe('Piktogramy', () => {
  test('komunikaty: błąd i potwierdzenie z ikoną, role bez zmian', () => {
    const html = renderToString(
      <>
        <ErrorText alert>Zły klucz.</ErrorText>
        <Notice>Zapisano.</Notice>
      </>,
    );
    expect(html).toMatch(/<p class="error" role="alert"><svg[^>]*lucide-circle-alert/);
    expect(html).toMatch(/<p class="notice" role="status"><svg[^>]*lucide-circle-check/);
    expect(text(html)).toBe('Zły klucz.Zapisano.');
  });

  test('karta odczytu: ikona rodzaju licznika (prąd)', () => {
    const html = renderToString(<MeterReading meter={okMeter} />);
    expect(html).toMatch(/<h2><svg[^>]*lucide-zap[^"]*media-icon/);
  });
});

describe('Integracje', () => {
  const haFields = [
    { field: 'total_energy_consumption_kwh', label: 'Energia pobrana', value: 15694.05, unit: 'kWh', kind: 'number', selected: true, entity_id: '', group: 'meter' },
    { field: 'voltage_at_phase_1_v', label: 'Napięcie L1', value: 236, unit: 'V', kind: 'number', selected: true, entity_id: '', group: 'meter' },
    { field: 'status', label: 'Stan', value: 'OK', unit: '', kind: 'text', selected: false, entity_id: '', group: 'meter' },
    { field: 'history_today', label: 'Dziś', value: 2.5, unit: 'kWh', kind: 'number', selected: false, entity_id: '', group: 'history' },
  ];

  test('lista pól licznika: etykieta, wartość, nazwa techniczna, historia, zwinięte ID encji', () => {
    const html = renderToString(<HaFieldList meter={{ id: '20202020', name: 'Prąd' }} fields={haFields} onSaved={() => {}} />);
    expect(text(html)).toContain('Prąd · 20202020');
    expect(text(html)).toContain('Energia pobrana');
    expect(text(html)).toContain('15\u00a0694,05 kWh');
    expect(text(html)).toContain('total_energy_consumption_kwh');
    expect(text(html)).toContain('Z historii wmbox');
    expect(text(html)).toContain('2 z 4 pól');
    const details = html.match(/<details[^>]*>(?:(?!<\/details>)[\s\S])*ID encji w HA[\s\S]*?<\/details>/g) ?? [];
    const entity = details.find((d) => d.includes('Działa tylko przy pierwszym dodaniu encji do HA. Usuń najpierw starą encję w HA.'));
    expect(entity).toBeTruthy();
    expect(entity).not.toMatch(/<details[^>]*\sopen/);
  });

  test('licznik bez telegramu: czekam na pierwszy telegram', () => {
    const html = renderToString(<HaFieldList meter={{ id: '11223344', name: '' }} fields={[]} onSaved={() => {}} />);
    expect(text(html)).toContain('Czekam na pierwszy telegram od tego licznika.');
  });

  test('ustawienia HA: hasło ustawione albo brak, pole hasła zawsze puste', () => {
    const ha = { enabled: true, host: 'ha.local', port: 1883, user: 'mqtt', password_set: true, prefix: 'homeassistant',
      status: 'connected', error: '', status_age_s: 5, dropped: 0 };
    const set = renderToString(<HaSettings ha={ha} onSaved={() => {}} />);
    expect(text(set)).toContain('ustawione');
    expect(text(set)).toContain('usuń');
    // pusty atrybut renderer zapisuje jako samo „value” (w HTML to value="")
    expect(set).toMatch(/<input[^>]*type="password"[^>]*\svalue(=""|(?=[\s/>]))/);
    const none = renderToString(<HaSettings ha={{ ...ha, password_set: false }} onSaved={() => {}} />);
    expect(text(none)).toContain('brak');
  });
});

describe('Blynk', () => {
  const blynk = {
    enabled: true, server: 'blynk.cloud', interval_s: 60, token_set: true, status: 'connected', error: '', status_age_s: 5,
    last_send_age_s: 12, parts: 1, msgs_month: 43200, sent: 3, dropped: 0, diag: '', token_conflict: false,
  };
  const blFields = [
    { field: 'total_energy_consumption_kwh', label: 'Energia pobrana', value: 15694.05, unit: 'kWh', kind: 'number', stream: 'Energia pobrana', group: 'meter' },
    { field: 'voltage_at_phase_1_v', label: 'Napięcie L1', value: 236, unit: 'V', kind: 'number', stream: null, group: 'meter' },
  ];

  test('ustawienia: token ustawiony z przyciskiem usuń, pole tokenu zawsze puste', () => {
    const html = renderToString(<BlynkSettings blynk={blynk} onSaved={() => {}} />);
    expect(text(html)).toContain('online w Blynku');
    expect(text(html)).toContain('ustawiony');
    expect(text(html)).toContain('usuń');
    expect(text(html)).toContain('ok. 43 tys. wiadomości miesięcznie');
    expect(text(html)).toContain('Zaawansowane (serwer: blynk.cloud)');
    expect(html).toMatch(/<input[^>]*type="password"[^>]*\svalue(=""|(?=[\s/>]))/);
    const none = renderToString(<BlynkSettings blynk={{ ...blynk, token_set: false }} onSaved={() => {}} />);
    expect(text(none)).toContain('brak');
  });

  test('komunikat diag z serwera Blynka', () => {
    const html = renderToString(<BlynkSettings blynk={{ ...blynk, diag: 'unknown datastream' }} onSaved={() => {}} />);
    expect(text(html)).toContain('Komunikat Blynka: unknown datastream');
  });

  test('podpowiedź o drugim urządzeniu z tym samym tokenem', () => {
    const html = renderToString(<BlynkSettings blynk={{ ...blynk, token_conflict: true }} onSaved={() => {}} />);
    expect(text(html)).toContain('Czy ten token nie jest używany w innym urządzeniu?');
  });

  test('ostrzeżenie o limicie planu Free tylko ponad limit', () => {
    const over = renderToString(<BlynkSettings blynk={{ ...blynk, parts: 3, msgs_month: 129600 }} onSaved={() => {}} />);
    expect(text(over)).toContain('Przekroczy limit planu Free Blynka.');
    expect(text(renderToString(<BlynkSettings blynk={blynk} onSaved={() => {}} />))).not.toContain('Przekroczy limit');
  });

  test('lista pól licznika: strumień pod zaznaczonym polem, podsumowanie, czekanie na telegram', () => {
    const html = renderToString(
      <BlynkFieldList meter={{ id: '20202020', name: 'Prąd' }} fields={blFields} takenKeys={new Set()} onSaved={() => {}} />,
    );
    expect(text(html)).toContain('Prąd · 20202020');
    expect(text(html)).toContain('Strumień');
    expect(html).toMatch(/<input[^>]*value="Energia pobrana"/);
    expect(text(html)).toContain('1 z 2 pól');
    const empty = renderToString(
      <BlynkFieldList meter={{ id: '11223344', name: '' }} fields={[]} takenKeys={new Set()} onSaved={() => {}} />,
    );
    expect(text(empty)).toContain('Czekam na pierwszy telegram od tego licznika.');
  });

  test('lista strumieni do utworzenia w Blynku', () => {
    const meters = [
      { id: '20202020', name: 'Prąd', fields: blFields },
      { id: '61070071', name: 'Woda', fields: [{ field: 'total_m3', label: 'Stan licznika', value: 1, unit: 'm³', kind: 'number', stream: 'Woda Stan licznika', group: 'meter' }] },
    ];
    const html = renderToString(<BlynkStreams meters={meters} />);
    expect(text(html)).toContain('Strumienie do utworzenia w Blynku (2)');
    expect(text(html)).toContain('Nazwy w Blynku muszą być identyczne jak tutaj.');
    expect(text(html)).toContain('np. V1');
  });
});

describe('Powiadomienia ntfy', () => {
  const ntfy = {
    enabled: true, server: 'https://ntfy.sh', topic: 'wmbox-dom', user: '', password_set: true, quiet: true,
    quiet_from: 1320, quiet_to: 420, lang: 'pl', status: 'connected', error: '', last_sent_age_s: 30, sent: 4, queued: 0,
    dropped: 0, max_rules: 24, rules: [],
  };
  const meters = [{ id: '11111111', name: 'Woda', media: 'water', main: { unit: 'm3' } }];

  test('ustawienia: temat, token tylko jako „ustawione”, cisza nocna, przycisk testu', () => {
    const html = renderToString(<NtfySettings ntfy={ntfy} onSaved={() => {}} />);
    expect(html).toContain('value="wmbox-dom"');
    expect(text(html)).toContain('wysłano przed chwilą');
    expect(text(html)).toContain('ustawione');
    expect(html).toContain('value="22:00"');
    expect(text(html)).toContain('Wyślij test');
  });

  test('ustawienia w innym języku niż powiadomienia: podpowiedź', () => {
    const html = renderToString(<NtfySettings ntfy={{ ...ntfy, lang: 'en' }} onSaved={() => {}} />);
    expect(text(html)).toContain('English');
  });

  test('reguły: opis, wyłączona wyszarzona, propozycje tylko brakujących', () => {
    const rules = [
      { uid: 1, kind: 'flow', enabled: true, meter: '11111111', field: '', label: '', period: 'day', low: null, high: null,
        hours: 24, priority: 5, recovery: true },
      { uid: 2, kind: 'silent', enabled: false, meter: '', field: '', label: '', period: 'day', low: null, high: null,
        hours: 12, priority: 3, recovery: true },
    ];
    const html = renderToString(<NtfyRules ntfy={{ ...ntfy, rules }} meters={meters} onSaved={() => {}} />);
    expect(text(html)).toContain('Woda: zużycie bez godzinnej przerwy przez 24 h');
    expect(text(html)).toContain('pilny');
    expect(html).toContain('class="off"');
    expect(text(html)).toContain('Propozycje');
    expect(text(html)).toContain('Wszystkie liczniki: alarm zgłoszony przez licznik');
    expect(text(html).split('Wszystkie liczniki: brak telegramów przez 12 h')).toHaveLength(2);  // tylko na liście, nie w propozycjach
  });

  test('wyłączone powiadomienia i brak reguł', () => {
    const html = renderToString(<NtfyRules ntfy={{ ...ntfy, enabled: false }} meters={meters} onSaved={() => {}} />);
    expect(text(html)).toContain('reguły zadziałają po ich włączeniu');
    expect(text(html)).toContain('Brak reguł');
  });
});
