#!/usr/bin/env bash
# Start the managed PSPLink session from VS Code or a terminal. Replace this
# process so Stop reaches the Python launcher that owns the shell and bridge.
set -euo pipefail
export PATH="$HOME/.local/bin:$PATH"
exec python3 -B "$(dirname "${BASH_SOURCE[0]}")/psplink-session.py" run
