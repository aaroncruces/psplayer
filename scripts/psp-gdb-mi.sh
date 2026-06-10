#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

exec docker run --rm --network host -i \
	-v "$ROOT_DIR:$ROOT_DIR" \
	-w "$ROOT_DIR/tmp" \
	pspdev/pspdev:latest \
	psp-gdb "$@"
