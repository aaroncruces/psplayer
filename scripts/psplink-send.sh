#!/usr/bin/env bash
# Purpose:
#   Send one command to PSPLink. A local timeout leaves the result unknown.
#
# Usage:
#   ./scripts/psplink-send.sh reset
#   ./scripts/psplink-send.sh "debug ./psplayer.prx"
#
# Used by:
#   scripts/psplink-reset.sh
#   scripts/psplink-debug-prepare.sh
#
# Environment:
#   PSPLINK_PSPSH_TIMEOUT    Seconds before releasing the local runner;
#                            defaults to 4.
#
# State:
#   No direct state. The command is sent through pspsh to the active PSPLink
#   host process.
set -euo pipefail

# Require at least one word so the pspsh command is never empty by accident.
if [ "$#" -lt 1 ]; then
	printf 'Usage: %s command [args...]\n' "$0" >&2
	exit 2
fi

export PATH="$HOME/.local/bin:$PATH"

timeout_seconds="${PSPLINK_PSPSH_TIMEOUT:-4}"
command_text="$*"

command -v pspsh >/dev/null
command -v timeout >/dev/null

# Keep the timeout exit code visible to VS Code's debugger preparation task.
options=()
if [[ -n "${PSPLINK_SHELL_PORT:-}" ]]; then
	options+=(-p "$PSPLINK_SHELL_PORT")
fi
set +e
timeout --foreground --kill-after=1 "$timeout_seconds" pspsh "${options[@]}" -e "$command_text"
status=$?
set -e

if [[ "$status" == 124 || "$status" == 137 ]]; then
	printf 'PSPLink reply unconfirmed after %ss for %s. Check the PSP before retrying.\n' "$timeout_seconds" "$command_text" >&2
fi
exit "$status"
