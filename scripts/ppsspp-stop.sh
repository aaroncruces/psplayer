#!/usr/bin/env bash
# Purpose:
#   Stop the PPSSPP process and its Xephyr wrapper, then clear PPSSPP state
#   files for this repo.
#
# Usage:
#   ./scripts/ppsspp-stop.sh
#
# Used by:
#   .vscode/tasks.json          -> "PPSSPP: stop"
#   scripts/ppsspp-run.sh       -> optional hold-mode stop-all cleanup
#
# Environment:
#   PSPLAYER_PPSSPP_DISPLAY     Xephyr display name; defaults to :99.
#   PSPLAYER_PPSSPP_WINDOW_ID   Human-readable wrapper id for status output.
#
# State:
#   Reads and removes .ppsspp/*.pid, .ppsspp/*.pgid, .ppsspp/display,
#   and .ppsspp/window-id.
set -euo pipefail

# Runtime state paths must match scripts/ppsspp-run.sh.
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
STATE_DIR="$ROOT_DIR/.ppsspp"
WINDOW_ID="${PSPLAYER_PPSSPP_WINDOW_ID:-psplayer-ppsspp}"
DISPLAY_NAME="${PSPLAYER_PPSSPP_DISPLAY:-:99}"
XEPHYR_PID_FILE="$STATE_DIR/xephyr.pid"
XEPHYR_PGID_FILE="$STATE_DIR/xephyr.pgid"
PPSSPP_PID_FILE="$STATE_DIR/ppsspp.pid"
PPSSPP_PGID_FILE="$STATE_DIR/ppsspp.pgid"

# Stop a saved process group first, then the saved leader pid. This handles
# PPSSPP and Xephyr children even when they outlive the original shell command.
kill_group() {
	local name="$1"
	local pid_file="$2"
	local pgid_file="$3"
	local pgid=""
	local pid=""

	if [ -f "$pid_file" ]; then
		pid="$(cat "$pid_file")"
	fi
	if [ -f "$pgid_file" ]; then
		pgid="$(cat "$pgid_file")"
	fi
	if [ -z "$pgid" ]; then
		pgid="$pid"
	fi
	if [ -z "$pid" ]; then
		return 0
	fi

	if kill -0 "$pid" 2>/dev/null || kill -0 "-$pgid" 2>/dev/null; then
		printf 'Stopping %s, pid %s, pgid %s...\n' "$name" "$pid" "$pgid"
		kill -TERM "-$pgid" 2>/dev/null || true
		kill "$pid" 2>/dev/null || true
	fi

	# Wait briefly for a clean shutdown before escalating to SIGKILL.
	for _ in 1 2 3 4 5 6 7 8 9 10; do
		if ! kill -0 "$pid" 2>/dev/null && ! kill -0 "-$pgid" 2>/dev/null; then
			rm -f "$pid_file" "$pgid_file"
			return 0
		fi
		sleep 0.2
	done

	printf '%s did not exit; forcing it.\n' "$name"
	kill -KILL "-$pgid" 2>/dev/null || true
	kill -KILL "$pid" 2>/dev/null || true
	rm -f "$pid_file" "$pgid_file"
}

mkdir -p "$STATE_DIR"

# Prefer pid-file cleanup, then fall back to matching known command lines.
kill_group "PPSSPP" "$PPSSPP_PID_FILE" "$PPSSPP_PGID_FILE"
kill_group "Xephyr wrapper" "$XEPHYR_PID_FILE" "$XEPHYR_PGID_FILE"

pkill -TERM -f "Xephyr ${DISPLAY_NAME}" 2>/dev/null || true
pkill -TERM -f "PPSSPP.*${ROOT_DIR}/release/EBOOT.PBP" 2>/dev/null || true

# Remove stale state so the next run starts from a clean wrapper decision.
rm -f \
	"$PPSSPP_PID_FILE" \
	"$PPSSPP_PGID_FILE" \
	"$XEPHYR_PID_FILE" \
	"$XEPHYR_PGID_FILE" \
	"$STATE_DIR/display" \
	"$STATE_DIR/window-id"

printf 'PPSSPP Xephyr wrapper stopped: %s on %s\n' "$WINDOW_ID" "$DISPLAY_NAME"
