#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$ROOT_DIR/tmp"
APP_NAME="${PSP_APP_NAME:-psplayer}"

export PATH="$HOME/.local/bin:$PATH"

"$ROOT_DIR/scripts/psplink-host.sh" start
"$ROOT_DIR/scripts/psplink-wait-ready.sh"

cd "$BUILD_DIR"
PSPLINK_PSPSH_TIMEOUT="${PSPLINK_PSPSH_TIMEOUT:-6}" "$ROOT_DIR/scripts/psplink-send.sh" "debug ./$APP_NAME.prx"
