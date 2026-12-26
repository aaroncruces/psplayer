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
