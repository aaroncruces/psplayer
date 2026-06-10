#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PID_FILE="$ROOT_DIR/.psplink/usbhostfs_pc.pid"
PSPSH_PID_FILE="$ROOT_DIR/.psplink/pspsh.pid"
WATCH_PID_FILE="$ROOT_DIR/.psplink/entr.pid"
FIFO_KEEPER_PID_FILE="$ROOT_DIR/.psplink/pspsh_fifo_keeper.pid"
WATCH_SCRIPT="$ROOT_DIR/scripts/psplink-rebuild-reload.sh"

kill_pid_tree() {
	local pid="$1"
	local signal="${2:-TERM}"

	if [ -n "$pid" ] && kill -0 "$pid" 2>/dev/null; then
		pkill "-$signal" -P "$pid" 2>/dev/null || true
		kill "-$signal" "$pid" 2>/dev/null || true
	fi
}

kill_saved_pids() {
	local signal="${1:-TERM}"

	for pid_file in "$WATCH_PID_FILE" "$PSPSH_PID_FILE" "$FIFO_KEEPER_PID_FILE" "$PID_FILE"; do
		if [ -f "$pid_file" ]; then
			kill_pid_tree "$(cat "$pid_file")" "$signal"
		fi
	done
}

kill_matching_processes() {
	local signal="${1:-TERM}"

	pkill "-$signal" -f "entr .* $WATCH_SCRIPT" 2>/dev/null || true
	pkill "-$signal" -f "$WATCH_SCRIPT" 2>/dev/null || true
	pkill "-$signal" -f '(^|/)(pspsh|usbhostfs_pc)( |$)' 2>/dev/null || true
}

"$ROOT_DIR/scripts/psplink-host.sh" stop || true

kill_saved_pids TERM
kill_matching_processes TERM
sleep 0.5

kill_saved_pids KILL
kill_matching_processes KILL
rm -f "$PID_FILE" "$PSPSH_PID_FILE" "$WATCH_PID_FILE" "$FIFO_KEEPER_PID_FILE" "$ROOT_DIR/.psplink/pspsh.in"

if pgrep -f '(^|/)(pspsh|usbhostfs_pc)( |$)' >/dev/null 2>&1; then
	printf 'Some PSPLink host processes are still running:\n' >&2
	pgrep -a -f '(^|/)(pspsh|usbhostfs_pc)( |$)' >&2
	exit 1
fi

printf 'PSPLink host processes cleared.\n'
