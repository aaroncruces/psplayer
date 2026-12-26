#!/usr/bin/env bash
# Keep the VS Code and terminal entry point. See README.md for launch options.
set -euo pipefail
exec python3 -B "$(dirname "${BASH_SOURCE[0]}")/ppsspp-session.py" stop
