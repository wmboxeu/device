#!/usr/bin/env bash
# Kompilacja firmware w obrazie ESPHome (domyślnie wmbox.yaml). Uruchamiać z Git Bash.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && (pwd -W 2>/dev/null || pwd))"
MSYS_NO_PATHCONV=1 docker run --rm -v "$ROOT":/config \
  -v wmbox-esphome-cache:/cache -v wmbox-build:/build -e ESPHOME_DATA_DIR=/build \
  ghcr.io/esphome/esphome:2026.11.1 compile "${1:-wmbox.yaml}"
