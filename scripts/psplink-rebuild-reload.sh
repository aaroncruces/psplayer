#!/usr/bin/env bash
# Preserve the VS Code and CLI entry point. Python opens the session FIFO
# without blocking and keeps its lock across the build and PSPLink replies.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
exec python3 scripts/psplink-reload.py
