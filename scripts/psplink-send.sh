#!/usr/bin/env bash
set -euo pipefail

if [ "$#" -lt 1 ]; then
	printf 'Usage: %s command [args...]\n' "$0" >&2
	exit 2
fi

export PATH="$HOME/.local/bin:$PATH"

timeout_seconds="${PSPLINK_PSPSH_TIMEOUT:-4}"
command_text="$*"

command -v pspsh >/dev/null
command -v timeout >/dev/null

set +e
timeout --foreground "$timeout_seconds" pspsh -e "$command_text"
status=$?
set -e

case "$status" in
	0)
		exit 0
		;;
	124)
		printf 'pspsh command sent; releasing local runner after %ss: %s\n' "$timeout_seconds" "$command_text"
		exit 0
		;;
	*)
		exit "$status"
		;;
esac
