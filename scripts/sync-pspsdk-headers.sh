#!/usr/bin/env bash
# Purpose:
#   Copy PSP SDK and GCC headers out of the Docker toolchain image for local
#   editor IntelliSense.
#
# Usage:
#   ./scripts/sync-pspsdk-headers.sh
#   PSPDEV_HEADER_CACHE=.pspsdk ./scripts/sync-pspsdk-headers.sh
#
# Used by:
#   .vscode/tasks.json -> "PSP: sync SDK headers"
#
# Environment:
#   PSPDEV_DOCKER_IMAGE    Docker image to copy headers from; defaults to
#                          the image in sdk-image.sh.
#   PSPDEV_HEADER_CACHE    Destination directory; defaults to .pspsdk.
#
# State:
#   Writes the local header cache directory. Builds do not read from this cache.
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/sdk-image.sh"

# Keep the cache configurable so other pspdev images can be tested quickly.

cache_dir="${PSPDEV_HEADER_CACHE:-.pspsdk}"

mkdir -p "$cache_dir"

# Run tar inside the image and extract the selected SDK include trees locally.
docker run --rm --entrypoint tar "$PSPDEV_DOCKER_IMAGE" \
  -C /usr/local/pspdev \
  -cf - \
  lib/gcc/psp \
  psp/include \
  psp/sdk/include \
  | tar -xf - -C "$cache_dir"

printf 'PSP SDK headers synced to %s\n' "$cache_dir"
