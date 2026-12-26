#!/usr/bin/env bash
# Purpose:
#   Probe PSPLink until pspsh can execute a simple command.
#
# Usage:
#   ./scripts/psplink-wait-ready.sh
#
# Used by:
#   scripts/psplink-debug-prepare.sh
#
# Environment:
#   PSPLINK_PROBE_TIMEOUT    Seconds allowed for each pspsh probe; defaults to 2.
#   PSPLINK_READY_TIMEOUT    Total seconds to wait; defaults to 12.
#
# State:
#   Reads .psplink/usbhostfs_pc.log for diagnostic output on failure.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
STATE_DIR="$ROOT_DIR/.psplink"
LOG_FILE="$STATE_DIR/usbhostfs_pc.log"

timeout_seconds="${PSPLINK_READY_TIMEOUT:-12}"
probe_timeout_seconds="${PSPLINK_PROBE_TIMEOUT:-2}"

export PATH="$HOME/.local/bin:$PATH"

command -v pspsh >/dev/null
command -v timeout >/dev/null

# Store only the most recent probe output so failure messages stay focused.
probe_output="$(mktemp "${TMPDIR:-/tmp}/psplink-probe.XXXXXX")"
trap 'rm -f "$probe_output"' EXIT

# Keep trying a cheap pspsh command until PSPLink's shell accepts it.
deadline=$((SECONDS + timeout_seconds))
options=()
if [[ -n "${PSPLINK_SHELL_PORT:-}" ]]; then
	options+=(-p "$PSPLINK_SHELL_PORT")
fi
while [ "$SECONDS" -lt "$deadline" ]; do
	if timeout --foreground "$probe_timeout_seconds" pspsh "${options[@]}" -e pwd >"$probe_output" 2>&1; then
		printf 'PSPLink shell ready\n'
		exit 0
	fi
	sleep 0.25
done

# Surface both the pspsh probe and usbhostfs_pc log because either side can be
# the reason debug/run setup is stuck.
printf 'PSPLink shell did not answer a test command after %ss.\n' "$timeout_seconds" >&2
printf 'Check that PSPLink is open on the PSP, USB is connected, and the PSP is not in USB storage mode.\n' >&2

if [ -s "$probe_output" ]; then
	printf '\nLast pspsh probe output:\n' >&2
	tail -n 20 "$probe_output" >&2
fi

if [ -f "$LOG_FILE" ]; then
	printf '\nLast usbhostfs_pc log lines:\n' >&2
	tail -n 20 "$LOG_FILE" >&2
fi

exit 1
