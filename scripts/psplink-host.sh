#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$ROOT_DIR/tmp"
STATE_DIR="$ROOT_DIR/.psplink"
PID_FILE="$STATE_DIR/usbhostfs_pc.pid"
LOG_FILE="$STATE_DIR/usbhostfs_pc.log"
SHELL_HOST="${PSPLINK_HOST:-127.0.0.1}"
SHELL_PORT="${PSPLINK_SHELL_PORT:-10000}"

export PATH="$HOME/.local/bin:$PATH"

mkdir -p "$BUILD_DIR" "$STATE_DIR"

is_running() {
	if [ -f "$PID_FILE" ] && kill -0 "$(cat "$PID_FILE")" 2>/dev/null; then
		return 0
	fi
	return 1
}

port_open() {
	nc -z "$SHELL_HOST" "$SHELL_PORT" >/dev/null 2>&1
}

case "${1:-start}" in
	start)
		if is_running; then
			printf 'usbhostfs_pc already running, pid %s\n' "$(cat "$PID_FILE")"
			exit 0
		fi

		if [ -f "$PID_FILE" ]; then
			printf 'removing stale usbhostfs_pc pid file: %s\n' "$(cat "$PID_FILE")"
			rm -f "$PID_FILE"
		fi

		command -v nc >/dev/null

		if port_open; then
			printf 'PSPLink shell port already open at %s:%s\n' "$SHELL_HOST" "$SHELL_PORT"
			exit 0
		fi

		command -v usbhostfs_pc >/dev/null
		(
			cd "$BUILD_DIR"
			: >"$LOG_FILE"
			nohup usbhostfs_pc >"$LOG_FILE" 2>&1 &
			printf '%s\n' "$!" >"$PID_FILE"
		)
		printf 'usbhostfs_pc started, pid %s\n' "$(cat "$PID_FILE")"
		printf 'log: %s\n' "$LOG_FILE"
		;;
	stop)
		if is_running; then
			kill "$(cat "$PID_FILE")"
			printf 'usbhostfs_pc stopped, pid %s\n' "$(cat "$PID_FILE")"
		fi
		rm -f "$PID_FILE"
		;;
	status)
		if is_running; then
			printf 'usbhostfs_pc running, pid %s\n' "$(cat "$PID_FILE")"
			if port_open; then
				printf 'usbhostfs_pc TCP port open at %s:%s\n' "$SHELL_HOST" "$SHELL_PORT"
			else
				printf 'usbhostfs_pc TCP port not open at %s:%s\n' "$SHELL_HOST" "$SHELL_PORT"
			fi
		else
			printf 'usbhostfs_pc not running\n'
			exit 1
		fi
		;;
	*)
		printf 'Usage: %s [start|stop|status]\n' "$0" >&2
		exit 2
		;;
esac
