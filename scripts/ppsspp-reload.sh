#!/usr/bin/env bash
# Purpose:
#   Convenience wrapper that rebuilds and relaunches psplayer in the existing
#   PPSSPP/Xephyr workflow.
#
# Usage:
#   ./scripts/ppsspp-reload.sh
#
# Used by:
#   .vscode/tasks.json -> "PPSSPP: reload psplayer"
#
# Environment:
#   Inherits all PPSSPP_* and PSPLAYER_PPSSPP_* variables supported by
#   scripts/ppsspp-run.sh.
#
# State:
#   No direct state. scripts/ppsspp-run.sh owns PPSSPP state files.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

printf 'Rebuilding and reloading psplayer in the PPSSPP wrapper...\n'
# Replace this wrapper process with the real runner so exit status and signals
# belong to ppsspp-run.sh.
exec "$ROOT_DIR/scripts/ppsspp-run.sh"
