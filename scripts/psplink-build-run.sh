#!/usr/bin/env bash
# Purpose:
#   Build the project and then start the managed PSPLink run session.
#
# Usage:
#   ./scripts/psplink-build-run.sh
#
# Used by:
#   Manual command-line workflow; current VS Code launch calls psplink-run.sh
#   directly and lets psplink-session.sh build.
#
# Environment:
#   Inherits variables supported by pspdev.sh and scripts/psplink-run.sh.
#
# State:
#   No direct state. pspdev.sh writes build outputs and psplink-run.sh owns
#   PSPLink session state.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

# Run an explicit build first, then delegate to the normal PSPLink session.
cd "$ROOT_DIR"
"$ROOT_DIR/pspdev.sh" make all
"$ROOT_DIR/scripts/psplink-run.sh"
