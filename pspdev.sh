#!/usr/bin/env bash
# Use the same host-side asset preparation for all Docker build entry points.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")"
source scripts/sdk-image.sh
options=(--rm -u "$(id -u):$(id -g)" -v "$PWD:/src" -w /src)
if (( $# == 0 )); then
    options+=(-it)
    set -- bash
elif [[ "$1" == make ]]; then
    # The PSP SDK container does not contain ImageMagick or Python.
    goals=()
    build=tmp
    release=release
    for arg in "${@:2}"; do
        case "$arg" in
            BUILD_DIR=*) build="${arg#*=}" ;;
            RELEASE_DIR=*) release="${arg#*=}" ;;
            -*|*=*) ;;
            *) goals+=("$arg") ;;
        esac
    done
    for goal in "${goals[@]:-all}"; do
        case "$goal" in
            all|rebuild|usb-input|volume-test|volume-preview|runtime_theme_assets|*/EBOOT.PBP)
                ./scripts/prepare-theme-assets.sh "$build" "$release"
                break ;;
        esac
    done
    # Prepare the small lookup table on the host too. Keep it separate
    # from the theme so a direct scalable.prx build works without PNGs.
    tables="$build/codecs/aac_tables.inc"
    if [[ "${goals[*]}" != clean && ( scripts/aac-tables.py -nt "$tables" ||
          src/third_party/ffmpeg-0.8.2/libavcodec/aactab.c -nt "$tables" ) ]]; then
        mkdir -p "$build/codecs"
        python3 -B scripts/aac-tables.py > "$tables.new"
        mv "$tables.new" "$tables"
    fi
    options+=(-e PSPLAYER_ASSETS_READY=1)
fi
exec docker run "${options[@]}" "$PSPDEV_DOCKER_IMAGE" "$@"
