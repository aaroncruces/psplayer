#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
STATE_DIR="$ROOT_DIR/.psplink"
LOG_FILE="$STATE_DIR/usbhostfs_pc.log"

timeout_seconds="${PSPLINK_READY_TIMEOUT:-12}"
probe_timeout_seconds="${PSPLINK_PROBE_TIMEOUT:-2}"

export PATH="$HOME/.local/bin:$PATH"

command -v pspsh >/dev/null
command -v timeout >/dev/null

probe_output="$(mktemp "${TMPDIR:-/tmp}/psplink-probe.XXXXXX")"
trap 'rm -f "$probe_output"' EXIT

deadline=$((SECONDS + timeout_seconds))
while [ "$SECONDS" -lt "$deadline" ]; do
	if timeout --foreground "$probe_timeout_seconds" pspsh -e pwd >"$probe_output" 2>&1; then
		printf 'PSPLink shell ready\n'
		exit 0
	fi
	sleep 0.25
done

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
