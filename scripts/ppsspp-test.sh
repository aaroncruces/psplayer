#!/usr/bin/env bash
# Run the MP3 player in a private Linux network namespace. PPSSPP's
# debugger listens on every interface, so expose only a private loopback.
# Usage: bash scripts/ppsspp-test.sh [--atrac|--adts|--aac|--wma|--formats|--missing-flac|--folders|--psp-music|--tabs|--resume|--exit] [path/to/EBOOT.PBP]
# The default uses the one-song demo. The optional folder test creates
# several files to exercise queue behavior. See specs/003-playback-tests.md.
set -euo pipefail
cd "$(dirname "$0")/.."
mode=demo
music_path=MUSIC
# Exit uses the same album but requests shutdown during active output.
case ${1:-} in
    --atrac) mode=atrac; shift ;;
    --adts) mode=adts; shift ;;
    --aac) mode=aac; shift ;;
    --wma) mode=wma; shift ;;
    --formats) mode=formats; shift ;;
    --missing-flac) mode=missing-flac; shift ;;
    --resume) mode=resume; shift ;;
    --tabs) mode=tabs; shift ;;
    --folders) mode=folders; shift ;;
    # Run the same playback and Back checks with only PSP/MUSIC present.
    --psp-music) mode=folders; music_path=PSP/MUSIC; shift ;;
    --exit) mode=exit; shift ;;
esac
eboot=$(realpath "${1:-release/EBOOT.PBP}")
theme="$(dirname "$eboot")/themes/classic"
artwork="$(dirname "$eboot")/codecs/artwork.prx"
test -f "$eboot" || { echo "Build PSPlayer before testing." >&2; exit 1; }
for tool in ffmpeg unshare ip ppsspp-headless node magick timeout; do
    command -v "$tool" >/dev/null || { echo "Missing test dependency: $tool" >&2; exit 1; }
done
mkdir -p tmp/ppsspp-tests
out=$(mktemp -d "$PWD/tmp/ppsspp-tests/run.XXXXXXXX")
mkdir -p "$out/.ppsspp/$music_path"
if [[ "$mode" == atrac ]]; then
    # Supply a local atracdenc binary. The player itself has no encoder.
    mkdir -p "$out/codecs"
    cp "$(dirname "$eboot")/codecs/at1.prx" "$(dirname "$eboot")/codecs/at3.prx" "$out/codecs/"
    cp "$eboot" "$out/EBOOT.PBP"
    eboot="$out/EBOOT.PBP"
    music="$out/.ppsspp/$music_path"
    cp tests/fixtures/demo/cover.jpg "$music/"
    ffmpeg -v error -nostdin -f lavfi -i 'sine=frequency=440:duration=6:sample_rate=44100' -ac 2 "$out/tone.wav"
    "${ATRACDENC:-atracdenc}" -e atrac1 -i "$out/tone.wav" -o "$out/tone.aea" >>"$out/encode.log" 2>&1
    for type in atrac3 atrac3plus; do
        for ext in oma at3; do
            "${ATRACDENC:-atracdenc}" -e "$type" -i "$out/tone.wav" -o "$out/$type.$ext" >>"$out/encode.log" 2>&1
        done
    done
    # Repeat the middle of the tone so accelerated emulation has time
    # to inspect the live speaker banks. Update both RIFF byte counts.
    python3 - "$out" "$music" <<'PY'
import sys
from pathlib import Path
source, music = map(Path, sys.argv[1:])
for index, codec, width in [(1, 'atrac3', 384), (2, 'atrac3plus', 2048)]:
    oma = (source / (codec + '.oma')).read_bytes()
    riff = bytearray((source / (codec + '.at3')).read_bytes())
    start = riff.index(b'data') + 8
    assert oma[96:] == riff[start:]
    packets = oma[96 + 4 * width:-4 * width] * 35
    (music / f'{index} Test.oma').write_bytes(oma[:96] + packets)
    riff[start:] = packets
    riff[4:8] = (len(riff) - 8).to_bytes(4, 'little')
    riff[start-4:start] = len(packets).to_bytes(4, 'little')
    (music / f'{index+2} Test.AT3').write_bytes(riff)
# Mono stores one sound unit per packet. Keep just the left unit.
aea = (source / 'tone.aea').read_bytes()
header = bytearray(aea[:2048])
units = aea[2048 + 4 * 424:-4 * 424] * 35
for channels in (2, 1):
    header[264] = channels
    header[260:264] = (len(units) // 424 * channels).to_bytes(4, 'little')
    payload = units if channels == 2 else b''.join(units[i:i+212] for i in range(0, len(units), 424))
    (music / f'{7-channels} MiniDisc.AEA').write_bytes(header + payload)
(music / '7 Broken.aa3').write_bytes(oma[:-1])
PY
    cp tests/fixtures/demo/track.mp3 "$music/8 Recovery.mp3"
elif [[ "$mode" == aac || "$mode" == adts ]]; then
    # The installed decoder is a sibling of the player. Test title and
    # cover loading alongside it, with metadata before and after the music.
    mkdir -p "$out/codecs"
    cp "$(dirname "$eboot")/codecs/aac.prx" "$out/codecs/"
    cp "$eboot" "$out/EBOOT.PBP"
    eboot="$out/EBOOT.PBP"
    music="$out/.ppsspp/$music_path"
    cp tests/fixtures/demo/cover.jpg "$music/"
    for hz in 44100 48000; do
        flags=0
        if [[ $hz == 44100 ]]; then flags=+faststart; fi
        ffmpeg -v error -nostdin -f lavfi -i "sine=frequency=440:duration=180:sample_rate=$hz" \
            -ac 2 -c:a aac -profile:a aac_low -b:a 192k -movflags "$flags" \
            -metadata title="Tone $hz" -metadata artist="PSPlayer" -metadata album="AAC test" \
            "$music/1 Test $hz.M4A"
        # Remux the same packets. One .aac has ID3 and one begins directly
        # with the seven-byte ADTS header. Keep only the selected layout.
        if [[ $mode == adts ]]; then
            tags=0
            if [[ $hz == 44100 ]]; then tags=1; fi
            ffmpeg -v error -nostdin -i "$music/1 Test $hz.M4A" -c:a copy \
                -write_id3v2 "$tags" -metadata TLEN=180000 "$music/1 Test $hz.AAC"
            mv "$music/1 Test $hz.M4A" "$out/"
        fi
    done
    # The same extension can contain lossless audio. Never send it to AAC.
    ffmpeg -v error -nostdin -f lavfi -i 'sine=frequency=440:duration=1' -ac 2 -c:a alac "$music/2 Lossless.m4a"
    cp tests/fixtures/demo/track.mp3 "$music/3 Recovery.mp3"
elif [[ "$mode" == wma ]]; then
    # The emulator lacks the firmware ASF reader. Leave out the module
    # so selecting a WMA must fail safely. An MP3 below it must still play.
    cp "$eboot" "$out/EBOOT.PBP"
    eboot="$out/EBOOT.PBP"
    music="$out/.ppsspp/$music_path"
    for hz in 44100 48000; do
        ffmpeg -v error -nostdin -f lavfi -i "sine=frequency=440:duration=10:sample_rate=$hz" \
            -ac 2 -c:a wmav2 -b:a 128k -metadata title="Test $hz" -metadata artist="PSPlayer" \
            -metadata album="WMA check" "$music/1 Test $hz.WMA"
    done
    cp tests/fixtures/demo/track.mp3 "$music/2 Recovery.mp3"
    # Both WMA selections must show the folder cover even if opening fails.
    cp tests/fixtures/demo/cover.jpg "$music/"
elif [[ "$mode" == formats || "$mode" == missing-flac ]]; then
    # One row per reader and speed. A local album can replace the tones
    # without putting any of the owner's music under version control.
    cp "$eboot" "$out/EBOOT.PBP"
    # Reproduce the installed folder layout. The missing-module test
    # deliberately runs the same executable without this sibling file.
    if [[ "$mode" == formats ]]; then
        mkdir -p "$out/codecs"
        cp "$(dirname "$eboot")/codecs/flac.prx" "$out/codecs/"
    fi
    eboot="$out/EBOOT.PBP"
    # The first FLAC needs artwork while its audio module is resident.
    # The five later rows share the very same folder and finished page.
    cp tests/fixtures/demo/cover.jpg "$out/.ppsspp/$music_path/"
    index=0
    for codec in flac wav mp3; do
        for hz in 44100 48000; do
            dest="$out/.ppsspp/$music_path/$((++index)) Test $hz.$codec"
            if [[ -n "${PSPLAYER_FORMATS:-}" ]]; then
                source=("$PSPLAYER_FORMATS/${codec^^} $hz/${PSPLAYER_NUMBER:-01} - "*."$codec")
                cp "${source[0]}" "$dest"
            else
                case $codec in
                    mp3) options=(-b:a 320k) ;;
                    flac) options=(-sample_fmt s16 -frame_size 4608) ;;
                    wav) options=(-c:a pcm_s16le) ;;
                esac
                ffmpeg -v error -nostdin -f lavfi -i "sine=frequency=440:duration=300:sample_rate=$hz" \
                    -ac 2 "${options[@]}" "$dest"
            fi
        done
    done
elif [[ "$mode" != folders && "$mode" != tabs && "$mode" != resume ]]; then
    if [[ ! -f "$(dirname "$eboot")/demo/track.mp3" ]]; then
        cp "$eboot" "$out/EBOOT.PBP"
        cp -R tests/fixtures/demo "$out/demo"
        eboot="$out/EBOOT.PBP"
    fi
else
    # Isolate the separate queue stress test from the one-song demo.
    cp "$eboot" "$out/EBOOT.PBP"
    eboot="$out/EBOOT.PBP"
    music="$out/.ppsspp/$music_path"
    mkdir -p "$music/Album"
    ffmpeg -nostdin -v error -i tests/fixtures/demo/track.mp3 -t 5.36 -ar 44100 -ac 2 \
        -b:a 192k "$music/Album/First song.mp3"
    ffmpeg -nostdin -v error -f lavfi -i 'sine=frequency=440:duration=600:sample_rate=44100' \
        -ac 2 -b:a 64k "$music/Album/Test tone.mp3"
    ffmpeg -nostdin -v error -f lavfi -i 'sine=frequency=220:duration=1:sample_rate=44100' \
        -ac 2 -b:a 128k "$music/Album/Very short.mp3"
    # Resume at 05:00 (300 = 0x012c, low byte first). The first 290
    # seconds have half the pitch so a false clock cannot pass the test.
    # An earlier filename also moves the saved song from row two to three.
    if [[ "$mode" == resume ]]; then
        mkdir -p "$out/store"
        printf 'PS1P\054\001\000\000ms0:/MUSIC/Album/Test tone.mp3\000' > "$out/store/session.bin"
        cp "$music/Album/First song.mp3" "$music/Album/Added.mp3"
        ffmpeg -nostdin -y -v error -f lavfi -i 'sine=frequency=220:duration=290:sample_rate=44100' \
            -f lavfi -i 'sine=frequency=440:duration=310:sample_rate=44100' \
            -filter_complex '[0:a][1:a]concat=n=2:v=0:a=1' -ac 2 -q:a 5 "$music/Album/Test tone.mp3"
    fi
    cp "$music/Album/Very short.mp3" "$music/Solo.mp3"
    printf 'ID3\004\000\000\177\177\177\177' > "$music/Unsupported.mp3"
    printf 'invalid' > "$music/Wrong.mp3"
fi
# The emulator changes the working directory to the executable's folder.
# The installed demo may deliberately omit the reader to test a cache hit.
if [[ "$eboot" == "$out/EBOOT.PBP" && -f "$artwork" ]]; then
    mkdir -p "$out/codecs"
    cp "$artwork" "$out/codecs/"
fi
# Copy the same per-tab files as the PSP, including incomplete test themes.
# The debugger also uses these copies to verify their VRAM locations.
for atlas in "$theme/buttons.rgba4444" "$theme/symbols.rgba4444" "$theme/formats.rgba4444" "$theme/"*.rgb565 "$theme/colors.rgba8888"; do
    if [[ -f "$atlas" ]]; then
        mkdir -p "$out/themes/classic"
        cp "$atlas" "$out/themes/classic/"
    fi
done
echo "Test screenshots and log in $out"
exec unshare --user --map-root-user --net bash -eu -s -- "$out" "$eboot" "$mode" <<'TEST'
ip link set lo up
export HOME="$1" XDG_CONFIG_HOME="$1/config" XDG_CACHE_HOME="$1/cache"
# Retain command transitions and sleeping waits. Logging both successful
# permission checks per block would more than double the folder test log.
ppsspp-headless --graphics=software --debugger=28701 --log --timeout=1800 \
    "$2" > >(grep --line-buffered -E '^E |sceKernel(LoadModule|StartModule|StopModule|UnloadModule|CreateEventFlag|CreateThread|DeleteThread|DeleteEventFlag|ClearEventFlag|SetEventFlag|WaitThreadEnd|ExitGame)|sceKernelWaitEventFlag.*: wait|sceKernelDelayThread\(00004e20|sceAudiocodec|sceAudioSRC|sceMp3(Init|Decode|ReleaseMp3Handle|TermResource)|Setting latched framebuffer|=sceGeListEnQueue' >"$1/ppsspp.log") 2>&1 &
pid=$!
trap 'kill "$pid" 2>/dev/null || true; wait "$pid" || true' EXIT
for attempt in {1..100}; do
    kill -0 "$pid" 2>/dev/null || { cat "$1/ppsspp.log" >&2; exit 1; }
    if (echo >/dev/tcp/127.0.0.1/28701) 2>/dev/null; then break; fi
    sleep 0.05
done
timeout 45 node tests/ppsspp-navigation.mjs "$1" "$3"
TEST
