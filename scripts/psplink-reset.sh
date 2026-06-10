#!/usr/bin/env bash
set -euo pipefail

export PATH="$HOME/.local/bin:$PATH"

"$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/psplink-send.sh" reset
