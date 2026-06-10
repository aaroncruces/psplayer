#!/usr/bin/env bash
# Purpose:
#   Launch a PRX through pspsh and keep printing pspsh output until PSPLink
#   resets or pspsh exits.
#
# Usage:
#   ./scripts/psplink-run-and-wait.sh psplayer.prx
#
# Used by:
#   Manual PSPLink experiments; not currently wired from VS Code tasks.
#
# Environment:
#   Adds ~/.local/bin to PATH so locally installed pspsh can be found.
#
# State:
#   No direct state. It launches through whatever PSPLink host is already
#   available to pspsh.
set -euo pipefail

# This helper intentionally accepts exactly one PRX filename.
if [ "$#" -ne 1 ]; then
	printf 'Usage: %s app.prx\n' "$0" >&2
	exit 2
fi

export PATH="$HOME/.local/bin:$PATH"

app="$1"

command -v pspsh >/dev/null
command -v stdbuf >/dev/null

printf 'Launching %s through PSPLink. Press CROSS on the PSP to exit.\n' "$app"

# coproc gives this script a readable handle to pspsh output while pspsh runs.
coproc PSPSH { stdbuf -oL -eL pspsh -e "./$app" 2>&1; }
pspsh_pid="$PSPSH_PID"

# Forward output and treat PSPLink reset as a normal app-exit condition.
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
