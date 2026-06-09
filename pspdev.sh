#!/usr/bin/env bash
# pspdev.sh - Project local PSP development helper
# 
# Usage:
#   ./pspdev.sh              → opens interactive bash shell
#   ./pspdev.sh make         → runs make
#   ./pspdev.sh make clean   → cleans the project
#   ./pspdev.sh bash         → also opens interactive shell

IMAGE="pspdev/pspdev:latest"
UIDGID="$(id -u):$(id -g)"

if [ -z "$*" ]; then
    # No arguments → drop into interactive shell
    docker run --rm -it \
        -u "$UIDGID" \
        -v "$(pwd):/src" \
        -w /src \
        "$IMAGE" bash
else
    # Arguments given → run them inside the container
    docker run --rm \
        -u "$UIDGID" \
        -v "$(pwd):/src" \
        -w /src \
        "$IMAGE" "$@"
fi