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

Use the [64-row recipe](mixed.tsv) for a single mixed album. Start with the local
WAV 44100 folder above, including its cover. Install FFmpeg with libfdk_aac,
libmp3lame and libvorbis, ffprobe, opusenc and atracdenc. From the project root run
`python3 -B scripts/prepare-mixed.py`. Set `ATRACDENC` to the executable path if
needed. For rows 57–60 set `AAC_MAIN_FFMPEG` to an FFmpeg executable with
`-aac_pred` (tested with 7.1.1). A Main label without predicted bands fails the check.
For 61–64 set `FAAC_LTP` to the [MPEG-4 LTP test encoder](../../specs/aac-ltp.md#recreate-the-encoder).
The generator refuses to replace an existing Format Battery folder.

Keep the source files, generated recordings and manifest local. Copy the 64
recordings and cover.jpg together to a new Format Battery folder under MUSIC
on your own PSP. See the [comparison and function review](../../specs/format-battery.md)
for what to expect on each platform.
