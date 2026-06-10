#!/usr/bin/env bash
# Purpose:
#   Stop PSPLink host-side processes started by this repo and remove stale
#   session state.
#
# Usage:
#   ./scripts/psplink-clean.sh
#
# Used by:
#   .vscode/tasks.json          -> "PSPLink: stop"
#   scripts/psplink-session.sh  -> startup cleanup and exit trap
#
# Environment:
#   None directly. scripts/psplink-host.sh may honor its own PSPLINK_* values.
#
# State:
#   Reads/removes .psplink/*.pid and .psplink/pspsh.in.
set -euo pipefail

# State files produced by the managed PSPLink session.
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PID_FILE="$ROOT_DIR/.psplink/usbhostfs_pc.pid"
PSPSH_PID_FILE="$ROOT_DIR/.psplink/pspsh.pid"
WATCH_PID_FILE="$ROOT_DIR/.psplink/entr.pid"
FIFO_KEEPER_PID_FILE="$ROOT_DIR/.psplink/pspsh_fifo_keeper.pid"
WATCH_SCRIPT="$ROOT_DIR/scripts/psplink-rebuild-reload.sh"

# Kill a process and its direct children using the requested signal.
kill_pid_tree() {
	local pid="$1"
	local signal="${2:-TERM}"

	if [ -n "$pid" ] && kill -0 "$pid" 2>/dev/null; then
		pkill "-$signal" -P "$pid" 2>/dev/null || true
		kill "-$signal" "$pid" 2>/dev/null || true
	fi
}

# Use saved pid files first because they identify the exact session we own.
kill_saved_pids() {
	local signal="${1:-TERM}"

	# Order matters: stop reload/watch helpers before the host process.
	for pid_file in "$WATCH_PID_FILE" "$PSPSH_PID_FILE" "$FIFO_KEEPER_PID_FILE" "$PID_FILE"; do
		if [ -f "$pid_file" ]; then
			kill_pid_tree "$(cat "$pid_file")" "$signal"
		fi
	done
}

# Fall back to command-line matching for stale PSPLink tools whose pid files
# were lost or written by an older run.
kill_matching_processes() {
	local signal="${1:-TERM}"

	pkill "-$signal" -f "entr .* $WATCH_SCRIPT" 2>/dev/null || true
	pkill "-$signal" -f "$WATCH_SCRIPT" 2>/dev/null || true
	pkill "-$signal" -f '(^|/)(pspsh|usbhostfs_pc)( |$)' 2>/dev/null || true
}

# Let the smaller host helper perform its normal stop path first.
"$ROOT_DIR/scripts/psplink-host.sh" stop || true

# Try graceful termination, pause briefly, then force anything that remains.
kill_saved_pids TERM
kill_matching_processes TERM
sleep 0.5

kill_saved_pids KILL
kill_matching_processes KILL
rm -f "$PID_FILE" "$PSPSH_PID_FILE" "$WATCH_PID_FILE" "$FIFO_KEEPER_PID_FILE" "$ROOT_DIR/.psplink/pspsh.in"

# Report any surviving host tools instead of silently claiming success.
if pgrep -f '(^|/)(pspsh|usbhostfs_pc)( |$)' >/dev/null 2>&1; then
	printf 'Some PSPLink host processes are still running:\n' >&2
	pgrep -a -f '(^|/)(pspsh|usbhostfs_pc)( |$)' >&2
	exit 1
fi

printf 'PSPLink host processes cleared.\n'
