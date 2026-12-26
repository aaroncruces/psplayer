#!/usr/bin/env bash
# Check just the 265 by 12 pixel indicator row. Ignoring the clock lets
# the real MP3 play at the emulator's own speed. The normal player must
# omit the volume bar when the optional reader is unavailable.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p tmp/ppsspp-tests
work=$(mktemp -d "$PWD/tmp/ppsspp-tests/status.XXXXXXXX")
cp -R tests/fixtures/demo "$work/demo"

# Reference RGB crops from the reviewed PPSSPP frames. The preview shows
# muted speakers, headphones at 18 and speakers at 30 with HOLD engaged.
preview=(
    125aa96d1c6539c0d7eefafe1b3c843b0d840494c24436858a413bcd2147f88d
    598ab6b3281bd6b923fa5fe1e25dd297ada33dfaed3dff3dad1198e1ff8f4fcf
    1093e58cb2b7c978d3571c5c29e4625b380eb02dbbb51a898c903b0ebdbd1d24
)
speakers=84c3dd54b4f585f395de3b457ea56b490a1780fc13ff9c45bbaf580faa097cc2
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
        actual=$(magick "$run/$frame.png" -crop 265x12+207+203 +repage -depth 8 rgb:- | sha256sum)
        if [[ ${actual%% *} != "$expected" ]]; then
            echo "Unexpected indicator row in $run/$frame.png" >&2
            exit 1
        fi
        index=$((index + 1))
    done
    echo "$app indicator checks passed"
done
