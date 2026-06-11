#!/usr/bin/env bash
# Purpose:
#   Rebuild the PRX and send a launch command into the existing managed pspsh
#   session.
#
# Usage:
#   ./scripts/psplink-rebuild-reload.sh
#   PSPLINK_SKIP_BUILD=1 ./scripts/psplink-rebuild-reload.sh
#
# Used by:
#   .vscode/tasks.json -> "PSPLink: reload psplayer"
#
# Environment:
#   PSP_APP_NAME          PRX basename; defaults to psplayer.
#   PSPLINK_FIFO          Override the pspsh input FIFO path.
#   PSPLINK_SKIP_BUILD    Set to 1 to skip ./pspdev.sh make all.
#   PSPLAYER_SKIP_THEME_PREPARE
#                         Set to 1 to skip generated theme assets.
#
# State:
#   Writes one command to .psplink/pspsh.in by default.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
FIFO="${PSPLINK_FIFO:-$ROOT_DIR/.psplink/pspsh.in}"
APP_NAME="${PSP_APP_NAME:-psplayer}"

cd "$ROOT_DIR"
# Rebuild by default so reload launches the current source.
if [ "${PSPLINK_SKIP_BUILD:-0}" = "1" ]; then
	printf '[psplink-session] skipping rebuild because PSPLINK_SKIP_BUILD=1\n'
else
	if [ "${PSPLAYER_SKIP_THEME_PREPARE:-0}" != "1" ]; then
		./scripts/prepare-theme-assets.sh
	fi
	./pspdev.sh make all
fi

# The managed session owns the FIFO; without it there is no pspsh to reload.
if [ ! -p "$FIFO" ]; then
	printf 'PSPLink command pipe is not available: %s\n' "$FIFO" >&2
	exit 1
fi

# pspsh is already in host0:/, so launching the PRX is enough.
printf './%s.prx\n' "$APP_NAME" >"$FIFO"
