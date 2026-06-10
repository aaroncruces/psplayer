#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

printf 'Rebuilding and reloading psplayer in the PPSSPP wrapper...\n'
exec "$ROOT_DIR/scripts/ppsspp-run.sh"
