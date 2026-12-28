// Komunikaty z firmware (zawsze po polsku) → tekst w języku panelu. Nieznany komunikat zostaje bez zmian.
import { t } from './i18n.js';

const esc = (s) => s.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
// [polski tekst z {pola}, klucz tłumaczenia]; pola dopasowują dowolny tekst
const MESSAGES = [
  ['Odstęp musi być od 30 do 3600 s.', 'fw.interval'],
  ['Zły adres serwera Blynka.', 'fw.blynkHost'],
  ['Wpisz nazwę strumienia.', 'blynk.nameEnter'],
  ['Nazwa strumienia może mieć najwyżej 64 bajty.', 'blynk.nameLong'],
  ['Nazwa strumienia zawiera niedozwolone znaki.', 'blynk.nameChars'],
  ['Token Blynka ma 32 znaki: litery, cyfry, - i _.', 'fw.blynkToken32'],
  ['Podaj token Blynka.', 'fw.blynkTokenMissing'],
  ['Po zmianie serwera Blynka wpisz ponownie token.', 'fw.blynkReToken'],
  ['Nazwa „{stream}” jest już użyta: {meter} · {label}.', 'fw.streamTaken'],
  ['Nie udało się zapisać ustawień.', 'fw.saveFail'],
  ['Ustaw hasło panelu (zakładka System), żeby instalować aktualizacje.', 'fw.updNeedPw'],
  ['Wgrywanie firmware wymaga hasła panelu. Ustaw je w zakładce System.', 'fw.otaNeedPw'],
  ['Zapytanie z innej strony zostało odrzucone.', 'fw.crossOrigin'],
  ['Hasło panelu musi mieć od 6 do 64 znaków.', 'fw.pwLen'],
  ['Hasło AP musi być puste albo mieć od 8 do 63 znaków.', 'fw.apPwLen'],
  ['Zły identyfikator encji: {id}. Wpisz np. sensor.prad_energia.', 'fw.entityId'],
  ['Nieznane pole: {field}.', 'fw.unknownField'],
  ['Nie udało się zapisać historii.', 'fw.historySave'],
  ['Port musi być liczbą od 1 do 65535.', 'fw.port'],
  ['Adres brokera może mieć najwyżej 64 znaki.', 'fw.brokerLen'],
  ['Użytkownik może mieć najwyżej 64 znaki.', 'fw.userLen'],
  ['Hasło może mieć najwyżej 64 znaki.', 'fw.passLen'],
  ['Prefiks wykrywania: litery, cyfry, _, - i /, bez / na początku i na końcu, najwyżej 32 znaki.', 'fw.prefix'],
  ['Podaj adres brokera.', 'fw.brokerMissing'],
  ['Podaj sam adres brokera, bez mqtt:// i portu.', 'fw.brokerBare'],
  ['Po zmianie brokera wpisz ponownie hasło.', 'fw.haRePassword'],
  ['ID licznika musi mieć 8 znaków szesnastkowych (np. 12345678).', 'meters.badId'],
  ['Klucz AES musi mieć 32 znaki szesnastkowe albo zostać pusty.', 'meters.badKey'],
  ['Licznik o tym ID jest już dodany.', 'fw.meterExists'],
  ['Osiągnięto limit liczników ({n}).', 'fw.meterLimit'],
  ['Za mało pamięci na kolejny licznik.', 'fw.noMemory'],
  ['Nieznany sterownik: {driver}.', 'fw.unknownDriver'],
  ['Nie ma takiego licznika.', 'fw.noMeter'],
  ['Za duże zapytanie.', 'fw.tooBig'],
  ['Potwierdź kasowanie.', 'fw.confirmReset'],
  ['Urządzenie zajęte, spróbuj ponownie.', 'fw.busy'],
  ['Niepoprawne dane.', 'fw.badData'],
  ['Niedozwolona metoda.', 'fw.method'],
  ['Nie ma takiego adresu.', 'fw.noAddress'],
  ['Integracja Home Assistant jest wyłączona.', 'fw.haOff'],
  ['Brak połączenia z brokerem MQTT. Spróbuj ponownie, gdy stan to „połączono”.', 'fw.mqttDown'],
  ['Podaj nazwę sieci (do 32 znaków).', 'fw.ssidMissing'],
  ['Hasło Wi-Fi musi być puste albo mieć od 8 do 63 znaków.', 'fw.wifiPwLen'],
  ['Wi-Fi niedostępne.', 'fw.wifiNA'],
  ['Za dużo wybranych pól (najwyżej 50).', 'fw.tooManyBl'],
  ['Za dużo wybranych pól.', 'fw.tooMany'],
  ['Adres serwera ntfy: http:// albo https://, nazwa serwera, opcjonalnie port i ścieżka.', 'fw.ntfyServer'],
  ['Podaj temat ntfy.', 'fw.ntfyTopicMissing'],
  ['Temat ntfy: litery, cyfry, - i _, najwyżej 64 znaki.', 'fw.ntfyTopic'],
  ['Po zmianie serwera wpisz ponownie hasło lub token.', 'fw.ntfyRePassword'],
  ['Godziny ciszy nocnej: od 00:00 do 23:59.', 'fw.quietRange'],
  ['Początek i koniec ciszy nocnej muszą się różnić.', 'fw.quietSame'],
  ['Niepoprawne teksty powiadomień.', 'fw.ntfyTexts'],
  ['Włącz powiadomienia i zapisz ustawienia.', 'fw.ntfyOff'],
  ['Za dużo reguł (najwyżej 24).', 'fw.tooManyRules'],
  ['Wybierz licznik.', 'fw.pickMeter'],
  ['Czas bez telegramów: od 1 do 168 godzin.', 'fw.silentHours'],
  ['Podaj próg zużycia większy od zera.', 'fw.usageLimit'],
  ['Czas ciągłego zużycia: od 2 do 72 godzin.', 'fw.flowHours'],
  ['Wybierz pole.', 'fw.pickField'],
  ['Podaj dolną albo górną granicę.', 'fw.valueBound'],
  ['Dolna granica musi być mniejsza od górnej.', 'fw.valueOrder'],
  ['Godzina podsumowania: od 0 do 23.', 'fw.summaryHour'],
  ['Reguły nowego firmware i ponownego uruchomienia mogą wystąpić tylko raz.', 'fw.ruleOnce'],
  ['Priorytet musi być od 1 do 5.', 'fw.priority'],
  // przyczyny błędu połączenia (po „błąd: ”)
  ['za mało pamięci', 'fw.link.memory'],
  ['nieobsługiwane przekierowanie', 'fw.link.redirect'],
  ['nieprawidłowy token', 'fw.link.badToken'],
  ['Blynk odrzucił połączenie', 'fw.link.blynkRejected'],
  ['nieznany adres serwera', 'fw.link.unknownServer'],
  ['nieznany adres', 'fw.link.unknownHost'],
  ['odmowa połączenia', 'fw.link.refused'],
  ['brak odpowiedzi serwera', 'fw.link.noServerAnswer'],
  ['brak odpowiedzi', 'fw.link.noAnswer'],
  ['błąd połączenia szyfrowanego', 'fw.link.tls'],
  ['złe hasło lub brak uprawnień', 'fw.link.badPassword'],
  ['broker odrzucił połączenie', 'fw.link.brokerRejected'],
  ['brak połączenia z serwerem', 'fw.link.noServer'],
  ['przekroczony limit wiadomości serwera', 'fw.link.rateLimit'],
  ['serwer odrzucił wiadomość ({code})', 'fw.link.serverRejected'],
  ['błąd serwera ({code})', 'fw.link.serverError'],
].map(([text, key]) => {
  const names = [];
  const source = esc(text).replace(/\\\{(\w+)\\\}|\{(\w+)\}/g, (m, a, b) => {
    names.push(a || b);
    return '(.*)';
  });
  return { re: new RegExp(`^${source}$`, 's'), key, names };
});

/** Tłumaczy komunikat z firmware; nieznany (np. z nowszej wersji) zwraca bez zmian. */
export function fwText(msg) {
  if (typeof msg !== 'string') return msg;
  for (const { re, key, names } of MESSAGES) {
    const m = re.exec(msg);
    if (!m) continue;
    const params = {};
    names.forEach((n, i) => {
      params[n] = m[i + 1];
    });
    return t(key, names.length ? params : undefined);
  }
  return msg;
}
