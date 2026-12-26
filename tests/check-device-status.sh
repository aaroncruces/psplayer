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
    82b249bb2899cd68cb81c9608991e8a06f6b13ab189448723bc97d64b6021a26
    a9adbf23b2b0e665704fba25724001cb0b48cfbff04708d7930ff222e514179c
    70151b9f249e869c3c93633df710bad7bcab8102d23f4ebb0ed8182cc22202a1
)
speakers=1fd0352612021dbf8b603717a45be0446e75fca5dc1b0e944d515a95b96f9d3b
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
