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
#   Docker must be available and able to run the image in sdk-image.sh.
#
# State:
#   No direct state. Docker mounts the repository read/write for psp-gdb.
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/sdk-image.sh"

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

# The compiler sees /src. Map DWARF paths back to VS Code's absolute paths
# before GDB reads the ELF. Host networking reaches the PSPLink GDB stub.
exec docker run --rm --network host -i \
	-v "$ROOT_DIR:$ROOT_DIR" \
	-w "$ROOT_DIR/tmp" \
	"$PSPDEV_DOCKER_IMAGE" \
	psp-gdb -iex "set substitute-path /src $ROOT_DIR" "$@"
