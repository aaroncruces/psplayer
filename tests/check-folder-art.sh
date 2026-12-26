#!/usr/bin/env bash
# Run the normal MP3 test with known cover pixels. All EBOOT and album
# copies live in a private directory so the user's music stays untouched.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p tmp/ppsspp-tests
work=$(mktemp -d "$PWD/tmp/ppsspp-tests/covers.XXXXXXXX")
cp release/EBOOT.PBP "$work/"
album="$work/demo"
mkdir "$album"
cp tests/fixtures/demo/track.mp3 "$album/"

# Each case supplies its own PNG. Move the JPEG aside for the PNG-only
# case and replace it with deliberately invalid bytes for the remaining runs.
for variant in priority png fallback gray gray_alpha oversized invalid; do
    case "$variant" in
        priority)
            magick -size 2x2 xc:red -quality 100 "$album/cover.jpg"
            magick -size 2x2 xc:blue "png24:$album/cover.png"
            expected=FF0000 ;;
        png)
            mv "$album/cover.jpg" "$work/red.jpg"
            # Exercise the inclusive 512-pixel limit with an opaque RGB PNG.
            magick -size 512x512 xc:blue "png24:$album/cover.png"
            expected=0000FF ;;
        fallback)
            printf 'broken JPEG' > "$album/cover.jpg"
            # Half-opaque red over white yields (255,127,127) before RGB565.
            magick -size 2x2 xc:'#ff000080' "png32:$album/cover.png"
            expected=FF7D7B ;;
        gray)
            # PNG type 0 stores brightness alone. Type 4 below adds opacity.
            magick -size 2x2 xc:'#808080' -depth 8 -define png:color-type=0 "$album/cover.png"
            expected=848284 ;;
        gray_alpha)
            magick -size 2x2 xc:'#00000080' -depth 8 -define png:color-type=4 "$album/cover.png"
            expected=7B7D7B ;;
        oversized)
            magick -size 513x2 xc:blue "png24:$album/cover.png"
            expected=DFE4E8 ;;
        invalid)
            printf 'broken PNG' > "$album/cover.png"
            expected=DFE4E8 ;;
    esac

    # The launcher checks audio through channel release. Keep its output
    # visible and use its unique capture directory for this run only.
    bash scripts/ppsspp-test.sh "$work/EBOOT.PBP" | tee "$work/$variant.log"
    run=$(sed -n 's/^Test screenshots and log in //p' "$work/$variant.log")
    # Sample inside the cover, away from the border and placeholder text.
    # Compare the six RGB digits even when the screenshot includes alpha.
    for frame in ready playing finished; do
        pixel=$(magick "$run/$frame.png" -format '%[hex:p{45,75}]' info:)
        if [[ ${pixel:0:6} != "$expected" ]]; then
            echo "$variant $frame expected $expected, got $pixel" >&2
            exit 1
        fi
    done
    echo "$variant passed ($expected)"
done
