#!/usr/bin/env bash
# Check just the 272 by 20 pixel indicator row. Ignoring the clock lets
# the real MP3 play at the emulator's own speed. The normal player must
# omit the volume bar when the optional reader is unavailable.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p tmp/ppsspp-tests
work=$(mktemp -d "$PWD/tmp/ppsspp-tests/status.XXXXXXXX")
cp -R tests/fixtures/demo "$work/demo"
mkdir -p "$work/themes"
cp -R tmp/themes/classic "$work/themes/"

# Reference RGB crops from the reviewed PPSSPP frames. The preview shows
# muted speakers, headphones at 18 and speakers at 30 with HOLD engaged.
preview=(
    dfe373fadecfb315f951c97a96383f542e8cb225593fc43cbb970252937c763e
    43b882d8c3f319d0091147aafc789fd692c90c837281ac95a4a7cdba25c37ff3
    5d68232fec18ad6cd3008cf1f8cade5e67e82bcaa113db77de6b070c58b4b294
)
speakers=1af657b9fbf10893c885a1e74ed7e5e938dd2a68498d4c32df2ec07e55ca0588
for app in psplayer psplayer-preview; do
    # Place each PRX alongside the demo so both get the same music.
    cp "tmp/$app.prx" "$work/"
    bash scripts/ppsspp-test.sh "$work/$app.prx" | tee "$work/$app.log"
    run=$(sed -n 's/^Test screenshots and log in //p' "$work/$app.log")
    index=0
    for frame in ready playing finished; do
        expected=$speakers
        if [[ $app == psplayer-preview ]]; then expected=${preview[index]}; fi
        # Compare the three color channels, independent of PNG metadata.
        actual=$(magick "$run/$frame.png" -crop 272x20+200+199 +repage -depth 8 rgb:- | sha256sum)
        if [[ ${actual%% *} != "$expected" ]]; then
            echo "Unexpected indicator row in $run/$frame.png" >&2
            exit 1
        fi
        index=$((index + 1))
    done
    echo "$app indicator checks passed"
done
