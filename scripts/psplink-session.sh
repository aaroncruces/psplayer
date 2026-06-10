#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$ROOT_DIR/tmp"
STATE_DIR="$ROOT_DIR/.psplink"
APP_NAME="${PSP_APP_NAME:-psplayer}"
USB_PID_FILE="$STATE_DIR/usbhostfs_pc.pid"
PSPSH_PID_FILE="$STATE_DIR/pspsh.pid"
FIFO="$STATE_DIR/pspsh.in"
USB_LOG="$STATE_DIR/usbhostfs_pc.log"
PSPSH_LOG="$STATE_DIR/pspsh.log"

export PATH="$HOME/.local/bin:$PATH"

mkdir -p "$BUILD_DIR" "$STATE_DIR"

cleanup() {
	"$ROOT_DIR/scripts/psplink-clean.sh" >/dev/null 2>&1 || true
	rm -f "$FIFO"
}

wait_for_usb_device() {
	local timeout_seconds="${PSPLINK_USB_TIMEOUT:-30}"
	local deadline=$((SECONDS + timeout_seconds))

	printf 'Waiting for PSPLink USB device...\n'
	while [ "$SECONDS" -lt "$deadline" ]; do
		if grep -q 'Connected to device' "$USB_LOG" 2>/dev/null; then
			printf 'PSPLink USB device connected.\n'
			return 0
		fi

		if grep -Eq 'Failed at claiming USB interface|No such device|Permission denied' "$USB_LOG" 2>/dev/null; then
			printf 'usbhostfs_pc reported a USB problem:\n' >&2
			tail -n 20 "$USB_LOG" >&2
			return 1
		fi

		sleep 0.25
	done

	printf 'Timed out waiting for "Connected to device" in %s.\n' "$USB_LOG" >&2
	tail -n 20 "$USB_LOG" >&2 || true
	return 1
}

send_pspsh() {
	printf '%s\n' "$*" >"$FIFO"
}

wait_for_pspsh_prompt() {
	local timeout_seconds="${PSPLINK_PSPSH_TIMEOUT:-10}"
	local deadline=$((SECONDS + timeout_seconds))

	printf 'Waiting for pspsh prompt...\n'
	while [ "$SECONDS" -lt "$deadline" ]; do
		if grep -q 'host0:/>' "$PSPSH_LOG" 2>/dev/null; then
			printf 'pspsh prompt ready.\n'
			return 0
		fi

		sleep 0.25
	done

	printf 'Timed out waiting for pspsh prompt in %s.\n' "$PSPSH_LOG" >&2
	tail -n 20 "$PSPSH_LOG" >&2 || true
	return 1
}

build_project() {
	if [ "${PSPLINK_SKIP_BUILD:-0}" = "1" ]; then
		printf '[psplink-session] skipping build because PSPLINK_SKIP_BUILD=1\n'
		return 0
	fi

	(
		cd "$ROOT_DIR"
		./pspdev.sh make all
	)
}

start_usbhostfs() {
	command -v usbhostfs_pc >/dev/null
	: >"$USB_LOG"
	(
		cd "$BUILD_DIR"
		usbhostfs_pc >"$USB_LOG" 2>&1
	) &
	printf '%s\n' "$!" >"$USB_PID_FILE"
	printf 'usbhostfs_pc started, pid %s\n' "$(cat "$USB_PID_FILE")"
	printf 'log: %s\n' "$USB_LOG"
}

start_pspsh() {
	command -v pspsh >/dev/null
	rm -f "$FIFO"
	mkfifo "$FIFO"
	: >"$PSPSH_LOG"

	tail -f /dev/null >"$FIFO" &
	printf '%s\n' "$!" >"$STATE_DIR/pspsh_fifo_keeper.pid"

	(
		cd "$BUILD_DIR"
		if command -v stdbuf >/dev/null; then
			stdbuf -o0 -e0 pspsh <"$FIFO" 2>&1
		else
			pspsh <"$FIFO" 2>&1
		fi
	) | tee -a "$PSPSH_LOG" &
	printf '%s\n' "$!" >"$PSPSH_PID_FILE"
	printf 'pspsh started, pid %s\n' "$(cat "$PSPSH_PID_FILE")"
}

trap cleanup INT TERM EXIT

"$ROOT_DIR/scripts/psplink-clean.sh" >/dev/null 2>&1 || true
start_usbhostfs
wait_for_usb_device
build_project
start_pspsh
wait_for_pspsh_prompt
send_pspsh "cd host0:/"
send_pspsh "./$APP_NAME.prx"

printf '\nPSPLink session is running. Use the PSPLink reload task when you want to rebuild and relaunch. Stop the VS Code run to clean up.\n'

wait "$(cat "$PSPSH_PID_FILE")"
