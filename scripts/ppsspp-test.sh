#!/usr/bin/env bash
# Run the MP3 player in a private Linux network namespace. PPSSPP's
# debugger listens on every interface, so expose only a private loopback.
# Usage: bash scripts/ppsspp-test.sh [--ffmpeg|--japanese|--embedded|--artwork|--mono|--wav|--flac|--opus|--vorbis|--ogg|--matroska|--webm|--atrac|--aac-main|--aac-ltp|--he-aac|--mp4|--mp4-mono|--adts-mono|--aac-mono|--adts|--aac|--wma|--formats|--missing-flac|--folders|--psp-music|--tabs|--controls|--picker|--dark|--schwarzwalder|--schwarzwalder-black|--required|--integrity|--cache|--library|--details|--playlists|--shuffle|--settings|--resume|--resume-cbr|--exit] [path/to/EBOOT.PBP]
# For one short, trusted fallback clip use --ffmpeg-file path/to/clip [EBOOT.PBP].
# The default uses the one-song demo. The optional folder test creates
# several files to exercise queue behavior. See specs/003-playback-tests.md.
set -euo pipefail
cd "$(dirname "$0")/.."
mode=demo
music_path=MUSIC
# Exit uses the same album but requests shutdown during active output.
case ${1:-} in
    --ffmpeg|--ac3) mode=ffmpeg; shift ;;
    --ffmpeg-file)
        # Copy just this song so a failed ending cannot hide behind the next track.
        mode=ffmpeg-file
        clip=$(realpath -- "${2:?Supply a short local audio clip}")
        test -f "$clip" || { echo "Expected a regular file." >&2; exit 1; }
        shift 2 ;;
    --japanese|--embedded|--artwork) mode=${1#--}; shift ;;
    --mono|--flac|--wav) mode=${1#--}; shift ;;
    --opus) mode=opus; shift ;;
    --vorbis) mode=vorbis; shift ;;
    --ogg) mode=ogg; shift ;;
    --matroska) mode=matroska; shift ;;
    --webm) mode=webm; shift ;;
    --atrac) mode=atrac; shift ;;
    --aac-main|--aac-ltp|--he-aac|--aac|--adts|--mp4|--aac-mono|--adts-mono|--mp4-mono) mode=${1#--}; shift ;;
    --wma) mode=wma; shift ;;
    --formats) mode=formats; shift ;;
    --missing-flac) mode=missing-flac; shift ;;
    # Both versions use the same time, pitches and controller presses.
    # Only the constant-rate file has an Info record for a direct jump.
    --resume) mode=resume; encoding=(-q:a 5); shift ;;
    --resume-cbr) mode=resume; encoding=(-b:a 320k); shift ;;
    --tabs|--controls|--picker|--dark|--schwarzwalder|--schwarzwalder-black|--required|--integrity|--cache|--library|--details|--playlists|--shuffle|--settings) mode=${1#--}; shift ;;
    --folders) mode=folders; shift ;;
    # Run the same playback and Back checks with only PSP/MUSIC present.
    --psp-music) mode=folders; music_path=PSP/MUSIC; shift ;;
    --exit) mode=exit; shift ;;
esac
eboot=$(realpath "${1:-release/EBOOT.PBP}")
language="$(dirname "$eboot")/language"
theme="$(dirname "$eboot")/themes/classic"
services="$(dirname "$eboot")/codecs"
artwork="$(dirname "$eboot")/codecs/artwork.prx"
test -f "$eboot" || { echo "Build YAPMP before testing." >&2; exit 1; }
for tool in ffmpeg unshare ip ppsspp-headless node magick timeout; do
    command -v "$tool" >/dev/null || { echo "Missing test dependency: $tool" >&2; exit 1; }
done
mkdir -p tmp/ppsspp-tests
out=$(mktemp -d "$PWD/tmp/ppsspp-tests/run.XXXXXXXX")
mkdir -p "$out/.ppsspp/$music_path"
if [[ "$mode" == required ]]; then
    cp "$eboot" "$out/EBOOT.PBP"
    eboot="$out/EBOOT.PBP"
    mkdir -p "$out/store"
    printf '[session]\npath=ms0:/MUSIC/Saved.mp3\nseconds=29\n' > "$out/store/session.ini"
    cp "$out/store/session.ini" "$out/original.ini"
elif [[ "$mode" == controls || "$mode" == picker || "$mode" == dark || "$mode" == schwarzwalder* ]]; then
    # Boot every controls run on the same silent song. A mapping error can
    # then be distinguished from an empty queue ignoring the Play button.
    cp "$eboot" "$out/EBOOT.PBP"
    eboot="$out/EBOOT.PBP"
    music="$out/.ppsspp/$music_path"
    mkdir -p "$music/Eve" "$out/store"
    printf '[display]\nreturn_seconds=0\n' > "$out/store/display.ini"
    printf '[session]\npath=ms0:/MUSIC/Eve/One.mp3\nseconds=0\n' > "$out/store/session.ini"
    ffmpeg -nostdin -v error -f lavfi -i 'sine=duration=300:sample_rate=44100' \
        -ac 2 -b:a 64k "$music/Eve/One.mp3"
elif [[ "$mode" == library || "$mode" == cache || "$mode" == integrity ]]; then
    # Keep the test library and its cache in a disposable installation.
    cp "$eboot" "$out/EBOOT.PBP"
    eboot="$out/EBOOT.PBP"
    music="$out/.ppsspp/$music_path"
    mkdir -p "$music/Eve" "$music/Old" "$out/store"
    printf '[display]\nreturn_seconds=0\n' > "$out/store/display.ini"
    ffmpeg -nostdin -v error -f lavfi -i 'sine=duration=300:sample_rate=44100' \
        -ac 2 -b:a 64k "$music/Eve/One.mp3"
    cp "$music/Eve/One.mp3" "$music/Old/Two.mp3"
    printf 'Eve/One.mp3\n' > "$music/A.m3u8"
    if [[ "$mode" == cache ]]; then
        # Turbo can run several minutes during the menu sequence.
        ffmpeg -nostdin -y -v error -f lavfi -i 'sine=duration=2400:sample_rate=44100' \
            -ac 2 -b:a 64k "$music/Eve/One.mp3"
        # Use two albums to distinguish a targeted repair from a full rebuild.
        magick -size 32x32 xc:red "$music/Eve/cover.png"
        magick -size 32x32 xc:blue "$music/Old/cover.png"
        sha256sum "$music"/{Eve/One.mp3,Old/Two.mp3,A.m3u8} > "$out/sources"
    fi
elif [[ "$mode" == ffmpeg-file ]]; then
    # The desktop decoder gives us a reference length even when a container
    # reports no duration. Two signed 16-bit channels use four bytes per pair.
    mkdir -p "$out/codecs"
    cp "$services/ffmpeg.prx" "$out/codecs/"
    cp "$eboot" "$out/EBOOT.PBP"
    eboot="$out/EBOOT.PBP"
    cp "$clip" "$out/.ppsspp/$music_path/"
    ffprobe -v error -select_streams a:0 -show_entries stream=sample_rate \
        -of csv=p=0 "$clip" >"$out/rate.txt"
    ffmpeg -nostdin -v error -xerror -i "$clip" -map 0:a:0 -ac 2 -f s16le - \
        | wc -c >"$out/bytes.txt"
elif [[ "$mode" == ffmpeg ]]; then
    # Exercise the packaged module with three different packet sizes.
    # Switching to the native MP3 must give its memory back.
    mkdir -p "$out/codecs"
    cp "$services/ffmpeg.prx" "$out/codecs/"
    cp "$eboot" "$out/EBOOT.PBP"
    eboot="$out/EBOOT.PBP"
    music="$out/.ppsspp/$music_path"
    # Two different pitches expose swapped or missing channels.
    ffmpeg -v error -nostdin -f lavfi -i 'aevalsrc=0.1*sin(2*PI*440*t)|0.1*sin(2*PI*880*t):s=48000:d=300' \
        -c:a ac3 -b:a 192k "$music/01 Stereo.ac3"
    ffmpeg -v error -nostdin -f lavfi -i 'aevalsrc=0.1*sin(2*PI*660*t)|0.1*sin(2*PI*330*t):s=44100:d=90' \
        -sample_fmt s16p -c:a alac "$music/02 Lossless.m4a"
    ffmpeg -v error -nostdin -f lavfi -i 'aevalsrc=0.1*sin(2*PI*220*t)|0.1*sin(2*PI*550*t):s=48000:d=90' \
        -c:a mp2 -b:a 256k "$music/03 Layer II.mp2"
    head -c 767 "$music/01 Stereo.ac3" >"$music/04 Partial.ac3"
    # 125 complete MPEG Layer II frames at 768 bytes each last 3 seconds.
    # This clip must end naturally so the next song opens without a skip.
    head -c 96000 "$music/03 Layer II.mp2" >"$music/05 Short.mp2"
    cp tests/fixtures/demo/track.mp3 "$music/06 Piano.mp3"
elif [[ "$mode" == japanese ]]; then
    # Turbo can return to Now Playing before the test presses R twice.
    # Keep the title captures on the same tab in all four launches.
    mkdir -p "$out/store"
    printf '[display]\nreturn_seconds=0\n' > "$out/store/display.ini"
    # Keep both tracks silent. Their filenames are UTF-8 on the emulator.
    # The first tag is UTF-16 little endian, the second is UTF-8.
    cp "$eboot" "$out/EBOOT.PBP"
    eboot="$out/EBOOT.PBP"
    album="$out/.ppsspp/$music_path/音楽"
    mkdir -p "$album"
    ffmpeg -nostdin -v error -f lavfi -i anullsrc=r=44100:cl=stereo -t 160 -b:a 64k "$out/silent.mp3"
    ffmpeg -nostdin -v error -i "$out/silent.mp3" -c copy -id3v2_version 3 \
        -metadata title="勇者" -metadata artist="歌手" -metadata album="音楽" "$album/01 - 勇者.mp3"
    ffmpeg -nostdin -v error -i "$out/silent.mp3" -c copy -id3v2_version 4 \
        -metadata title="アイドル" -metadata artist="Singer" -metadata album="音楽" "$album/02 - アイドル.mp3"
elif [[ "$mode" == embedded ]]; then
    # Silent music lets us reuse these same MP3s on the console. Only
    # their tags differ. Make the PNG large enough to test seven-bit sizes.
    cp "$eboot" "$out/EBOOT.PBP"
    eboot="$out/EBOOT.PBP"
    album="$out/.ppsspp/$music_path/Tags"
    mkdir -p "$album"
    magick -size 64x64 xc:red "$out/red.jpg"
    magick -size 64x64 xc:blue "png24:$out/blue.png"
    magick -size 64x64 xc:lime "png24:$album/cover.png"
    ffmpeg -v error -nostdin -f lavfi -i anullsrc=r=44100:cl=stereo -t 150 -b:a 64k "$out/silent.mp3"
    # Cover (back) is intentionally ineligible. Its song still plays.
    for item in '1 3 red.jpg front' '2 4 blue.png front' '3 3 red.jpg back'; do
        read -r number version picture side <<< "$item"
        ffmpeg -v error -nostdin -i "$out/silent.mp3" -i "$out/$picture" -map 0:a -map 1:v \
            -c copy -id3v2_version "$version" -metadata title="Sample $number" \
            -metadata:s:v title="Sleeve" -metadata:s:v comment="Cover ($side)" "$album/$number.mp3"
    done
    # Declare just the first eight JPEG bytes. The rest of the valid
    # picture still follows on disk. A reader that leaks past APIC would
    # wrongly display red. The tag size and audio remain unchanged.
    python3 - "$album" <<'PYTHON'
from pathlib import Path
import sys

album = Path(sys.argv[1])
song = bytearray((album / '1.mp3').read_bytes())
frame = song.index(b'APIC')
image = song.index(b'\xff\xd8\xff', frame)
song[frame+4:frame+8] = (image + 8 - frame - 10).to_bytes(4, 'big')
(album / '4.mp3').write_bytes(song)
PYTHON
    sha256sum "$album"/*.mp3 >"$out/originals"
elif [[ "$mode" == artwork ]]; then
    # Multiple nested albums give the test time to start audio during
    # conversion. One extra folder has a picture but no song.
    cp "$eboot" "$out/EBOOT.PBP"
    eboot="$out/EBOOT.PBP"
    music="$out/.ppsspp/$music_path"
    mkdir -p "$music/Artist/Photos"
    magick -size 1200x1200 xc:red -interlace Plane "$music/Artist/Photos/cover.jpg"
    for number in {01..24}; do
        mkdir "$music/Artist/$number"
        cp "$music/Artist/Photos/cover.jpg" "$music/Artist/$number/"
        cp tests/fixtures/demo/track.mp3 "$music/Artist/$number/Piano.mp3"
    done
elif [[ "$mode" == flac || "$mode" == wav ]]; then
    # Only the emulator gets these constant sample values. The debugger
    # checks the exact left and right words without depending on timing.
    mkdir -p "$out/codecs"
    if [[ "$mode" == flac ]]; then cp "$services/flac.prx" "$out/codecs/"; fi
    cp "$eboot" "$out/EBOOT.PBP"
    eboot="$out/EBOOT.PBP"
    music="$out/.ppsspp/$music_path"
    # A 1/65536 offset puts 128 in the low byte of each 24-bit sample.
    # Keeping the low 16 bits by mistake would make both channels +128.
    for row in '1 Stereo24' '2 Mono24' '3 Mono16' '4 Surround' '5 Oversize' '6 Rate96' '7 Stereo16'; do
        source='0.25|-0.5'
        hz=44100
        size=4608
        precision=s16
        case "$row" in
            '1 Stereo24') source='0.25+1/65536|-0.5+1/65536'; precision=s32 ;;
            '2 Mono24') source='-0.5+1/65536'; precision=s32; hz=48000 ;;
            '3 Mono16') source='0.25' ;;
            '4 Surround') source='0.25|-0.5|0.25|-0.5|0.25|-0.5' ;;
            '5 Oversize') size=8192 ;;
            '6 Rate96') hz=96000 ;;
            '7 Stereo16') hz=48000 ;;
        esac
        # FLAC rejects a block larger than the decoder can hold.
        # WAV row five instead checks the shared floating-point reader.
        options=(-sample_fmt "$precision" -frame_size "$size")
        if [[ "$mode" == wav ]]; then
            options=(-c:a pcm_s16le)
            if [[ "$precision" == s32 ]]; then options=(-c:a pcm_s24le); fi
            if [[ "$row" == '5 Oversize' ]]; then row='5 Float'; options=(-c:a pcm_f32le); fi
        fi
        ffmpeg -v error -nostdin -f lavfi -i "aevalsrc=$source:s=$hz:d=120" \
            "${options[@]}" "$music/$row.$mode"
    done
    # A positive mono level catches a missing unsigned midpoint offset.
    # Use the other clock to catch a leaked channel reservation as well.
    if [[ "$mode" == wav ]]; then
        ffmpeg -v error -nostdin -f lavfi -i 'aevalsrc=0.25:s=48000:d=120' \
            -c:a pcm_u8 "$music/8 Unsigned.wav"
    fi
elif [[ "$mode" == mono ]]; then
    # Use the same tone for all rows. A stereo file with identical ears
    # still has two channels, so only the source header should decide.
    mkdir -p "$out/codecs"
    cp "$services/opus.prx" "$out/codecs/"
    cp "$eboot" "$out/EBOOT.PBP"
    eboot="$out/EBOOT.PBP"
    music="$out/.ppsspp/$music_path"
    # Neither track has TLEN. Mono gets the constant-rate Info summary
    # and stereo uses Xing with different sizes for different packets.
    for channels in 1 2; do
        bitrate=(-b:a 128k)
        if [[ $channels == 2 ]]; then bitrate=(-q:a 3); fi
        ffmpeg -v error -nostdin -f lavfi -i 'sine=duration=180:sample_rate=44100' \
            -ac "$channels" -c:a libmp3lame "${bitrate[@]}" "$music/$channels Signal.mp3"
    done
    # An unusually long name tests clearance before the chip and MONO.
    ffmpeg -v error -nostdin -f lavfi -i 'sine=duration=180:sample_rate=48000' \
        -ac 1 -c:a libopus -metadata title="One channel" \
        "$music/3 This long title should leave room for both warnings.opus"
    ffmpeg -v error -nostdin -i "$music/3 This long title should leave room for both warnings.opus" \
        -c:a copy "$music/4 Same signal.mka"
elif [[ "$mode" == opus ]]; then
    # The same 440 Hz tone must survive a change of container, a
    # switch to Vorbis under the same suffix, and a return to Opus.
    mkdir -p "$out/codecs"
    cp "$services"/{ogg,opus}.prx "$out/codecs/"
    cp "$eboot" "$out/EBOOT.PBP"
    eboot="$out/EBOOT.PBP"
    music="$out/.ppsspp/$music_path"
    cp tests/fixtures/demo/cover.jpg "$music/"
    ffmpeg -v error -nostdin -f lavfi -i 'sine=duration=180:sample_rate=48000' \
        -ac 2 -c:a libopus -metadata title="Opus tone" -metadata artist=YAPMP \
        -metadata album="Opus test" -f opus "$music/1 First.OPUS"
    # Feed opusenc a real 44.1 kHz input so OpusHead retains the source
    # rate. The second and fourth songs should say 44.1k but play at 48k.
    command -v opusenc >/dev/null || { echo "The Opus test needs opusenc from opus-tools." >&2; exit 1; }
    ffmpeg -v error -nostdin -f lavfi -i 'sine=duration=180:sample_rate=44100' \
        -ac 2 "$out/source.wav"
    opusenc --quiet --title "Opus tone" --artist YAPMP --album "Opus test" \
        "$out/source.wav" "$music/2 Opus.ogg"
    ffmpeg -v error -nostdin -f lavfi -i 'sine=duration=180:sample_rate=44100' \
        -ac 2 -c:a libvorbis "$music/3 Vorbis.ogg"
    ffmpeg -v error -nostdin -i "$music/2 Opus.ogg" -c:a copy "$music/4 Audio.mka"
    for file in '5 Movie.mkv' '6 Video.webm'; do
        ffmpeg -v error -nostdin -f lavfi -i 'color=s=64x48:r=2:d=180' \
            -i "$music/1 First.OPUS" -map 0:v -map 1:a -c:v libvpx -deadline realtime \
            -c:a copy "$music/$file"
    done
    # A truncated header cannot identify a stream or submit any samples.
    head -c 34 "$music/1 First.OPUS" > "$music/7 Broken.opus"
    cp tests/fixtures/demo/track.mp3 "$music/8 Recovery.mp3"
elif [[ "$mode" == vorbis || "$mode" == ogg || "$mode" == matroska || "$mode" == webm ]]; then
    # Exercise the installable player with its actual software modules.
    mkdir -p "$out/codecs"
    cp "$services"/{ogg,flac}.prx "$out/codecs/"
    cp "$eboot" "$out/EBOOT.PBP"
    eboot="$out/EBOOT.PBP"
    music="$out/.ppsspp/$music_path"
    cp tests/fixtures/demo/cover.jpg "$music/"
    for hz in 44100 48000; do
        ffmpeg -v error -nostdin -f lavfi -i "sine=frequency=440:duration=180:sample_rate=$hz" \
            -ac 2 -c:a libvorbis -q:a 5 -metadata title="Tone $hz" \
            -metadata artist="YAPMP" -metadata album="Vorbis test" "$music/1 Test $hz.OGG"
    done
    # Ogg FLAC is a different, unsupported mapping despite the same suffix.
    ffmpeg -v error -nostdin -f lavfi -i 'sine=duration=1' -ac 2 -c:a flac -f ogg "$music/2 Other.ogg"
    if [[ "$mode" == ogg ]]; then
        # Keep the same titles, rates and expected pixels. A real Theora
        # video track forces the reader to find Vorbis on a later page.
        mv "$music/1 Test 44100.OGG" "$music/1 Test 44100.OGA"
        mv "$music/1 Test 48000.OGG" "$out/tone.ogg"
        ffmpeg -v error -nostdin -f lavfi -i 'color=s=64x48:r=2:d=180' \
            -i "$out/tone.ogg" -map 0:v -map 1:a -c:v libtheora -c:a copy \
            "$music/1 Test 48000.ogv"
        mv "$music/2 Other.ogg" "$music/2 Other.ogx"
        mode=vorbis
    elif [[ "$mode" == matroska || "$mode" == webm ]]; then
        # Matroska exercises both audio-only and video-first files.
        # WebM keeps the first plain Ogg to check switching readers.
        video=webm
        if [[ "$mode" == matroska ]]; then
            mv "$music/1 Test 44100.OGG" "$out/first.ogg"
            ffmpeg -v error -nostdin -i "$out/first.ogg" -c:a copy "$music/1 Test 44100.MKA"
            video=mkv
        fi
        mv "$music/1 Test 48000.OGG" "$out/tone.ogg"
        ffmpeg -v error -nostdin -f lavfi -i 'color=s=64x48:r=2:d=180' \
            -i "$out/tone.ogg" -map 0:v -map 1:a -c:v libvpx -deadline realtime \
            -c:a copy "$music/1 Test 48000.$video"
        mv "$music/2 Other.ogg" "$out/other.ogg"
        # A valid WebM with no audio track must also stay silent.
        ffmpeg -v error -nostdin -f lavfi -i 'color=s=64x48:r=2:d=1' \
            -c:v libvpx -deadline realtime "$music/2 Other.webm"
        mode=vorbis
    fi
    cp tests/fixtures/demo/track.mp3 "$music/3 Recovery.mp3"
    ffmpeg -v error -nostdin -f lavfi -i 'sine=duration=180' -ac 2 -c:a flac "$music/4 Switch.flac"
elif [[ "$mode" == atrac ]]; then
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
elif [[ $mode == aac-main || $mode == aac-ltp ]]; then
    # Only the test encoder needs FFmpeg with -aac_pred (for example 7.1).
    # The PSP receives the original compressed packets and runs FAAD2.
    cp "$eboot" "$out/EBOOT.PBP"
    eboot="$out/EBOOT.PBP"
    music="$out/.ppsspp/$music_path"
    for row in 1 2 3 4; do
        hz=44100; ext=m4a
        if ((row % 2 == 0)); then hz=48000; fi
        if ((row == 2 || row == 3)); then ext=mp4; fi
        # Use a whole number of cycles per 1,024 pairs. Distinct
        # pitches make an accidental mono copy fail the stereo test.
        signal='0.18*sin(2*PI*21*n/1024)'
        if ((row < 3)); then signal+='|0.18*sin(2*PI*41*n/1024)'; fi
        if [[ $mode == aac-ltp ]]; then
            # Keep FAAC's temporary input and ADTS stream outside MUSIC.
            # A type-4 header alone cannot prove the tone uses prediction.
            ffmpeg -v error -nostdin -f lavfi -i "aevalsrc=$signal:s=$hz:d=25" \
                -c:a pcm_s16le "$out/$row.wav"
            "${FAAC_LTP:-faac-ltp}" --no-midside -b 128 -o "$out/$row.aac" "$out/$row.wav" 2>"$out/$row.log"
            ffmpeg -v error -nostdin -i "$out/$row.aac" -c:a copy -bsf:a aac_adtstoasc "$music/$row LTP.$ext"
            python3 -B -c 'import runpy, sys
if not runpy.run_path("scripts/prepare-mixed.py")["prediction_count"](sys.argv[1], True):
    raise SystemExit("No LTP prediction in test audio")' "$music/$row LTP.$ext"
        else
            "${AAC_MAIN_FFMPEG:-ffmpeg}" -v error -nostdin -f lavfi \
                -i "aevalsrc=$signal:s=$hz:d=60" -c:a aac -profile:a aac_main \
                -aac_pred 1 -b:a 128k "$music/$row Main.$ext"
        fi
    done
    # A damaged container must not start a decoder. Recovery on the
    # same extension should use the PSP's original LC module again.
    head -c 40 "$music/1 "*.m4a >"$music/5 Broken.m4a"
    ffmpeg -v error -nostdin -f lavfi -i 'sine=duration=120:sample_rate=44100' \
        -ac 2 -c:a aac -profile:a aac_low "$music/6 Recovery.m4a"
elif [[ $mode == he-aac ]]; then
    # v2 uses the dedicated stereo module on the emulator and console.
    # Its low tone belongs on the left and the higher one on the right.
    mkdir -p "$out/codecs"
    cp "$services/aac.prx" "$out/codecs/"
    cp "$eboot" "$out/EBOOT.PBP"
    eboot="$out/EBOOT.PBP"
    music="$out/.ppsspp/$music_path"
    cp tests/fixtures/demo/cover.jpg "$music/"
    # Two stereo profiles, then explicit mono v1 at each rate.
    # Row 7 announces HE through the first packet of a bare LC track.
    for row in 1 2 3 4 5 6 7; do
        hz=44100; sign=2; suffix=m4a; profile=aac_he; bitrate=64k
        if ((row > 2)); then hz=48000; sign=1; suffix=mp4; fi
        if ((row % 2 == 0)); then profile=aac_he_v2; bitrate=40k; fi
        signal='0.16*sin(440*2*PI*t)|0.16*sin(880*2*PI*t)'
        if ((row == 5 || row == 6)); then
            signal='0.16*sin(440*2*PI*t)'
            profile=aac_he; bitrate=40k
            if ((row == 5)); then hz=44100; sign=2; suffix=m4a; fi
        fi
        if ((row == 7)); then sign=0; fi
        ffmpeg -v error -nostdin -f lavfi \
            -i "aevalsrc=$signal:s=$hz:d=120" \
            -c:a libfdk_aac -profile:a "$profile" -signaling "$sign" -b:a "$bitrate" \
            -metadata title="Test $row" -metadata artist="YAPMP" -metadata album="HE test" \
            "$music/$row Test.$suffix"
    done
    # This genuine low-rate LC file has no treble layer. A player
    # guessing from the rate would double its pitch and play it anyway.
    ffmpeg -nostdin -v error -f lavfi -i 'sine=frequency=440:sample_rate=22050:duration=10' \
        -c:a libfdk_aac -profile:a aac_low -b:a 32k "$music/8 LC.aac"
    cp tests/fixtures/demo/track.mp3 "$music/9 Recovery.mp3"
elif [[ ${mode%-mono} == aac || ${mode%-mono} == adts || ${mode%-mono} == mp4 ]]; then
    # Let FFmpeg choose its MP4 writer from the extension. Only a
    # generated sound track goes into either type of file.
    suffix=M4A
    if [[ ${mode%-mono} == mp4 ]]; then suffix=MP4; fi
    # Keep title and rate fixed so only mono rows gain the extra badge.
    channels=2
    if [[ $mode == *-mono ]]; then channels=1; fi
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
            -ac "$channels" -c:a aac -profile:a aac_low -b:a "$((96 * channels))k" -movflags "$flags" \
            -metadata title="Tone $hz" -metadata artist="PSPlayer" -metadata album="AAC test" \
            "$music/1 Test $hz.$suffix"
        # Remux the same packets. One .aac has ID3 and one begins directly
        # with the seven-byte ADTS header. Keep only the selected layout.
        if [[ ${mode%-mono} == adts ]]; then
            tags=0
            if [[ $hz == 44100 ]]; then tags=1; fi
            ffmpeg -v error -nostdin -i "$music/1 Test $hz.$suffix" -c:a copy \
                -write_id3v2 "$tags" -metadata TLEN=180000 "$music/1 Test $hz.AAC"
            mv "$music/1 Test $hz.$suffix" "$out/"
        fi
    done
    # The debugger removes FFmpeg after launch. ALAC still has
    # its own badge and must never be sent to the AAC hardware.
    ffmpeg -v error -nostdin -f lavfi -i 'sine=frequency=440:duration=1' -ac 2 -c:a alac "$music/2 Lossless.${suffix,,}"
    cp tests/fixtures/demo/track.mp3 "$music/3 Recovery.mp3"
elif [[ "$mode" == wma ]]; then
    # The emulator lacks the firmware ASF reader. With the module installed,
    # selecting a WMA must fail safely. An MP3 below it must still play.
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
    # Startup can prepare the first FLAC cover before the audio module loads.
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
elif [[ "$mode" == exit ]]; then
    # Turbo can finish the 94-second demo while we navigate two menu
    # levels. Repeat the local recording in the private test folder so
    # shutdown always has an active decoder to release.
    cp "$eboot" "$out/EBOOT.PBP"
    eboot="$out/EBOOT.PBP"
    cp -R tests/fixtures/demo "$out/demo"
    ffmpeg -nostdin -v error -y -stream_loop 9 -i tests/fixtures/demo/track.mp3 -c copy "$out/demo/track.mp3"
elif [[ "$mode" != folders && "$mode" != tabs && "$mode" != details && "$mode" != playlists && "$mode" != shuffle && "$mode" != settings && "$mode" != resume ]]; then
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
    # In turbo mode a screenshot can take several simulated minutes.
    # Keep one song playing through both root waits and the fade.
    if [[ "$mode" == folders ]]; then
        # Keep Square mapped to Browse pause until the test enters
        # Now Playing explicitly. The tabs test covers the idle fade.
        mkdir -p "$out/store"
        printf '[display]\nreturn_seconds=0\n' > "$out/store/display.ini"
    fi
    duration=600
    if [[ "$mode" == tabs || "$mode" == details ]]; then duration=1800; fi
    ffmpeg -nostdin -v error -f lavfi -i "sine=frequency=440:duration=$duration:sample_rate=44100" \
        -ac 2 -b:a 64k "$music/Album/Test tone.mp3"
    ffmpeg -nostdin -v error -f lavfi -i 'sine=frequency=220:duration=1:sample_rate=44100' \
        -ac 2 -b:a 128k "$music/Album/Very short.mp3"
    # Resume at 05:00 (300 = 0x012c, low byte first). The first 290
    # seconds have half the pitch so a false clock cannot pass the test.
    # An earlier filename also moves the saved song from row two to three.
    if [[ "$mode" == resume ]]; then
        mkdir -p "$out/store"
        # Turbo can reach the idle fade before Square arrives. Keep
        # Square bound to Browse pause while checking the restored tone.
        printf '[display]
return_seconds=0
' > "$out/store/display.ini"
        # Older versions saved B when the listener quit from Browse.
        # An old saved-time preference must now start at zero.
        printf '[playback]\nstartup=saved_time\n' > "$out/store/playback.ini"
        printf 'PS1B\054\001\000\000ms0:/MUSIC/Album/Test tone.mp3\000' > "$out/store/session.bin"
        cp "$music/Album/First song.mp3" "$music/Album/Added.mp3"
        ffmpeg -nostdin -y -v error -f lavfi -i 'sine=frequency=440:duration=290:sample_rate=44100' \
            -f lavfi -i 'sine=frequency=220:duration=310:sample_rate=44100' \
            -filter_complex '[0:a][1:a]concat=n=2:v=0:a=1' -ac 2 "${encoding[@]}" "$music/Album/Test tone.mp3"
    fi
    if [[ "$mode" == playlists ]]; then
        # Two identical filenames in different albums expose path mixups.
        # Keep a parent containing no songs to check that it stays hidden.
        mkdir -p "$music/Mixes" "$music/Artist/Live"
        cp "$music/Album/Test tone.mp3" "$music/Artist/Live/Test tone.mp3"
        magick -size 168x168 xc:red "$music/Album/cover.png"
        magick -size 168x168 xc:blue "$music/Artist/Live/cover.png"
        printf '\357\273\277#EXTM3U\r\n#EXTINF:1,Ignored\r\n../missing.mp3\r\n../../escape.mp3\r\nhttps://invalid/stream.mp3\r\n..\\Artist\\Live\\Test tone.mp3\r\nms0:/MUSIC/Album/Test tone.mp3\r\n../Artist/Live/Test tone.mp3\r\n' > "$music/Mixes/Walk.M3U8"
        printf 'Album/First song.mp3\n' > "$music/Work.m3u"
    fi
    if [[ "$mode" == details ]]; then
        # Keep the tone playing while inspecting a different recording.
        # Only this private installation contains the disappearing test file.
        mkdir -p "$out/store"
        printf '[display]\nreturn_seconds=0\n' > "$out/store/display.ini"
        ffmpeg -v error -nostdin -f lavfi -i 'sine=duration=10:sample_rate=48000' -ac 1 -q:a 3 \
            -metadata title='A title that wraps past twenty six letters' -metadata artist='Guest' \
            -metadata album='Studio' -metadata album_artist='Band' -metadata composer='Writer' \
            -metadata track=3/7 -metadata disc=1/2 -metadata date=2025 -metadata genre='Test' \
            "$music/Album/Info.mp3"
        ffmpeg -v error -nostdin -f lavfi -i 'sine=duration=5:sample_rate=44100' -ac 2 \
            -sample_fmt s32 -metadata artist='Other' "$music/Album/Other.flac"
        printf 'Album/Other.flac\nAlbum/Info.mp3\n' > "$music/Example.m3u8"
    fi
    if [[ "$mode" == shuffle ]]; then
        # Keep the live song in the middle of a private queue. Both saved
        # lists have two entries so a changed order is unambiguous.
        mkdir -p "$out/store"
        printf '[display]\nreturn_seconds=0\n' > "$out/store/display.ini"
        printf '[session]\npath=ms0:/MUSIC/Album/Test tone.mp3\nseconds=0\n[queue]\norigin=ms0:/MUSIC/A.m3u8\nposition=2\nitem001=ms0:/MUSIC/Album/First song.mp3\nitem002=ms0:/MUSIC/Album/Test tone.mp3\nitem003=ms0:/MUSIC/Album/Very short.mp3\nitem004=ms0:/MUSIC/Solo.mp3\n' > "$out/store/session.ini"
        printf '\357\273\277#EXTM3U\r\n#EXTINF:1,Short\r\nSolo.mp3\r\n#keep\r\nmissing.mp3\r\nAlbum/Test tone.mp3' > "$music/A.m3u8"
        printf 'Solo.mp3\nAlbum/Test tone.mp3\n' > "$music/B.M3U"
    fi
    cp "$music/Album/Very short.mp3" "$music/Solo.mp3"
    printf 'ID3\004\000\000\177\177\177\177' > "$music/Unsupported.mp3"
    printf 'invalid' > "$music/Wrong.mp3"
fi
# Every ordinary launch gets the same required files as a card install.
# Missing-module playback tests remove a copy only after startup.
mkdir -p "$out/codecs" "$out/themes" "$out/language"
cp "$services"/*.prx "$out/codecs/"
cp -R "$theme" "$out/themes/"
cp -R "$language"/. "$out/language/"
cp -R "$(dirname "$services")/licenses" "$out/"
echo "Test screenshots and log in $out"
runs=("$mode")
if [[ "$mode" == picker ]]; then
    # Turbo can finish a five-minute tone before the third screenshot.
    # Extend the private test stream without encoding the same tone again.
    ffmpeg -nostdin -v error -stream_loop 11 -i "$music/Eve/One.mp3" -c copy "$out/long.mp3"
    mv "$out/long.mp3" "$music/Eve/One.mp3"
    # Use the same four folders as a full install. On restart use the
    # settings written by the player, with only the language changed.
    cp -R "$(dirname "$theme")"/{dark_mode,schwarzwalder,schwarzwalder_black} "$out/themes/"
    runs=(library-picker library-picker-reload)
fi
if [[ "$mode" == dark || "$mode" == schwarzwalder* ]]; then
    design=${mode//-/_}
    if [[ "$mode" == dark ]]; then design=dark_mode; fi
    cp -R "$(dirname "$theme")/$design" "$out/themes/"
    printf '[theme]\nactive=%s\n' "$design" > "$out/store/settings.ini"
    cp "$music/Eve/One.mp3" "$music/Eve/Two.mp3"
    cp tests/fixtures/demo/cover.jpg "$music/Eve/"
    runs=("library-$mode-en" "library-$mode-es" "library-$mode-fallback")
fi
if [[ "$mode" == required ]]; then
    runs=(library-noEnglish library-noClassic library-noHeader library-noFlac library-noGuard library-restored)
fi
if [[ "$mode" == integrity ]]; then
    # Damage only the inactive dictionary. The player must check it
    # even though startup uses the complete English file.
    sed -i '/^settings=/d' "$out/language/dictionary/es.ini"
    runs=(library-integrity)
fi
if [[ "$mode" == controls ]]; then runs=(controls controls-circle controls-remap controls-reload controls-conflict); fi
if [[ "$mode" == cache ]]; then runs=(library-cold library-rebuild library-warm library-delta library-repair-page library-failure); fi
if [[ "$mode" == library ]]; then runs=(library library-change library-same library-full library-backup library-repair); fi
if [[ "$mode" == details ]]; then runs=(details details-es); fi
if [[ "$mode" == shuffle ]]; then runs=(shuffle shuffle-restore shuffle-one); fi
if [[ "$mode" == settings ]]; then runs=(settings settings-off settings-15 settings-language settings-spanish settings-begin settings-empty settings-first); fi
if [[ "$mode" == resume ]]; then runs=(resume-import resume-silent resume resume-end resume-empty); fi
if [[ "$mode" == embedded ]]; then runs=(embedded-folder embedded-tracks embedded-cache embedded-broken); fi
if [[ "$mode" == japanese ]]; then runs=(japanese japanese-tags japanese-missing japanese-broken); fi
for run in "${runs[@]}"; do
# Only the first launch has a Japanese folder. On the second, leave
# just the tags in Japanese and supply the font after Browse opens.
# Keep every original outside its normal location for just one launch.
case "$run" in
    library-picker-reload)
        printf '[language]\nchoice=es\n' > "$out/store/language.ini" ;;
    library-dark-es|library-schwarzwalder*-es)
        printf '[language]\nchoice=es\n' > "$out/store/language.ini"
        touch -t 200101010101 "$out/cache/themes/$design/"*.key ;;
    library-dark-fallback|library-schwarzwalder*-fallback)
        # Leave a healthy cache behind. An incomplete optional theme
        # must still use Classic for both its pictures and its text.
        printf '[language]\nchoice=en\n' > "$out/store/language.ini"
        mv "$out/themes/$design/icons/song.png" "$out/absent.png" ;;
    library-noEnglish) mv "$out/language/dictionary/en.ini" "$out/english" ;;
    library-noClassic)
        mv "$out/english" "$out/language/dictionary/en.ini"
        printf '[language]\nchoice=es\n' > "$out/store/language.ini"
        mv "$out/themes/classic" "$out/classic" ;;
    library-noHeader)
        mv "$out/classic" "$out/themes/classic"
        mv "$out/themes/classic/backgrounds/now_playing_header.png" "$out/header" ;;
    library-noFlac)
        mv "$out/header" "$out/themes/classic/backgrounds/now_playing_header.png"
        printf '[language]\nchoice=en\n' > "$out/store/language.ini"
        mv "$out/codecs/flac.prx" "$out/flac" ;;
    library-noGuard)
        mv "$out/flac" "$out/codecs/flac.prx"
        mv "$out/codecs/power-guard.prx" "$out/guard" ;;
    library-restored)
        mv "$out/guard" "$out/codecs/power-guard.prx"
        # A selected drawing is optional. Its normal counterpart remains.
        mv "$out/themes/classic/icons/folder_selected.png" "$out/alternate" ;;
esac
if [[ "$run" == japanese-tags ]]; then
    mv "$album/01 - 勇者.mp3" "$album/01.mp3"
    mv "$album/02 - アイドル.mp3" "$album/02.mp3"
    mv "$album" "$out/.ppsspp/$music_path/Album"
    # The old index can briefly show 音楽 at startup, which correctly
    # requests the pack. Use a fresh index for the Latin-only check.
    mv "$out/cache/library.dat" "$out/first-library.dat"
    mv "$out/language/fonts/shinonome14.bin" "$out/late.bin"
    sed -i 's/^now_playing=.*/now_playing=Listening/' "$out/language/dictionary/en.ini"
elif [[ "$run" == japanese-broken ]]; then
    # Keep the right length but damage the first record.
    cp "$out/late.bin" "$out/language/fonts/shinonome14.bin"
    printf 'x' | dd of="$out/language/fonts/shinonome14.bin" conv=notrunc status=none
fi
# Keep the same album and cache. A damaged cover should yield to the
# same two song pictures as a missing cover. Check all MP3s after each run.
if [[ "$run" == embedded-tracks ]]; then
    mv "$album/cover.png" "$out/green.png"
elif [[ "$run" == embedded-broken ]]; then
    printf 'damaged' >"$album/cover.png"
fi
# Change the real filenames between launches. A full scan must notice
# a same-count rename, ignore an incomplete walk and recover a bad cache.
if [[ "$run" == controls-circle ]]; then
    # First launch should have generated exactly the shipped defaults.
    cmp src/store/controls.ini "$out/store/controls.ini"
    sed 's/=CROSS$/=SWAP/;s/=CIRCLE$/=CROSS/;s/=SWAP$/=CIRCLE/' \
        src/store/controls.ini > "$out/store/controls.ini"
elif [[ "$run" == controls-reload ]]; then
    # Check the same edited bindings under the Spanish labels.
    printf '[language]\nchoice=es\n' > "$out/store/language.ini"
elif [[ "$run" == controls-conflict ]]; then
    printf '[language]\nchoice=en\n' > "$out/store/language.ini"
    # Both navigation actions claim Circle. Playback remains customized.
    printf '[navigation]\nconfirm=CIRCLE\nback=CIRCLE\n[now_playing]\nplay_pause=SQUARE\nstop=CROSS\n' > "$out/store/controls.ini"
elif [[ "$mode" == cache && "$run" != library-cold ]]; then
    # Old timestamps make a rewrite visible even on a two-second FAT clock.
    touch -t 200101010101 "$out/cache/package.key" "$out/cache/library.dat" "$out/cache/artwork/"*.art "$out/cache/themes/classic/"*
    stat -c %Y "$out/cache/library.dat" > "$out/stamp"
    if [[ "$run" == library-delta ]]; then
        magick -size 50x50 xc:green "$music/Old/cover.png"
        cp "$theme/backgrounds/menu_selected.png" "$out/themes/classic/backgrounds/menu_normal.png"
    elif [[ "$run" == library-repair-page ]]; then
        # A damaged page with exactly the right size must still be repaired.
        printf 'xx' | dd of="$out/cache/themes/classic/symbols.rgba4444" conv=notrunc status=none
    elif [[ "$run" == library-failure ]]; then
        cp "$theme/backgrounds/menu_normal.png" "$out/themes/classic/backgrounds/menu_normal.png"
        # A directory in place of a temporary file simulates a failed write.
        mkdir "$out/cache/artwork/pending.tmp"
    fi
elif [[ "$run" == library-change ]]; then
    mv "$music/Old" "$music/New"
    mv "$music/A.m3u8" "$music/B.m3u"
elif [[ "$run" == library-same ]]; then
    # A rewrite would replace this deliberate timestamp.
    touch -t 200101010101 "$out/cache/library.dat"
    stat -c %Y "$out/cache/library.dat" > "$out/stamp"
elif [[ "$run" == library-full ]]; then
    mkdir "$music/Overflow"
    for i in {1..1025}; do : > "$music/Overflow/$i.m3u8"; done
elif [[ "$run" == library-backup ]]; then
    mv "$music/Overflow" "$out/Overflow"
    mv "$out/cache/library.dat" "$out/cache/library.bak"
    printf 'broken' > "$out/cache/library.dat"
elif [[ "$run" == library-repair ]]; then
    mv "$music/New" "$out/Retired"
    printf 'broken' > "$out/cache/library.dat"
fi
# Keep the restored queue intact while checking Spanish picker labels.
if [[ "$run" == shuffle-one || "$run" == details-es ]]; then
    printf '[language]\nchoice=es\n' > "$out/store/language.ini"
fi
# Give the three launch choices identical music and a known clock.
# Only the first launch installs a bookmark. The others must keep it.
if [[ "$run" == settings-begin ]]; then
    printf '[session]\npath=ms0:/MUSIC/Album/Test tone.mp3\nseconds=118\n' > "$out/store/session.ini"
fi
unshare --user --map-root-user --net bash -eu -s -- "$out" "$eboot" "$run" <<'TEST'
ip link set lo up
export HOME="$1" XDG_CONFIG_HOME="$1/config" XDG_CACHE_HOME="$1/cache"
# Retain command transitions and sleeping waits. Logging both successful
# permission checks per block would more than double the folder test log.
# Turbo advances the emulated clock rapidly during four idle pauses.
# Keep the wall-clock limit below independent of this virtual budget.
virtual_limit=1800
# The English and Spanish HOLD pickers keep several still pictures
# open while the debugger reads them. Give Settings the longer budget below.
# Playlist checks also revisit the menu to exercise both deletion choices.
# A stopped list stays quiet for 5.5 wall seconds during the tab check.
# Folder checks also wait on the empty player after the last song.
# Turbo advances the emulated clock fastest on that stationary screen.
# The resume check also waits on an idle player while capturing its tabs.
if [[ "$3" == resume* || "$3" == folders ]]; then virtual_limit=7200; fi
# Opening and cancelling several prompts leaves long stretches with
# no new frames. In turbo mode the emulated clock can run hours ahead.
if [[ "$3" == details || "$3" == playlists || "$3" == tabs ]]; then virtual_limit=24000; fi
# The debugger can spend long virtual stretches reading an idle list.
if [[ "$3" == aac-main || "$3" == aac-ltp || "$3" == he-aac || "$3" == resume* || "$3" == settings* || "$3" == controls* || "$3" == library* || "$3" == details || "$3" == playlists || "$3" == shuffle* ]]; then virtual_limit=90000; fi
ppsspp-headless --graphics=software --debugger=28701 --log --timeout="$virtual_limit" \
    "$2" > >(grep --line-buffered -E '^E |sceKernel(LoadModule|StartModule|StopModule|UnloadModule|CreateEventFlag|CreateThread|DeleteThread|DeleteEventFlag|ClearEventFlag|SetEventFlag|WaitThreadEnd|ExitGame)|sceKernelWaitEventFlag.*: wait|sceKernelDelayThread\(00004e20|sceAudiocodec|sceAudioSRC|sceMp3(Init|Decode|ReleaseMp3Handle|TermResource)|Setting latched framebuffer|=sceGeListEnQueue' >"$1/ppsspp.log") 2>&1 &
pid=$!
trap 'kill "$pid" 2>/dev/null || true; wait "$pid" || true' EXIT
for attempt in {1..100}; do
    kill -0 "$pid" 2>/dev/null || { cat "$1/ppsspp.log" >&2; exit 1; }
    if (echo >/dev/tcp/127.0.0.1/28701) 2>/dev/null; then break; fi
    sleep 0.05
done
# Folder checks also change the directory order and revisit the album.
# Allow time for those extra captures on a busy host.
limit=45
if [[ "$3" == aac-main || "$3" == aac-ltp || "$3" == folders || "$3" == playlists || "$3" == tabs || "$3" == opus || "$3" == vorbis ]]; then limit=90; fi
# Saving, replacing and reopening a queue requires extra controller turns.
if [[ "$3" == resume* || "$3" == settings* || "$3" == tabs || "$3" == controls* || "$3" == library* || "$3" == details || "$3" == playlists || "$3" == shuffle* ]]; then limit=240; fi
timeout "$limit" node tests/ppsspp-navigation.mjs "$1" "$3"
TEST
if [[ "$run" == library-no* ]]; then cmp "$out/original.ini" "$out/store/session.ini"; fi
if [[ "$mode" == cache ]]; then sha256sum --check --quiet "$out/sources"; fi
if [[ "$mode" == embedded ]]; then sha256sum --check --quiet "$out/originals"; fi
done
