#!/usr/bin/env bash
# Build six private albums from one folder of MP3s. Keep the source untouched.
# Run from the project root with the source album directory as the argument.
set -euo pipefail
source_dir=${1:?Supply the source album directory}
root=tests/fixtures/formats
shopt -s nullglob nocaseglob
tracks=("$source_dir"/*.mp3)
(( ${#tracks[@]} )) || { echo "No MP3 tracks" >&2; exit 1; }
for hz in 44100 48000; do
    for codec in mp3 flac wav; do
        album="$root/${codec^^} $hz"
        mkdir -p "$album"
        if [[ -f "$source_dir/cover.jpg" ]]; then
            cp -n "$source_dir/cover.jpg" "$album/"
        fi
        case $codec in
            mp3) options=(-c:a libmp3lame -b:a 320k -id3v2_version 3) ;;
            flac) options=(-c:a flac -sample_fmt s16 -frame_size 4096) ;;
            wav) options=(-c:a pcm_s16le) ;;
        esac
        for song in "${tracks[@]}"; do
            name=${song##*/}
            dest="$album/${name%.*}.$codec"
            [[ ! -e "$dest" ]] || { echo "Already exists: $dest" >&2; exit 1; }
            # Leave the original bits intact whenever the MP3 already matches.
            stream=$(ffprobe -v error -select_streams a:0 -of csv=p=0 \
                -show_entries stream=codec_name,sample_rate,channels,bit_rate "$song" | head -1)
            if [[ $codec == mp3 && $stream == "mp3,$hz,2,320000"* ]]; then
                cp -n "$song" "$dest"
            else
                ffmpeg -nostdin -n -v error -xerror -i "$song" -map 0:a:0 -map_metadata 0 \
                    -ac 2 -ar "$hz" "${options[@]}" "$dest"
            fi
            # Decode the whole output so a broken tail cannot pass a header check.
            ffmpeg -nostdin -v error -xerror -i "$dest" -map 0:a:0 -f null -
            ffprobe -v error -select_streams a:0 -of csv=p=0 \
                -show_entries stream=codec_name,sample_rate,channels,bit_rate,bits_per_sample:format=filename "$dest"
        done
    done
done
