# One-song test album

The demo pairs Kimiko Ishizaka's piano performance of J. S. Bach's
**Goldberg Variations, Variation 5** with the cover of *The Open Goldberg
Variations*. The two files are the original downloads with local names.

| File | Role and source |
| --- | --- |
| [demo/track.mp3](demo/track.mp3) | [Free Music Archive MP3](https://files.freemusicarchive.org/storage-freemusicarchive-org/music/ccCommunity/Kimiko_Ishizaka/The_Open_Goldberg_Variations/Kimiko_Ishizaka_-_06_-_Variatio_5_a_1_ovvero_2_Clav.mp3) from [the album](https://freemusicarchive.org/music/Kimiko_Ishizaka/The_Open_Goldberg_Variations/). 44.1 kHz stereo, variable bit rate, about 94 seconds. |
| [demo/cover.jpg](demo/cover.jpg) | [Wikimedia Commons cover](https://commons.wikimedia.org/wiki/File:Cover_of_the_Open_Goldberg_Variations.jpg), 250 × 250 JPEG thumbnail. |

Both sources mark the material [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/).
The recording's ID3 copyright field also identifies CC0. Its track tag is 6
on the original album. The player shows **1 of 1** because this test folder
contains one song.

## How the fixture is used

The [test launcher](../../scripts/ppsspp-test.sh) uses a sibling
`demo/track.mp3` if one exists next to the EBOOT. Otherwise it stages the
EBOOT and this folder together in a temporary directory. A plain build
does not install the demo automatically. The app looks for `cover.jpg`
and then `cover.png` inside the same directory as the MP3.

The separate `--folders` test uses a short excerpt and generated tones
in its private Memory Stick. See the [test walkthrough](../../specs/003-playback-tests.md)
for the assertions and measurements.

## File checksums

| File | SHA-256 |
| --- | --- |
| track.mp3 | `bc9570830770336441ad942a37478fcede987c1b84dfaf7ba78edc789857f757` |
| cover.jpg | `46255dd5f03dabc2bc8a066d3cf4cfb6ef377d9a915acd8880a0d9fd7f844fb8` |

## Private format comparison

Rotate albums and artists between listening tests. Use a different album
from Kaizin for the next set, such as the listener's copy of YOASOBI's
THE BOOK 4. Keep the same excerpt within a direct comparison. Preserve the
existing numbered rows so their previous measurements stay reproducible.
Record the source album in new recipes when mixing sources.

From the project root run the [conversion script](../../scripts/prepare-formats.sh)
with one local MP3 album you have permission to use.

```sh
./scripts/prepare-formats.sh "/path/to/source album"
bash scripts/ppsspp-test.sh --formats
PSPLAYER_FORMATS=tests/fixtures/formats PSPLAYER_NUMBER=02 bash scripts/ppsspp-test.sh --formats
```

The first command writes six separate albums under `tests/fixtures/formats/`,
ignored by Git. Existing songs stop the conversion so the script cannot
overwrite an earlier run. Matching 320 kbps stereo MP3s are copied unchanged.
Each other version starts from the original source. A cover.jpg travels
with each album. Each output is fully decoded for a check.

The second command generates tones in a disposable emulator directory.
The third uses a local track named like `02 - Song.mp3` in each version.
Choose a track long enough to stay playing while the debugger inspects
the first few seconds. The six subfolders are named MP3, FLAC or WAV
followed by a space and 44100 or 48000. None of these private files
belong in an EBOOT or a distributed theme.

## Private WMA album

With the 14 Kaizin WAVs and cover in `formats/WAV 44100`, run
`bash scripts/prepare-wma-test.sh` from the project root. The script
creates `formats/WMA 44100` beside the WAVs using WMA Standard v2,
44.1 kHz stereo at 128 kbit/s. A repeat checks the existing copy.
It decodes each file on the PC and writes a small list of packet
counts and filenames to `tmp/wma/album.txt`. It pads a 168-pixel copy
of the cover to a 256 × 256 RGB565 texture in `tmp/wma/cover.rgb565`.
Keep both test files on the PC. The silent run also writes a private
comparison excerpt to `tmp/wma/check.pcm`.
Only the WMA files and cover go into the new folder on the card.
Both the list and the local music stay out of Git.

The [album test](../../specs/wma-probe.md#private-album-test) uses
the console's own decoder. The original comparison started with MP3,
so this conversion tests compatibility and playback. It cannot establish
how the encoders compare when starting from a lossless recording.

## Format Battery

Use the [71-row recipe](mixed.tsv) for a single mixed album. Start with the local
WAV 44100 folder above, including its cover. Install FFmpeg with libfdk_aac,
libmp3lame and libvorbis, ffprobe, opusenc and atracdenc. From the project root run
`python3 -B scripts/prepare-mixed.py`. Set `ATRACDENC` to the executable path if
needed. For rows 57–60 set `AAC_MAIN_FFMPEG` to an FFmpeg executable with
`-aac_pred` (tested with 7.1.1). A Main label without predicted bands fails the check.
For 61–64 set `FAAC_LTP` to the [MPEG-4 LTP test encoder](../../specs/aac-ltp.md#recreate-the-encoder).
Rows 65–69 need NumPy and the bundled FAAD2 archive. The [SSR test
encoder](ssr_encoder.py) reads its codewords and filter values from that
archive and encodes the local WAVs. See the [waveform checks](../../specs/aac-ssr.md#verification).
The generator refuses to replace an existing Format Battery folder.

Keep the source files, generated recordings and manifest local. Rows 70 and 71 are stereo and mono WAV references for Ao No Waltz. Copy the 124
recordings and cover.jpg together to a new Format Battery folder under MUSIC
on your own PSP. See the [comparison and function review](../../specs/format-battery.md)
for what to expect on each platform.

### AAC Scalable rows 72–75

The [fixture encoder](scalable_encoder.py) uses NumPy and the existing
FAAD2 archive for AAC code words. The player uses Sony's hardware decoder.
Run `python3 -B tests/check-scalable.py` at the project root before building
the album. The host verifies packet layout and waveform separately because
ordinary desktop AAC decoders can refuse type 6. See the [walkthrough](../../specs/aac-scalable.md).

### ER AAC-LC rows 76–79

Use the same NumPy environment and run `python3 -B tests/check-er-lc.py`.
The VCB rows include a five-bit book for every band. The ER rows use
ordinary section lengths. The [review](../../specs/er-aac-lc.md) explains
why converting the packets leaves the music samples unchanged.

### ER AAC-LTP rows 80–83

Use NumPy and the [FAAC 1.28 LTP encoder](../../specs/aac-ltp.md#recreate-the-encoder)
from rows 61–64. Run `python3 -B tests/check-er-ltp.py` from the project
root. The generator checks the final packets for actual prediction.
The [ER AAC-LTP walkthrough](../../specs/er-aac-ltp.md) explains the
independent channel requirement and the PC waveform comparison.

### ER AAC-LTP with VCB11 on rows 84–87

Set FAAC_LTP_MAP to the [instrumented encoder](../../specs/er-aac-ltp.md#recording-the-band-boundaries)
as well. It reports where each ear stores its band information. The
generator uses those positions to rewrite the book numbers without
decoding the sound. Compare the resulting audio with the original LTP
encode before using another recording.

### AAC-LD rows 88–91

These rows use the same local FFmpeg build with libfdk_aac as HE-AAC.
The encoder option is `-profile:a aac_ld`. The recipe verifies LD,
the channel count, sample rate, packet count and decoded length.
See the [packet timing example](../../specs/aac-ld.md#function-review).

### AAC-ELD rows 92–95

Use the existing FFmpeg build with libfdk_aac. The builder selects
`-profile:a aac_eld`, checks the ELD profile and counts packets for
the 512-sample layout. The [header check](../../specs/aac-eld.md#main)
can run without private music or the PSP SDK.

### Short LD and ELD packets on rows 96–99

Keep your private copies of tracks 03, 04, 08 and 09 from THE BOOK 4 in
`tests/fixtures/formats/YOASOBI - THE BOOK 4/` with the names in
[mixed.tsv](mixed.tsv). The recipe uses the MP3s directly. Each bitrate
ending in `-480` asks libfdk_aac for `-frame_length 480`. At 48 kHz
expect about 2,000 packets in 20 seconds. The ordinary 512-sample layout
would give about 1,875. See the [playback check](../../specs/aac-eld.md#short-packets).

### ELD with SBR on rows 100–103

Add tracks 06 and 10 from the same album to the private folder above.
These four rows need an FFmpeg and ffprobe build with libfdk_aac.
The builder selects that decoder explicitly for these tracks, verifies
the treble flag in the ELD description and checks the decoded length.
The optional `-480` suffix still selects the shorter packet size.
Keep the A in A100 so alphabetical sorting keeps the album in order.

### Standalone AAC Main and MPEG-4 LTP on rows 104–107

Use the same private THE BOOK 4 source folder as rows 96–103. The
[recipe](mixed.tsv) picks four 20-second passages beginning at 01:00.
Set AAC_MAIN_FFMPEG to the FFmpeg 7.1.1 executable with -aac_pred and
FAAC_LTP to the LTP-enabled FAAC 1.28 executable used for rows 61–64.
Keep the encoders' ADTS headers for these .aac files. The [FFmpeg trial](../../specs/ffmpeg-aac.md)
uses the very same files as the normal FAAD2 listening test.

### Implicit HE-AAC on rows 108–113

Reuse the six private THE BOOK 4 songs from rows 96–103. The -implicit
setting selects FDK signaling 0 at 01:30 for 20 seconds. Check the LC
core rate and channels in each file, then decode the entire passage.
Some desktop tools guess HE-AAC v2 on a mono core. For rows 112 and 113
any duplicated output channels must match sample for sample. See the
[opening packet checks](../../specs/implicit-he.md).

### ER Scalable on rows 114–117

Use the local THE BOOK 4 tracks and the same NumPy encoder as rows 72–75.
It writes one type 20 base layer with no external protection. The recipe
takes 20 seconds starting two minutes into each track and leaves 3 dB
of headroom. Run `python3 -B tests/check-scalable.py` to compare with
ordinary Scalable, including a bad flag on the right channel.

### xHE-AAC on rows 118–121

Thanks to Christian R. Helmrich and project ecodis for
[exhale](https://gitlab.com/ecodis/exhale), the PC encoder used here.
Build exhale 1.2.2 with make and set `EXHALE` to its `bin/exhale` path
or install it on PATH. The tool and its license remain separate from
the PSP package. Use FFprobe with xHE-AAC recognition and FFmpeg with
libfdk_aac for the reference decode. Preset 5 writes the original MP4
directly. Keep its chunk offsets and decoder configuration intact.

### ATRAC3 comparison on rows 122–124

Use the [tested atracdenc revision](../../specs/atrac-playback.md#reproduce-the-comparison)
as ATRACDENC. Its `-e atrac3_lp4` preset writes 192-byte packets.
Use seconds 150 to 170 of BABY and HEART BEAT from the local THE BOOK 4
folder. Keep the 3 dB headroom in the intermediate WAV when comparing
levels. For row 124 use the default `-e atrac3` with the same HEART BEAT
WAV as row 123. The WAV inputs should be byte-for-byte identical.
See the [device checks](../../specs/atrac-playback.md#lp4-in-format-battery).
