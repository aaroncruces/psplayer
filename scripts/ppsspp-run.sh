#!/usr/bin/env bash
# Purpose:
#   Build the PSP EBOOT, keep a stable Xephyr wrapper window alive, and run or
#   reload PPSSPP inside that wrapper.
#
# Usage:
#   ./scripts/ppsspp-run.sh
#   PPSSPP_SKIP_BUILD=1 ./scripts/ppsspp-run.sh
#   PSPLAYER_PPSSPP_HOLD=1 ./scripts/ppsspp-run.sh
#
# Used by:
#   .vscode/tasks.json   -> "PPSSPP: run psplayer"
#   .vscode/launch.json  -> "PPSSPP: Run psplayer" with hold mode enabled
#   scripts/ppsspp-reload.sh
#
# Environment:
#   PPSSPP_BIN                         Optional PPSSPP executable override.
#   PPSSPP_FLAGS                       Optional PPSSPP flags; defaults to --fullscreen.
#   PPSSPP_SKIP_BUILD                  Set to 1 to skip ./pspdev.sh make all.
#   PSPLAYER_SKIP_THEME_PREPARE        Set to 1 to skip generated theme assets.
#   PSPLAYER_PPSSPP_DISPLAY            Xephyr display name; defaults to :99.
#   PSPLAYER_PPSSPP_HOLD               Set to 1 to keep this runner alive for VS Code.
#   PSPLAYER_PPSSPP_HOLD_TERM_ACTION   "stop-all" closes Xephyr; default keeps wrapper.
#   PSPLAYER_PPSSPP_HEIGHT             Xephyr height; defaults to 544.
#   PSPLAYER_PPSSPP_WIDTH              Xephyr width; defaults to 960.
#   PSPLAYER_PPSSPP_WINDOW_ID          Xephyr title/name; defaults to psplayer-ppsspp.
#   PSPLAYER_PPSSPP_XEPHYR_TIMEOUT     Seconds to wait for the X socket; defaults to 10.
#
# State:
#   Reads release/EBOOT.PBP.
#   Writes .ppsspp/*.pid, .ppsspp/*.pgid, .ppsspp/*.log, .ppsspp/display,
#   and .ppsspp/window-id.
set -euo pipefail

# Repository paths and runtime state files shared with ppsspp-stop.sh.
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
EBOOT="$ROOT_DIR/release/EBOOT.PBP"
STATE_DIR="$ROOT_DIR/.ppsspp"
WINDOW_ID="${PSPLAYER_PPSSPP_WINDOW_ID:-psplayer-ppsspp}"
DISPLAY_NAME="${PSPLAYER_PPSSPP_DISPLAY:-:99}"
WIDTH="${PSPLAYER_PPSSPP_WIDTH:-960}"
HEIGHT="${PSPLAYER_PPSSPP_HEIGHT:-544}"
XEPHYR_LOG="$STATE_DIR/xephyr.log"
PPSSPP_LOG="$STATE_DIR/ppsspp.log"
XEPHYR_PID_FILE="$STATE_DIR/xephyr.pid"
XEPHYR_PGID_FILE="$STATE_DIR/xephyr.pgid"
PPSSPP_PID_FILE="$STATE_DIR/ppsspp.pid"
PPSSPP_PGID_FILE="$STATE_DIR/ppsspp.pgid"

mkdir -p "$STATE_DIR"

# Build by default so Run/Reload always launches the newest EBOOT.
if [ "${PPSSPP_SKIP_BUILD:-0}" != "1" ]; then
	(
		cd "$ROOT_DIR"
		if [ "${PSPLAYER_SKIP_THEME_PREPARE:-0}" != "1" ]; then
			./scripts/prepare-theme-assets.sh
		fi
		./pspdev.sh make all
	)
fi

# The emulator launch is useless without the built EBOOT.
if [ ! -f "$EBOOT" ]; then
	printf 'PPSSPP target does not exist: %s\n' "$EBOOT" >&2
	exit 1
fi

# Resolve the PPSSPP executable, honoring an explicit PPSSPP_BIN first.
find_ppsspp() {
	for candidate in "${PPSSPP_BIN:-}" ppsspp PPSSPPQt PPSSPPSDL; do
		if [ -n "$candidate" ] && command -v "$candidate" >/dev/null 2>&1; then
			printf '%s\n' "$candidate"
			return 0
		fi
	done

	printf 'PPSSPP was not found on PATH.\n' >&2
	exit 1
}

# Stop a saved process group first, then the saved leader pid. This lets the
# script clean up both PPSSPP/Xephyr and any child processes they created.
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

	# Give the process a short grace period before forcing it down.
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

# Check only the saved Xephyr pid; a missing or stale file means the wrapper
# should be started again.
xephyr_is_running() {
	local pid

	if [ ! -f "$XEPHYR_PID_FILE" ]; then
		return 1
	fi

	pid="$(cat "$XEPHYR_PID_FILE")"
	[ -n "$pid" ] && kill -0 "$pid" 2>/dev/null
}

# Wait until Xephyr creates its X11 socket before launching PPSSPP into it.
wait_for_xephyr() {
	local display_number="${DISPLAY_NAME#:}"
	local display_socket
	local timeout_seconds="${PSPLAYER_PPSSPP_XEPHYR_TIMEOUT:-10}"
	local deadline=$((SECONDS + timeout_seconds))

	display_number="${display_number%%.*}"
	display_socket="/tmp/.X11-unix/X$display_number"

	while [ "$SECONDS" -lt "$deadline" ]; do
		if [ -S "$display_socket" ]; then
			return 0
		fi
		sleep 0.2
	done

	printf 'Timed out waiting for Xephyr display %s at %s.\n' "$DISPLAY_NAME" "$display_socket" >&2
	printf 'See %s\n' "$XEPHYR_LOG" >&2
	tail -n 80 "$XEPHYR_LOG" >&2 || true
	exit 1
}

# Start the nested X server that gives window managers one stable window while
# PPSSPP itself can be restarted inside it.
start_xephyr() {
	local pid

	if ! command -v Xephyr >/dev/null 2>&1; then
		printf 'Xephyr was not found on PATH.\n' >&2
		printf 'On NixOS, install `xorg.xephyr`.\n' >&2
		exit 1
	fi

	: >"$XEPHYR_LOG"
	printf '%s\n' "$WINDOW_ID" >"$STATE_DIR/window-id"
	printf '%s\n' "$DISPLAY_NAME" >"$STATE_DIR/display"

	printf 'Starting PPSSPP wrapper window: %s on %s\n' "$WINDOW_ID" "$DISPLAY_NAME"
	printf 'Xephyr log: %s\n' "$XEPHYR_LOG"

	(
		cd "$ROOT_DIR"
		nohup setsid Xephyr "$DISPLAY_NAME" \
			-screen "${WIDTH}x${HEIGHT}" \
			-title "$WINDOW_ID" \
			-name "$WINDOW_ID" \
			-noreset \
			-ac \
			-br \
			-no-host-grab >>"$XEPHYR_LOG" 2>&1 &
		printf '%s\n' "$!" >"$XEPHYR_PID_FILE"
		printf '%s\n' "$!" >"$XEPHYR_PGID_FILE"
	)

	pid="$(cat "$XEPHYR_PID_FILE")"
	printf 'Wrapper window pid %s.\n' "$pid"
	wait_for_xephyr
}

# Stop only PPSSPP, leaving the Xephyr wrapper available for fast reloads.
stop_ppsspp() {
	kill_group "PPSSPP" "$PPSSPP_PID_FILE" "$PPSSPP_PGID_FILE"
}

# Launch PPSSPP inside Xephyr using x11 SDL so it targets DISPLAY_NAME.
run_ppsspp() {
	local ppsspp_bin
	local pid
	local -a ppsspp_flags=()

	stop_ppsspp
	ppsspp_bin="$(find_ppsspp)"

	# PPSSPP_FLAGS is split like a simple shell word list for local convenience.
	if [ -n "${PPSSPP_FLAGS:-}" ]; then
		read -r -a ppsspp_flags <<<"$PPSSPP_FLAGS"
	else
		ppsspp_flags=(--fullscreen)
	fi

	: >"$PPSSPP_LOG"
	printf 'Booting in PPSSPP inside %s: %s\n' "$WINDOW_ID" "$EBOOT"
	printf 'PPSSPP log: %s\n' "$PPSSPP_LOG"

	(
		cd "$ROOT_DIR"
		DISPLAY="$DISPLAY_NAME" SDL_VIDEODRIVER=x11 setsid "$ppsspp_bin" "${ppsspp_flags[@]}" "$EBOOT" >>"$PPSSPP_LOG" 2>&1 &
		printf '%s\n' "$!" >"$PPSSPP_PID_FILE"
		printf '%s\n' "$!" >"$PPSSPP_PGID_FILE"
	)

	pid="$(cat "$PPSSPP_PID_FILE")"
	printf 'PPSSPP launched, pid %s, pgid %s.\n' "$pid" "$(cat "$PPSSPP_PGID_FILE")"
}

# VS Code launch mode keeps this process alive so Stop has something to signal.
hold_until_stopped() {
	local pid

	printf 'PPSSPP wrapper is being held open for VS Code Stop.\n'
	printf 'Use reload to restart the EBOOT, or the PPSSPP: stop task to close the wrapper.\n'

	# Default Stop behavior kills only PPSSPP so the wrapper window survives.
	release_hold() {
		if [ "${PSPLAYER_PPSSPP_HOLD_TERM_ACTION:-keep-wrapper}" = "stop-all" ]; then
			"$ROOT_DIR/scripts/ppsspp-stop.sh"
		else
			stop_ppsspp
		fi
		exit 0
	}

	trap release_hold INT TERM HUP

	# Exit the holder once the wrapper is gone; otherwise sleep until VS Code stops it.
	while true; do
		if [ ! -f "$XEPHYR_PID_FILE" ]; then
			exit 0
		fi

		pid="$(cat "$XEPHYR_PID_FILE")"
		if [ -n "$pid" ] && ! kill -0 "$pid" 2>/dev/null; then
			exit 0
		fi
		sleep 1
	done
}

# Reuse an existing wrapper when possible to keep the window manager placement stable.
if ! xephyr_is_running; then
	start_xephyr
else
	wait_for_xephyr
fi

run_ppsspp

# Optional foreground hold is only for integrations that need a long-lived task.
if [ "${PSPLAYER_PPSSPP_HOLD:-0}" = "1" ]; then
	hold_until_stopped
fi
