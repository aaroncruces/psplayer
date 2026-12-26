#!/usr/bin/env bash
# Keep the original task entry point. The Python launcher owns process state.
set -euo pipefail
export PATH="$HOME/.local/bin:$PATH"
exec python3 -B "$(dirname "${BASH_SOURCE[0]}")/psplink-session.py" "${1:-start}"
