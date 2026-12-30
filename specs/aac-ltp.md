# AAC-LTP in M4A and audio MP4

Play Kaikai Kitan on row 61 of [Format Battery](format-battery.md).
Expect AAC-LTP, 44.1k and the CPU chip. On row 63 Heikousen also
shows MONO. Its one recorded channel should reach both ears.

| Row | Song | Container | Channels | Rate | Encoder target | Packets observed using prediction |
| --- | --- | --- | --- | --- | --- | --- |
| 61 | Kaikai Kitan | M4A | Stereo | 44.1 kHz | 128 kbps | 77 |
| 62 | Yoruwahonoka | MP4 | Stereo | 48 kHz | 160 kbps | 128 |
| 63 | Heikousen | MP4 | Mono | 44.1 kHz | 72 kbps | 265 |
| 64 | Aisai | M4A | Mono | 48 kHz | 80 kbps | 100 |

## Follow one packet

Long-term prediction lets a file describe part of a sound by pointing
back to earlier samples and specifying how strongly to reuse them.
A song can begin with ordinary packets before the first such instruction.
The numbers above count only packets where the first channel explicitly
used prediction in at least one frequency band. The test does not have
to parse every band of the second channel to establish that prediction occurs.

1. [Read the profile](aac-playback.md#aac_profile). For row 61 the file
   gives bytes `22 10`. Write those bits as `00100 0100 0010 000`.
   The fields mean LTP, 44.1 kHz, stereo and ordinary 1,024-sample frames.
   A changed clock or extra unsupported flags reject that description.
2. [Choose a decoder](playback-review.md#open_aac). The PSP-3000 played
   both LC controls but returned `0x807f00fd` on raw LTP packet four, the
   first predicted packet, at both rates. The adapter therefore loads
   the existing FAAD2 module, `codecs/aac_main.prx`, on demand.
3. [Initialize FAAD2](aac-main.md#module_start). Using the Main profile
   here would produce `0a 10` instead. Keep the actual profile so FAAD2
   interprets the delay and gain correctly. The module still owns the
   512 KiB heap and 64 KiB decoder stack. [Reconstruct one packet](aac-main.md#main_packet)
   and [release its history](aac-main.md#module_stop) when the song closes.
   The [distribution review](aac-main.md#distribution-review-required) remains open.
4. [Draw the chip](003-now-playing.md#song_uses_cpu) and
   [choose the drawing](003-now-playing.md#song_badges). Both opaque
   28 × 6 images live in the theme's backgrounds folder. At column 432
   on the permanent menu texture, rows 0–5 hold the ordinary image and
   rows 6–11 the selected one. That leaves both framebuffer margins intact.
   [Song information](song-information.md#prepare_info) reads the codec
   name from the English or Spanish dictionary even before playback.

## Recreate the encoder

Use the source of [FAAC 1.28](https://github.com/knik0/faac/tree/faac1_28)
from the FAAC contributors for private fixture generation on the PC.
Its library supports LTP but this CLI disables the profile switch.
From that source directory, build a separate host executable with two
different defaults. Keep the original encoder and the player unchanged.

```sh
sed -e 's/unsigned int objectType = LOW;/unsigned int objectType = LTP;/' \
    -e 's/unsigned int mpegVersion = MPEG2;/unsigned int mpegVersion = MPEG4;/' \
    frontend/main.c > ltp-encoder.c
cc -O2 -std=gnu99 -fcommon -Iinclude -iquote frontend -DHAVE_STDINT_H \
    -DHAVE_INTTYPES_H -DHAVE_GETOPT_H -DHAVE_STRCASECMP -DHAVE_UNISTD_H \
    -DPACKAGE_VERSION='"1.28"' libfaac/*.c ltp-encoder.c frontend/input.c \
    -lm -o faac-ltp
export FAAC_LTP="$PWD/faac-ltp"
```

The [generator](format-battery.md#encode) uses `--no-midside`.
With a shared window this encoder wrote the same channel's prediction
data twice. The right test tone became very quiet on both PC and PSP
emulation. Independent windows restored its level. The
[packet check](format-battery.md#prediction_count) rejects an LTP label
with no predicted bands. [Inspect](format-battery.md#inspect) also checks
the profile, channel count, rate, duration and non-silent desktop decode.

## Verification

Run `bash scripts/ppsspp-test.sh --aac-ltp` from the project root with
the encoder above. The [test](../scripts/ppsspp-test.sh) generates distinct
tones with 21 and 41 cycles per block for stereo. The
[emulator checks](../tests/ppsspp-navigation.mjs) count positive zero
crossings in each ear. They also require identical mono samples, a new
worker for each song, teardown on Stop, rejection of a truncated file and
recovery to hardware AAC-LC. Both this test and `--aac-main` passed.

The PSP and PPSSPP produced byte-identical stereo samples at block 16
of both one-second tone tests. Each test copied only one 4 KiB block.
Both development and standalone package trees include the same module,
translations and four sets of theme drawings. Standalone installation,
resume after sleep and other sample rates remain untested. Standalone MPEG-4 LTP in ADTS passed a [separate comparison](ffmpeg-aac.md) on rows 105 and 107.

For the four corrected music clips, PPSSPP and the muted PSP-3000 each
opened every row once. Both submitted 882,688 stereo pairs per 44.1 kHz
clip and 960,512 per 48 kHz clip. The longest measured pause between a
driver return and the next call on the PSP was 6.387 ms. A 48 kHz block
lasts 21.33 ms. No measured interval exceeded a block.

A separate PSP run showed the label on Now Playing and both row states
in Browse. The highlighted Aisai showed MONO and its information page
said AAC-LTP. All eight packed drawings matched their source pixels after
RGB565 conversion. English and Spanish use the same short codec name.
The LCD check used English and Classic. The malformed-file and recovery
checks ran in the emulator only.

The listener tried rows 61–64 on the PSP-3000 and reported that they sounded good. The installed v0.3 was left unchanged.
