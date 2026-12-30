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
    c6741d3b7e80a46311d045e39c565b8374730214932ca797c3ff9b3033527c22
    84a98669d83d9c7c90d24406e7337295d60fa3382e2a914891ce15d22711cd06
    b6b42b77d5936b3b2a01ce09eb6c7950967c4ef2837e9671e5a8688786186dc6
)
speakers=6690707b9e95de1dacc6f6ad1c1c89e389675606be9ff4e0789ea25267bc6654
for app in psplayer psplayer-preview; do
    # Place each PRX alongside the demo so both get the same music.
    cp "tmp/$app.prx" "$work/"
    YAPMP_TEST_METER=1 bash scripts/ppsspp-test.sh "$work/$app.prx" | tee "$work/$app.log"
    run=$(sed -n 's/^Test screenshots and log in //p' "$work/$app.log")
    index=0
    # Finished clears the queue. The navigation test checks that full frame.
    for frame in ready playing paused; do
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
