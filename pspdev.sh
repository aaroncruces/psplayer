#!/usr/bin/env bash
# Purpose:
#   Run PSP SDK commands inside the pspdev Docker image while mounting this
#   repository at /src.
#
# Usage:
#   ./pspdev.sh              -> opens an interactive bash shell
#   ./pspdev.sh make         -> runs make
#   ./pspdev.sh make clean   -> cleans the project
#   ./pspdev.sh bash         -> also opens an interactive shell
#
# Used by:
#   .vscode/tasks.json
#   scripts/ppsspp-run.sh
#   scripts/psplink-session.sh
#   scripts/psplink-rebuild-reload.sh
#   scripts/psplink-build-run.sh
#
# Environment:
#   None. Edit IMAGE below if the project should use a different toolchain.
#
# State:
#   Docker mounts the current working directory into the container at /src.

# Docker image and host uid/gid used so generated build files are owned by the
# calling user instead of root.
IMAGE="pspdev/pspdev:latest"
UIDGID="$(id -u):$(id -g)"

# With no arguments, provide an interactive toolchain shell for ad hoc commands.
if [ -z "$*" ]; then
    docker run --rm -it \
        -u "$UIDGID" \
        -v "$(pwd):/src" \
        -w /src \
        "$IMAGE" bash
else
    # With arguments, run that exact command inside the same project mount.
    docker run --rm \
        -u "$UIDGID" \
        -v "$(pwd):/src" \
        -w /src \
        "$IMAGE" "$@"
fi
