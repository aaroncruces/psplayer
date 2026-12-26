#!/usr/bin/env bash
# Run the MP3 player in a private Linux network namespace. PPSSPP's
# debugger listens on every interface, so expose only a private loopback.
# Usage: bash scripts/ppsspp-test.sh [--folders|--psp-music|--exit] [path/to/EBOOT.PBP]
# The default uses the one-song demo. The optional folder test creates
# several files to exercise queue behavior. See specs/003-playback-tests.md.
set -euo pipefail
cd "$(dirname "$0")/.."
mode=demo
music_path=MUSIC
# Exit uses the same album but requests shutdown during active output.
case ${1:-} in
    --folders) mode=folders; shift ;;
    # Run the same playback and Back checks with only PSP/MUSIC present.
    --psp-music) mode=folders; music_path=PSP/MUSIC; shift ;;
    --exit) mode=exit; shift ;;
esac
eboot=$(realpath "${1:-release/EBOOT.PBP}")
atlas="$(dirname "$eboot")/themes/classic/icons.rgba4444"
test -f "$eboot" || { echo "Build PSPlayer before testing." >&2; exit 1; }
for tool in ffmpeg unshare ip ppsspp-headless node magick timeout; do
    command -v "$tool" >/dev/null || { echo "Missing test dependency: $tool" >&2; exit 1; }
done
mkdir -p tmp/ppsspp-tests
out=$(mktemp -d "$PWD/tmp/ppsspp-tests/run.XXXXXXXX")
mkdir -p "$out/.ppsspp/$music_path"
if [[ "$mode" != folders ]]; then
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
    cp "$music/Album/Very short.mp3" "$music/Solo.mp3"
    printf 'ID3\004\000\000\177\177\177\177' > "$music/Unsupported.mp3"
    printf 'invalid' > "$music/Wrong.mp3"
fi
# The emulator changes the working directory to the executable's folder.
# Give staged copies their own Classic file. The debugger also reads a
# reference from the output directory when checking each hidden margin.
if [[ -f "$atlas" ]]; then
    mkdir -p "$out/themes/classic"
    cp "$atlas" "$out/themes/classic/"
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
