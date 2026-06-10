#!/usr/bin/env bash
# Purpose:
#   Run psp-gdb from the PSP Docker toolchain in MI mode for VS Code's cppdbg
#   integration.
#
# Usage:
#   ./scripts/psp-gdb-mi.sh [psp-gdb args...]
#
# Used by:
#   .vscode/launch.json -> "PSPLink: Debug psplayer" as miDebuggerPath.
#
# Environment:
#   Docker must be available and able to run pspdev/pspdev:latest.
#
# State:
#   No direct state. Docker mounts the repository read/write for psp-gdb.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

# Use host networking so gdb can connect to PSPLink's localhost GDB stub.
exec docker run --rm --network host -i \
	-v "$ROOT_DIR:$ROOT_DIR" \
	-w "$ROOT_DIR/tmp" \
	pspdev/pspdev:latest \
	psp-gdb "$@"
