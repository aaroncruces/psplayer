#!/usr/bin/env bash
# Build a private Kaizin listening test from the existing WAV comparison.
# Keep the packet counts on the PC. Only the songs and cover go on the PSP.
set -euo pipefail
cd "$(dirname "$0")/.."
source_dir="tests/fixtures/formats/WAV 44100"
album="tests/fixtures/formats/WMA 44100"
mkdir -p tmp/wma
work=$(mktemp -d tests/fixtures/formats/.wma.XXXXXXXX)
trap 'rm -rf -- "$work"' EXIT
shopt -s nullglob
songs=("$source_dir"/*.wav)
[[ ${#songs[@]} == 14 ]] || { echo "Expected 14 WAV tracks" >&2; exit 1; }
# A repeated run verifies the existing album and rebuilds just the list.
# Stage new files together so a failed encode leaves no partial album.
dir=$album
if [[ ! -e $album ]]; then
    dir=$work/album
    mkdir "$dir"
    cp "$source_dir/cover.jpg" "$dir/"
fi
cmp "$source_dir/cover.jpg" "$dir/cover.jpg"
for wav in "${songs[@]}"; do
    name=$(basename "$wav" .wav).wma
    [[ $name =~ ^[0-9]{2}\ -\ [a-zA-Z0-9\ ]+\.wma$ && ${#name} -lt 64 ]] || exit 1
    file=$dir/$name
    if [[ $dir != "$album" ]]; then
        ffmpeg -nostdin -v error -xerror -n -i "$wav" -map 0:a:0 -map_metadata 0 \
            -ar 44100 -ac 2 -c:a wmav2 -b:a 128k "$file"
    fi
    # Check every packet before trusting its count as the PSP stopping point.
    ffmpeg -nostdin -v error -xerror -i "$file" -map 0:a:0 -f null -
    info=$(ffprobe -v error -select_streams a:0 -count_packets \
        -show_entries stream=codec_name,sample_rate,channels,bit_rate,nb_read_packets \
        -of csv=p=0 "$file")
    [[ $info =~ ^wmav2,44100,2,128000,([1-9][0-9]{0,4})$ ]] || exit 1
    printf '%s %s\n' "${BASH_REMATCH[1]}" "$name" >> "$work/album.txt"
done
if [[ $dir != "$album" ]]; then
    mv -Tn "$dir" "$album"
    [[ ! -e $dir ]] || exit 1
fi
mv "$work/album.txt" tmp/wma/album.txt
cat tmp/wma/album.txt
# Give the isolated Classic screen its own GPU-ready copy of the cover.
# The PSP stores red in the low five bits, called bgr565le by FFmpeg.
ffmpeg -nostdin -v error -xerror -i "$album/cover.jpg" -frames:v 1 \
    -vf 'scale=168:168,pad=256:256:0:0' -pix_fmt bgr565le -f rawvideo "$work/cover.rgb565"
[[ $(wc -c < "$work/cover.rgb565") == 131072 ]]
mv "$work/cover.rgb565" tmp/wma/cover.rgb565
