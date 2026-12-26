#!/usr/bin/env bash
# Run the MP3 player in a private Linux network namespace. PPSSPP's
# debugger listens on every interface, so expose only a private loopback.
# Usage: bash scripts/ppsspp-test.sh [--folders|--exit|--home] [path/to/EBOOT.PBP]
# The default uses the one-song demo. The optional folder test creates
# several files to exercise queue behavior. See specs/003-playback-tests.md.
set -euo pipefail
cd "$(dirname "$0")/.."
mode=demo
# Exit uses the same album but requests shutdown during active output.
case ${1:-} in
    --folders) mode=folders; shift ;;
    --exit) mode=exit; shift ;;
    --home) mode=home; shift ;;
esac
eboot=$(realpath "${1:-release/EBOOT.PBP}")
test -f "$eboot" || { echo "Build PSPlayer before testing." >&2; exit 1; }
for tool in ffmpeg unshare ip ppsspp-headless node magick timeout; do
    command -v "$tool" >/dev/null || { echo "Missing test dependency: $tool" >&2; exit 1; }
done
mkdir -p tmp/ppsspp-tests
out=$(mktemp -d "$PWD/tmp/ppsspp-tests/run.XXXXXXXX")
mkdir -p "$out/.ppsspp/MUSIC"
if [[ "$mode" == home ]]; then
    # Keep the user's theme and demo out of this test. Both images change
    # color on every row so a missing or repeated row leaves a visible seam.
    cp "$eboot" "$out/EBOOT.PBP"
    eboot="$out/EBOOT.PBP"
    python3 - "$out/themes/default/images/backgrounds" <<'PY'
from pathlib import Path
import struct
import sys

folder = Path(sys.argv[1])
folder.mkdir(parents=True)
for name, rows in (("generic_screen_background_512x512.rgb565", 512),
                   ("home_menu_background_512x256.rgba4444", 256)):
    # Pack one 16-bit color per pixel in PSP byte order. Vary columns too
    # so an incorrect distance between row starts also changes the image.
    with (folder / name).open("wb") as image:
        for y in range(rows):
            image.write(struct.pack("<512H", *((y * 2079 + x * 521) & 65535 for x in range(512))))
PY
elif [[ "$mode" != folders ]]; then
    if [[ ! -f "$(dirname "$eboot")/demo/track.mp3" ]]; then
        cp "$eboot" "$out/EBOOT.PBP"
        cp -R tests/fixtures/demo "$out/demo"
        eboot="$out/EBOOT.PBP"
    fi
else
    # Isolate the separate queue stress test from the one-song demo.
    cp "$eboot" "$out/EBOOT.PBP"
    eboot="$out/EBOOT.PBP"
    music="$out/.ppsspp/MUSIC"
    mkdir -p "$music/Album"
    ffmpeg -nostdin -v error -i tests/fixtures/demo/track.mp3 -t 5.36 -ar 44100 -ac 2 \
        -b:a 192k "$music/Album/First song.mp3"
    ffmpeg -nostdin -v error -f lavfi -i 'sine=frequency=440:duration=600:sample_rate=44100' \
        -ac 2 -b:a 64k "$music/Album/Test tone.mp3"
    ffmpeg -nostdin -v error -f lavfi -i 'sine=frequency=220:duration=1:sample_rate=44100' \
        -ac 2 -b:a 128k "$music/Album/Very short.mp3"
    cp "$music/Album/Very short.mp3" "$music/Solo.mp3"
    printf 'ID3\004\000\000\177\177\177\177' > "$music/Unsupported.mp3"
    printf 'invalid' > "$music/Wrong.mp3"
fi
echo "Test screenshots and log in $out"
exec unshare --user --map-root-user --net bash -eu -s -- "$out" "$eboot" "$mode" <<'TEST'
ip link set lo up
export HOME="$1" XDG_CONFIG_HOME="$1/config" XDG_CACHE_HOME="$1/cache"
# Retain command transitions and sleeping waits. Logging both successful
# permission checks per block would more than double the folder test log.
ppsspp-headless --graphics=software --debugger=28701 --log --timeout=1800 \
    "$2" > >(grep --line-buffered -E '^E |sceKernel(CreateEventFlag|CreateThread|DeleteThread|DeleteEventFlag|ClearEventFlag|SetEventFlag|WaitThreadEnd|ExitGame)|sceKernelWaitEventFlag.*: wait|sceKernelDelayThread\(00004e20|sceAudioSRC|sceMp3(Init|Decode|ReleaseMp3Handle|TermResource)|Setting latched framebuffer|=sceGeListEnQueue' >"$1/ppsspp.log") 2>&1 &
pid=$!
trap 'kill "$pid" 2>/dev/null || true; wait "$pid" || true' EXIT
for attempt in {1..100}; do
    kill -0 "$pid" 2>/dev/null || { cat "$1/ppsspp.log" >&2; exit 1; }
    if (echo >/dev/tcp/127.0.0.1/28701) 2>/dev/null; then break; fi
    sleep 0.05
done
timeout 45 node tests/ppsspp-navigation.mjs "$1" "$3"
TEST
