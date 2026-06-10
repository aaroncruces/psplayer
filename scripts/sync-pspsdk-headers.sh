#!/usr/bin/env bash
set -euo pipefail

image="${PSPDEV_DOCKER_IMAGE:-pspdev/pspdev:latest}"
cache_dir="${PSPDEV_HEADER_CACHE:-.pspsdk}"

mkdir -p "$cache_dir"

docker run --rm --entrypoint tar "$image" \
  -C /usr/local/pspdev \
  -cf - \
  lib/gcc/psp \
  psp/include \
  psp/sdk/include \
  | tar -xf - -C "$cache_dir"

printf 'PSP SDK headers synced to %s\n' "$cache_dir"
