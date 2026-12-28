# wmbox

**English** | [Polski](README.pl.md)

A **wM-Bus** receiver (water, heat, electricity and gas meters) built on the **M5Stack Unit C6L** module (ESP32-C6 + SX1262 radio) and based on [ESPHome](https://esphome.io). One firmware image for every device, with no hard-coded passwords or Wi-Fi credentials. All configuration (Wi-Fi, meters, integrations) is done in the web panel.

## Features

- Receives wM-Bus telegrams through the SX1262 and decodes them with the [wmbusmeters](https://github.com/wmbusmeters/wmbusmeters) drivers (`drivers: all`).
- Web panel at `http://wmbox.local` (Preact, a single file embedded in the firmware, 29 languages): meter list, discovery of nearby meters, history with charts and CSV export, Wi-Fi and system settings.
- Integrations: **Home Assistant** (MQTT discovery), **Blynk**, native ESPHome API.
- Push notifications through **[ntfy](https://ntfy.sh)** (ntfy.sh or your own server) with configurable rules: no telegrams for N hours, high consumption (last hour, today, this month), continuous consumption without a one-hour break (leak), alarms reported by the meter, any numeric field out of range (e.g. battery voltage), a daily summary, new firmware and device restarts (e.g. after a power cut). Quiet hours, a test message, notification texts in the panel language.
- 64x48 OLED display with a card for each meter and a status page.
- Indication: RGB LED (colour depends on meter type) and an optional buzzer.
- Firmware updates over the web (OTA via `web_server`, only with a panel password set), plus a check against wmbox.eu with an **Update** button and an optional automatic update (panel, System tab).

## Hardware

M5Stack Unit C6L: ESP32-C6 (16 MB flash), SX1262 radio with TCXO, PI4IOE5V6408 I/O expander, SSD1306 64x48 OLED, buzzer, WS2812C LED and a button.

| Part | Pins |
|---|---|
| SX1262 (SPI) | MOSI G21, MISO G22, SCK G20, CS G23, BUSY G19, IRQ/DIO1 G7 |
| SX1262 NRST / ANT_SW / LNA_EN | expander P7 / P6 / P5 |
| PI4IOE5V6408 (I²C, 0x43) | SDA G10, SCL G8, INT G3 |
| OLED (SPI) | CS G6, DC G18, RST G15 |
| Buzzer | G11 (PWM) |
| RGB LED | G2 |
| Button | expander P0 |

Module documentation: <https://docs.m5stack.com/en/unit/Unit_C6L>

## Repository layout

| Path | Contents |
|---|---|
| [wmbox.yaml](wmbox.yaml) | ESPHome configuration (pins, radio, OLED, LED, button) |
| [components/wmbox/](components/wmbox) | C++ component: meter engine, web API, history, MQTT/HA, Blynk, ntfy |
| [components/wmbus_common/](components/wmbus_common), [components/wmbus_radio/](components/wmbus_radio) | local copy of [SzczepanLeon/esphome-components](https://github.com/SzczepanLeon/esphome-components); details and local changes in [components/wmbus-zrodlo.md](components/wmbus-zrodlo.md) |
| [web/](web) | web panel sources (Preact + Vite) and translations (`web/src/locales`) |

## First start

1. Flash the firmware to the device over USB.
2. The device starts an access point named **`wmbox`** with a captive portal. Pick your Wi-Fi network there.
3. Open `http://wmbox.local` (or the IP address shown on the OLED status page) and add your meters.
4. In Home Assistant the device shows up to be added through the ESPHome integration (HA sets the API key when you add it).

## Button and indication

| Action | Effect |
|---|---|
| Short press | next OLED card (meters in turn, status page last) |
| Hold 1–5 s | buzzer on telegram on/off |
| Hold 10–60 s | clears the panel password and the AP password (meters and Wi-Fi are kept) |

LED colours on a telegram from a configured meter: green for electricity, blue for water, orange for heat, white for anything else. The LED is blue at boot and green once Wi-Fi is connected.

## Building

### Firmware

Requires ESPHome (the project is built with the `latest` ESPHome image):

```bash
esphome compile wmbox.yaml
esphome run wmbox.yaml
```

The helper scripts `tools/compile.sh` and `tools/test-host.sh` (Docker, run from Git Bash) compile the firmware and run the host-side tests. Both also run in CI ([.github/workflows/ci.yml](.github/workflows/ci.yml)).

### Web panel

```bash
cd web
npm install
npm run dev      # development server
npm run mock     # mock device API
npm test         # tests (vitest)
npm run build    # build + language generation
npm run embed    # embed into components/wmbox/web_assets.h
```

After changing the panel, run `build` and `embed`, then rebuild the firmware.

## Releasing firmware

Pushing a tag builds the firmware and publishes it to the website ([.github/workflows/release.yml](.github/workflows/release.yml)):

```bash
git tag v1.2.0 && git push origin v1.2.0          # stable
git tag v1.3.0-beta.1 && git push origin v1.3.0-beta.1   # beta
```

The workflow runs the host tests, compiles with the tag as the firmware version, attaches the `.bin` files to a GitHub release and commits them to the `wmboxeu/landing` repository (`public/firmware/stable|beta`, and the OTA file to `ota/wmbox.ota.bin` for stable or `ota/beta/wmbox.ota.bin` for beta). The workflow also writes `manifest.json` (version, md5, OTA path) next to the firmware; the device reads `https://wmbox.eu/firmware/stable/manifest.json` to learn the latest version, so updates appear only after the first release made with this workflow. Only a version not lower than the one already published in the channel replaces the OTA file and the manifest, because ESPHome offers devices any other version, an older one too; a lower version goes only to the USB installer (the workflow then ends with a warning). To roll back a release, release the old code under a new, higher number. That push starts the landing site's own SFTP deploy. One-time setup: add the secret `LANDING_PUSH_TOKEN` (fine-grained token with *Contents: read and write* on `wmboxeu/landing`) to this repository.

## HTTP API

The panel uses the `/api/*` endpoints, including `status`, `meters`, `nearby`, `drivers`, `wifi`, `history`, `history.csv`, `integrations` (including `integrations/ntfy`, `integrations/ntfy/rules` and `integrations/ntfy/test`) and `system/*` (passwords, buzzer, restart, factory reset). The panel password (digest auth, user `admin`) is set in the panel; with no password set, no login is required.

## License

Released under the **GNU GPL v3**, see [LICENSE](LICENSE). The meter drivers come from wmbusmeters (GPL v3 or later), so firmware distributed as a `.bin` requires the source to be made available. The complete corresponding source of this project is available at <https://github.com/wmboxeu/device>; changes to the bundled third-party code are listed in [components/wmbus-zrodlo.md](components/wmbus-zrodlo.md).
