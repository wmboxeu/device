# wmbus_common i wmbus_radio: lokalna kopia

`wmbus_common` (sterowniki liczników z wmbusmeters) i `wmbus_radio` (obsługa radia) to niezmieniona kopia
z repozytorium https://github.com/SzczepanLeon/esphome-components.

- Commit: `1bf773840746e08f0a10b4f4fe0aee87bc66d3d5` (2026-12-16, „Merge pull request #501 from initdch/fix-compact5-3byte-energy”).
- Skopiowane katalogi: `components/wmbus_common`, `components/wmbus_radio` (141 plików, `git archive` z tego commita).
- Zmiany lokalne (każdą poprawkę w tych katalogach zapisz tutaj: plik, co i dlaczego, żeby nie zginęła przy aktualizacji):
  - `wmbus_common/driver_wme5.cpp`: usunięte `addDetection(MANUFACTURER_QDS, 0x07, 0x1a)`. Ta sama kombinacja jest w
    `driver_qwater.cpp`; konflikt wywołuje `error()` w statycznym inicjalizatorze, zanim istnieje logger ESPHome,
    i firmware wpada w panic „Load access fault” przy każdym starcie (19.12.2026). `wme5` dalej wybiera się po nazwie.

## Licencja

Kod sterowników pochodzi z wmbusmeters (Fredrik Öhrström i współautorzy) i ma w nagłówkach licencję
GNU GPL v3 lub nowszą. Firmware z tym kodem rozpowszechniany jako `.bin` (instalator na stronie) podlega tej licencji
tak samo jak przy pobieraniu z GitHuba: źródło musi być dostępne dla odbiorców.

## Aktualizacja

Z Git Bash, w katalogu projektu (podmień `SHA` na nowy commit):

```bash
SHA=1bf773840746e08f0a10b4f4fe0aee87bc66d3d5
rm -rf components/wmbus_common components/wmbus_radio
MSYS_NO_PATHCONV=1 docker run --rm -v "$(pwd -W)":/config --entrypoint sh ghcr.io/esphome/esphome:2026.11.1 -c \
  "git clone -q https://github.com/SzczepanLeon/esphome-components.git /tmp/r && \
   git -C /tmp/r archive $SHA components/wmbus_common components/wmbus_radio | tar -x -C /config"
```

Potem: zmiany lokalne z listy wyżej nanieść ponownie, zaktualizować commit w tym pliku, `bash tools/test-host.sh`
i `bash tools/compile.sh`.
