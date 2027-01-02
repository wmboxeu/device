#!/usr/bin/env bash
# Testy na hoście: uruchamiane w kontenerze ghcr.io/esphome/esphome:latest
# (projekt zamontowany w /w, cache w /cache). Wywołanie: bash tools/test-host.sh
set -euo pipefail

W=/w
C=/cache

# 1. Biblioteka wM-Bus: lokalna kopia (components/wmbus-zrodlo.md)
WMB="$W/components/wmbus_common"
# obiekty przebudowują się po każdej zmianie w kopii (także lokalnej poprawce)
SHA="$(cd "$WMB" && find . -type f \( -name "*.cpp" -o -name "*.h" \) | LC_ALL=C sort | xargs cat | sha1sum | cut -c1-16)"

# 2. Ścieżka include jak w ESPHome: esphome/components/wmbus_common/...
mkdir -p "$C/inc/esphome/components"
ln -sfn "$WMB" "$C/inc/esphome/components/wmbus_common"

STUB="-I$W/tests/host/stub"
LIBINC="-isystem $C/inc -isystem $WMB"

# 3. Obiekty wmbus_common kompilowane raz
OBJ="$C/obj/$SHA"
if [ ! -f "$OBJ/.done" ]; then
  mkdir -p "$OBJ"
  export STUB LIBINC OBJ
  ls "$WMB"/*.cpp | xargs -P "$(nproc)" -I{} sh -c \
    'f="{}"; g++ -std=gnu++20 -O1 -w $STUB $LIBINC -c "$f" -o "$OBJ/$(basename "${f%.cpp}").o"'
  touch "$OBJ/.done"
fi

# 4. Czyste źródła komponentu (te, które już istnieją) i testy
SRCS=()
for f in config json_writer detect default_keys reading_filter history history_keeper legacy_import history_views meter_engine views routes ha_fields integrations_config ha_discovery ha_history meter_catalogs blynk_config blynk_batch ha_publisher blynk_publisher ha_views blynk_views mqtt_queue mqtt_resync updates ntfy_config ntfy_texts ntfy_alerts ntfy_request ntfy_notifier ntfy_views; do
  if [ -f "$W/components/wmbox/$f.cpp" ]; then
    SRCS+=("$W/components/wmbox/$f.cpp")
  fi
done

BIN=/tmp/wmbox-host-tests
# shellcheck disable=SC2086
g++ -std=gnu++20 -O1 -Wall -Wextra $STUB -I"$W/components/wmbox" $LIBINC \
  "${SRCS[@]}" "$W"/tests/host/*.cpp "$OBJ"/*.o -o "$BIN"

# 5. Uruchomienie
"$BIN"
