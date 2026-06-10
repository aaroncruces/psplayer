#!/usr/bin/env bash
# Purpose:
#   Ask PSPLink to reset the PSP-side session.
#
# Usage:
#   ./scripts/psplink-reset.sh
#
# Used by:
#   .vscode/tasks.json -> "PSPLink: reset"
#
# Environment:
#   Inherits PSPLINK_PSPSH_TIMEOUT from scripts/psplink-send.sh.
#
# State:
#   No direct state. psplink-send.sh talks to an existing PSPLink shell.
set -euo pipefail

export PATH="$HOME/.local/bin:$PATH"

# Keep reset behavior centralized in psplink-send.sh.
"$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/psplink-send.sh" reset
