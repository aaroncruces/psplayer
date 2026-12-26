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

# Reuse the album between runs. The invalid JPEG stays in place for the
# PNG cases so every one of them also checks the fallback order.
for variant in priority png fallback gray gray_alpha oversized invalid crop adam7 progressive cmyk truncated; do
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
        crop|adam7)
            # The middle 168 columns must survive. If the crop starts at
            # x=0, a green strip will be visible at the left. Compare the
            # whole result so skipped rows in any Adam7 pass are apparent.
            interlace=None
            if [[ $variant == adam7 ]]; then interlace=PNG; fi
            magick -size 240x168 xc:lime -fill red -draw 'rectangle 36,0 119,167' \
                -fill blue -draw 'rectangle 120,0 203,167' \
                -interlace "$interlace" "png8:$album/cover.png"
            magick -size 84x168 xc:red xc:blue +append "$work/expected.png"
            expected=FF0000 ;;
        progressive)
            magick -size 512x512 xc:red -interlace Plane -quality 100 "$album/cover.jpg"
            expected=FF0000 ;;
        cmyk)
            magick -size 16x16 xc:blue -colorspace CMYK -quality 100 "$album/cover.jpg"
            expected=0000FF ;;
        truncated)
            # Remove the end marker from a real JPEG. A decoder can still
            # return plausible pixels here. The intact green PNG should win.
            head -c -2 "$work/red.jpg" > "$album/cover.jpg"
            magick -size 2x2 xc:lime "png24:$album/cover.png"
            expected=00FF00 ;;
    esac

    # The launcher checks audio through channel release. Keep its output
    # visible and use its unique capture directory for this run only.
    bash scripts/ppsspp-test.sh "$work/EBOOT.PBP" | tee "$work/$variant.log"
    run=$(sed -n 's/^Test screenshots and log in //p' "$work/$variant.log")
    # Sample inside the cover, away from the border and placeholder text.
    # Compare the six RGB digits even when the screenshot includes alpha.
    for frame in ready playing finished; do
        if [[ $variant == crop || $variant == adam7 ]]; then
            magick "$run/$frame.png" -crop 168x168+19+47 +repage "$work/actual.png"
            magick compare -metric AE "$work/expected.png" "$work/actual.png" null:
        fi
        pixel=$(magick "$run/$frame.png" -format '%[hex:p{45,75}]' info:)
        if [[ ${pixel:0:6} != "$expected" ]]; then
            echo "$variant $frame expected $expected, got $pixel" >&2
            exit 1
        fi
    done
    echo "$variant passed ($expected)"
done
