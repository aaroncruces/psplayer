#!/usr/bin/env bash
# Run the normal MP3 test with known cover pixels. All EBOOT and album
# copies live in a private directory so the user's music stays untouched.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p tmp/ppsspp-tests
work=$(mktemp -d "$PWD/tmp/ppsspp-tests/covers.XXXXXXXX")
cp release/EBOOT.PBP "$work/"
mkdir -p "$work/themes" "$work/codecs"
cp release/codecs/artwork.prx "$work/codecs/"
cp -R release/themes/classic "$work/themes/"
album="$work/demo"
mkdir "$album"
cp tests/fixtures/demo/track.mp3 "$album/"

# Run just the large covers during JPEG work, or include them in the full
# suite. The original invalid JPEG stays in place through the PNG cases.
variants=(priority cached corrupt partial png fallback gray gray_alpha oversized invalid crop adam7 progressive cmyk truncated)
if [[ ${1:-} == --large-jpeg ]]; then variants=(); fi
for variant in "${variants[@]}" large_baseline large_progressive jpeg_suffix jpeg_budget jpeg_limit; do
    case "$variant" in
        priority)
            magick -size 2x2 xc:red -quality 100 "$album/cover.jpg"
            magick -size 2x2 xc:blue "png24:$album/cover.png"
            expected=FF0000 ;;
        cached)
            # A fresh process must draw the red JPEG without its decoder.
            # Even rewriting identical bytes would change this timestamp.
            entry=("$work"/cache/artwork/*.art)
            [[ ${#entry[@]} == 1 && -s ${entry[0]} ]]
            touch -t 200001010000 "${entry[0]}"
            mv "$work/codecs/artwork.prx" "$work/reader.off"
            expected=FF0000 ;;
        corrupt)
            mv "$work/reader.off" "$work/codecs/artwork.prx"
            # Change a visible color without changing the file length.
            printf '\000\000' | dd of="${entry[0]}" bs=1 seek=1130 conv=notrunc status=none
            expected=FF0000 ;;
        partial)
            # Simulate a short payload with an intact header.
            truncate -s 4096 "${entry[0]}"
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
            expected=DEE7EF ;;
        invalid)
            printf 'broken PNG' > "$album/cover.png"
            expected=DEE7EF ;;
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
        large_baseline|large_progressive)
            # Match the two formats seen on the PSP. Full-resolution color
            # channels exercise the larger progressive working set. Split the
            # picture at a JPEG block boundary so both halves stay solid.
            interlace=None
            if [[ $variant == large_progressive ]]; then interlace=Plane; fi
            magick -size 600x1200 xc:red xc:blue +append -sampling-factor 4:4:4 \
                -interlace "$interlace" -quality 100 "$album/cover.jpg"
            magick -size 84x168 xc:red xc:blue +append "$work/expected.png"
            expected=FF0000 ;;
        jpeg_suffix)
            # The longer spelling should win over PNG. A tall photo also
            # checks that scaling considers height as well as width.
            mv "$album/cover.jpg" "$work/progressive.jpg"
            magick -size 512x2049 xc:blue -quality 100 "$album/cover.jpeg"
            magick -size 2x2 xc:lime "png24:$album/cover.png"
            expected=0000FF ;;
        jpeg_budget)
            # The progressive workspace estimate exceeds the budget even
            # though the reduced output could fit. Use the green fallback.
            mv "$album/cover.jpeg" "$work/tall.jpeg"
            magick -size 1600x1600 xc:red -interlace Plane -quality 100 "$album/cover.jpg"
            expected=00FF00 ;;
        jpeg_limit)
            # One column beyond 4096 still needs 513 at one eighth size.
            magick -size 4097x128 xc:red -quality 100 "$album/cover.jpg"
            expected=00FF00 ;;
    esac

    # The launcher checks audio through channel release. Keep its output
    # visible and use its unique capture directory for this run only.
    # Detect any new file, including hidden cache files, or changes to the
    # MP3 or its cover. Keep the comparison records outside the album.
    find "$album" -type f -exec sha256sum {} + | sort > "$work/before"
    bash scripts/ppsspp-test.sh "$work/EBOOT.PBP" | tee "$work/$variant.log"
    find "$album" -type f -exec sha256sum {} + | sort > "$work/after"
    cmp "$work/before" "$work/after"
    run=$(sed -n 's/^Test screenshots and log in //p' "$work/$variant.log")
    case "$variant" in
        cached)
            [[ $(stat -c %y "${entry[0]}") == 2000-* ]]
            ! grep -q 'artwork.prx' "$run/ppsspp.log" || exit 1 ;;
        priority|corrupt|partial|png)
            # Follow the actual module ID from startup to removal. The
            # decoder's workspace must disappear before normal playback.
            module=$(sed -n "s/.*sceKernelStartModule(\([^,]*\),.*'PSPlayerArt'.*/\1/p" "$run/ppsspp.log")
            [[ -n "$module" ]]
            grep -Fq "sceKernelUnloadModule($module)" "$run/ppsspp.log"
            [[ ! -e "$work/cache/artwork/pending.tmp" ]] ;;
    esac
    # Sample inside the cover, away from the border and placeholder text.
    # Compare the six RGB digits even when the screenshot includes alpha.
    for frame in ready playing finished; do
        if [[ $variant == crop || $variant == adam7 || $variant == large_* ]]; then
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
