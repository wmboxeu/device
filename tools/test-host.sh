#!/usr/bin/env bash
# Testy logiki wmbox na komputerze (g++ z obrazu ESPHome). Uruchamiać z Git Bash.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && (pwd -W 2>/dev/null || pwd))"
MSYS_NO_PATHCONV=1 docker run --rm -v "$ROOT":/w -v wmbox-hosttest:/cache \
  --entrypoint bash ghcr.io/esphome/esphome:2026.11.1 /w/tests/host/run.sh
