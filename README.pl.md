# wmbox

[English](README.md) | **Polski**

Odbiornik **wM-Bus** (liczniki wody, ciepła, prądu, gazu) na module **M5Stack Unit C6L** (ESP32-C6 + radio SX1262), oparty na [ESPHome](https://esphome.io). Jeden firmware dla wszystkich urządzeń — bez wpisanych na sztywno haseł i sieci Wi-Fi. Całą konfigurację (Wi-Fi, liczniki, integracje) ustawia się w panelu WWW.

## Funkcje

- Odbiór telegramów wM-Bus przez SX1262 i dekodowanie sterownikami z [wmbusmeters](https://github.com/wmbusmeters/wmbusmeters) (`drivers: all`).
- Panel WWW pod adresem `http://wmbox.local` (Preact, jeden plik osadzony w firmware, 29 wersji językowych): lista liczników, wykrywanie liczników w pobliżu, historia z wykresami i eksportem CSV, ustawienia Wi-Fi i systemu.
- Integracje: **Home Assistant** (MQTT discovery), **Blynk**, natywne API ESPHome.
- Powiadomienia push przez **[ntfy](https://ntfy.sh)** (ntfy.sh albo własny serwer) z konfigurowalnymi regułami: brak telegramów przez N godzin, duże zużycie (ostatnia godzina, dziś, ten miesiąc), zużycie bez godzinnej przerwy (wyciek), alarmy zgłaszane przez licznik, dowolne pole liczbowe poza zakresem (np. napięcie baterii), codzienne podsumowanie, nowy firmware i ponowne uruchomienie (np. po zaniku prądu). Cisza nocna, wiadomość testowa, treść powiadomień w języku panelu.
- Wyświetlacz OLED 64x48 z kartą każdego licznika i stroną statusu.
- Sygnalizacja: LED RGB (kolor zależny od rodzaju licznika) i opcjonalny buzzer.
- Aktualizacja firmware przez WWW (OTA `web_server`, tylko przy ustawionym haśle panelu) oraz sprawdzanie najnowszej wersji na wmbox.eu z przyciskiem **Aktualizuj** i opcjonalną aktualizacją automatyczną (panel, zakładka System).

## Sprzęt

M5Stack Unit C6L: ESP32-C6 (16 MB flash), radio SX1262 z TCXO, ekspander I/O PI4IOE5V6408, OLED SSD1306 64x48, buzzer, LED WS2812C i przycisk.

| Element | Piny |
|---|---|
| SX1262 (SPI) | MOSI G21, MISO G22, SCK G20, CS G23, BUSY G19, IRQ/DIO1 G7 |
| SX1262 NRST / ANT_SW / LNA_EN | ekspander P7 / P6 / P5 |
| PI4IOE5V6408 (I²C, 0x43) | SDA G10, SCL G8, INT G3 |
| OLED (SPI) | CS G6, DC G18, RST G15 |
| Buzzer | G11 (PWM) |
| LED RGB | G2 |
| Przycisk | ekspander P0 |

Dokumentacja modułu: <https://docs.m5stack.com/en/unit/Unit_C6L>

## Struktura repozytorium

| Ścieżka | Zawartość |
|---|---|
| [wmbox.yaml](wmbox.yaml) | konfiguracja ESPHome (piny, radio, OLED, LED, przycisk) |
| [components/wmbox/](components/wmbox) | komponent C++: silnik liczników, API WWW, historia, MQTT/HA, Blynk, ntfy |
| [components/wmbus_common/](components/wmbus_common), [components/wmbus_radio/](components/wmbus_radio) | lokalna kopia [SzczepanLeon/esphome-components](https://github.com/SzczepanLeon/esphome-components); szczegóły i lista zmian lokalnych w [components/wmbus-zrodlo.md](components/wmbus-zrodlo.md) |
| [web/](web) | źródła panelu WWW (Preact + Vite) i tłumaczenia (`web/src/locales`) |

## Pierwsze uruchomienie

1. Wgraj firmware na urządzenie (USB).
2. Urządzenie uruchomi punkt dostępowy **`wmbox`** z captive portalem — wybierz w nim swoją sieć Wi-Fi.
3. Otwórz `http://wmbox.local` (lub adres IP widoczny na stronie statusu OLED) i dodaj liczniki.
4. W Home Assistant urządzenie pojawi się do dodania przez integrację ESPHome (klucz API ustawia HA przy dodawaniu).

## Przycisk i sygnalizacja

| Akcja | Efekt |
|---|---|
| Krótkie naciśnięcie | następna karta OLED (kolejne liczniki, na końcu status) |
| Przytrzymanie 1–5 s | buzzer przy telegramie wł./wył. |
| Przytrzymanie 10–60 s | kasuje hasło panelu i hasło AP (liczniki i Wi-Fi zostają) |

Kolory LED przy telegramie dodanego licznika: zielony — prąd, niebieski — woda, pomarańczowy — ciepło, biały — inne. Niebieski przy starcie, zielony po połączeniu z Wi-Fi.

## Budowanie

### Firmware

Wymaga ESPHome (projekt budowany na obrazie ESPHome `latest`):

```bash
esphome compile wmbox.yaml
esphome run wmbox.yaml
```

Skrypty pomocnicze (`tools/compile.sh`, `tools/test-host.sh`) (Docker, z Git Bash) służą do kompilacji i testów na hoście. Oba uruchamiają się też w CI ([.github/workflows/ci.yml](.github/workflows/ci.yml)).

### Panel WWW

```bash
cd web
npm install
npm run dev      # serwer deweloperski
npm run mock     # atrapa API urządzenia
npm test         # testy (vitest)
npm run build    # build + generowanie języków
npm run embed    # osadzenie w components/wmbox/web_assets.h
```

Po zmianach w panelu wykonaj `build` i `embed`, a następnie skompiluj firmware.

## Wydawanie firmware

Wypchnięcie tagu buduje firmware i publikuje go na stronie ([.github/workflows/release.yml](.github/workflows/release.yml)):

```bash
git tag v1.2.0 && git push origin v1.2.0                  # stable
git tag v1.3.0-beta.1 && git push origin v1.3.0-beta.1    # beta
```

Workflow uruchamia testy, kompiluje firmware z numerem z tagu, dołącza pliki `.bin` do wydania na GitHubie i commituje je do repozytorium `wmboxeu/landing` (`public/firmware/stable|beta`, a plik OTA do `ota/wmbox.ota.bin` dla stable albo `ota/beta/wmbox.ota.bin` dla bety). Workflow zapisuje też `manifest.json` (wersja, md5, ścieżka OTA); urządzenie czyta `https://wmbox.eu/firmware/stable/manifest.json`, żeby poznać najnowszą wersję, więc aktualizacje pojawią się dopiero po pierwszym wydaniu zrobionym tym workflow. Plik OTA i manifest podmienia tylko wersja nie niższa od już opublikowanej w kanale, bo ESPHome proponuje urządzeniom każdą inną wersję, także starszą; niższa wersja trafia tylko do instalatora USB (workflow kończy się wtedy ostrzeżeniem). Żeby wycofać wydanie, wydaj stary kod pod nowym, wyższym numerem. Ten push uruchamia wdrożenie SFTP strony. Jednorazowo dodaj w tym repozytorium sekret `LANDING_PUSH_TOKEN` (token z uprawnieniem *Contents: read and write* do `wmboxeu/landing`).

## API HTTP

Panel korzysta z endpointów `/api/*`, m.in.: `status`, `meters`, `nearby`, `drivers`, `wifi`, `history`, `history.csv`, `integrations` (w tym `integrations/ntfy`, `integrations/ntfy/rules` i `integrations/ntfy/test`) oraz `system/*` (hasła, buzzer, restart, reset do ustawień fabrycznych). Hasło panelu (digest, użytkownik `admin`) ustawia się w panelu; brak hasła oznacza brak logowania.

## Licencja

Projekt jest udostępniany na licencji **GNU GPL v3** — zobacz [LICENSE](LICENSE). Sterowniki liczników pochodzą z wmbusmeters (GPL v3 lub nowsza), więc firmware rozpowszechniany jako `.bin` wymaga udostępnienia źródeł. Pełne źródła projektu są dostępne pod adresem <https://github.com/wmboxeu/device>; zmiany w dołączonym kodzie zewnętrznym opisuje [components/wmbus-zrodlo.md](components/wmbus-zrodlo.md).
