#!/usr/bin/env bash
# Purpose:
#   Start PSPLink host tools, wait until pspsh works, and ask PSPLink to start
#   the GDB stub for the project PRX.
#
# Usage:
#   ./scripts/psplink-debug-prepare.sh
#
# Used by:
#   .vscode/tasks.json  -> "PSPLink: prepare debug"
#   .vscode/launch.json -> preLaunchTask for "PSPLink: Debug psplayer"
#
# Environment:
#   PSP_APP_NAME             PRX basename; defaults to psplayer.
#   PSPLINK_PSPSH_TIMEOUT    Timeout passed to psplink-send.sh; defaults to 6
#                            for the debug command here.
#
# State:
#   Starts/reuses .psplink/usbhostfs_pc.pid through scripts/psplink-host.sh.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$ROOT_DIR/tmp"
APP_NAME="${PSP_APP_NAME:-psplayer}"

export PATH="$HOME/.local/bin:$PATH"

# VS Code runs the post-debug task only after the debugger starts. On
# preparation failure, release the bridge here instead.
host="$ROOT_DIR/scripts/psplink-host.sh"
"$host" start-debug
trap '"$host" stop-debug' EXIT
"$ROOT_DIR/scripts/psplink-wait-ready.sh"

# The VS Code task builds first, so this script only enters tmp/ and starts
# debug mode for the already-built PRX.
cd "$BUILD_DIR"
PSPLINK_PSPSH_TIMEOUT="${PSPLINK_PSPSH_TIMEOUT:-6}" "$ROOT_DIR/scripts/psplink-send.sh" "debug ./$APP_NAME.prx"
trap - EXIT
