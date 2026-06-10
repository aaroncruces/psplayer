#!/usr/bin/env bash
set -euo pipefail

if [ "$#" -ne 1 ]; then
	printf 'Usage: %s app.prx\n' "$0" >&2
	exit 2
fi

export PATH="$HOME/.local/bin:$PATH"

app="$1"

command -v pspsh >/dev/null
command -v stdbuf >/dev/null

printf 'Launching %s through PSPLink. Press CROSS on the PSP to exit.\n' "$app"

coproc PSPSH { stdbuf -oL -eL pspsh -e "./$app" 2>&1; }
pspsh_pid="$PSPSH_PID"

while IFS= read -r line <&"${PSPSH[0]}"; do
	printf '%s\n' "$line"
	case "$line" in
		*'Resetting psplink'*)
			kill "$pspsh_pid" 2>/dev/null || true
			wait "$pspsh_pid" 2>/dev/null || true
			exit 0
			;;
	esac
done

wait "$pspsh_pid"
