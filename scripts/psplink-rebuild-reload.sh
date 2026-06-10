#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
FIFO="${PSPLINK_FIFO:-$ROOT_DIR/.psplink/pspsh.in}"
APP_NAME="${PSP_APP_NAME:-psplayer}"

cd "$ROOT_DIR"
if [ "${PSPLINK_SKIP_BUILD:-0}" = "1" ]; then
	printf '[psplink-session] skipping rebuild because PSPLINK_SKIP_BUILD=1\n'
else
	./pspdev.sh make all
fi

if [ ! -p "$FIFO" ]; then
	printf 'PSPLink command pipe is not available: %s\n' "$FIFO" >&2
	exit 1
fi

printf './%s.prx\n' "$APP_NAME" >"$FIFO"
