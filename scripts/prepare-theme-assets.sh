#!/usr/bin/env bash
# Generate cached textures on the host and install both runtime layouts.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
exec python3 -B scripts/runtime_assets.py "${1:-tmp}" "${2:-release}"
