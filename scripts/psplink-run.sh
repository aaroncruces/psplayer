#!/usr/bin/env bash
# Purpose:
#   Thin compatibility entry point for the managed PSPLink session.
#
# Usage:
#   ./scripts/psplink-run.sh
#
# Used by:
#   .vscode/tasks.json   -> "PSPLink: run psplayer"
#   .vscode/launch.json  -> "PSPLink: Run psplayer"
#   scripts/psplink-build-run.sh
#
# Environment:
#   Inherits all variables supported by scripts/psplink-session.sh.
#
# State:
#   No direct state. scripts/psplink-session.sh owns PSPLink session files.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

# Replace this wrapper process so signals from VS Code reach psplink-session.sh.
exec "$ROOT_DIR/scripts/psplink-session.sh"
