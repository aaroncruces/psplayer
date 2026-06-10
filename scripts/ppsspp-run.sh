#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
EBOOT="$ROOT_DIR/release/EBOOT.PBP"

if [ "${PPSSPP_SKIP_BUILD:-0}" != "1" ]; then
	(
		cd "$ROOT_DIR"
		./pspdev.sh make all
	)
fi

if [ ! -f "$EBOOT" ]; then
	printf 'PPSSPP target does not exist: %s\n' "$EBOOT" >&2
	exit 1
fi

for candidate in "${PPSSPP_BIN:-}" ppsspp PPSSPPQt PPSSPPSDL; do
	if [ -n "$candidate" ] && command -v "$candidate" >/dev/null 2>&1; then
		exec "$candidate" "$EBOOT"
	fi
done

printf 'PPSSPP was not found on PATH.\n' >&2
printf 'On NixOS, add `ppsspp` to environment.systemPackages and run `sudo nixos-rebuild switch`.\n' >&2
exit 1
