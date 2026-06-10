#!/usr/bin/env bash
# Purpose:
#   Send one command to PSPLink through pspsh, with a timeout that treats
#   long-running remote commands as successfully handed off.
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

# pspsh can stay attached while the PSP command is running, so disable errexit
# around timeout and classify its status below.
set +e
timeout --foreground "$timeout_seconds" pspsh -e "$command_text"
status=$?
set -e

# GNU timeout returns 124 when it stopped pspsh; for PSPLink launch/debug
# commands that usually means the command was sent and the PSP kept running it.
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
