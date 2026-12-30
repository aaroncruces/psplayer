# xHE-AAC music on the PSP

Play New me on row 118 of Format Battery. The xHE-AAC label describes the
recording. The chip means that the main CPU is doing the decoding.
PLAYERS on row 120 also has MONO because the same sound goes to both ears.

## What works

The first four files use [Christian R. Helmrich’s exhale 1.2.2](https://gitlab.com/ecodis/exhale)
at preset 5. Thanks to the author and project ecodis for the encoder.
It runs on the test PC only. The player uses the existing
[FDK AAC source and notices](he-aac-stereo.md) in the on-demand he2.prx.
The player needs no additional module, speaker bank, worker thread or
decoder heap. It copies at most 17 settings bytes during AAC startup.
The extra fields stay off the per-song list.

Unified Speech and Audio Coding (USAC) is the format behind xHE-AAC.
The reader accepts a single audio track in M4A or MP4, mono or stereo,
44.1 or 48 kHz, with the tested 17-byte settings and 1,024 samples per
channel per packet. This is a music subset. Other configurations,
SBR, speech transitions and other encoders are unverified. An unrecognized
type 42 description gets Unsupported. A damaged packet can still fail
during playback. The first xHE fixtures have no embedded artist tag.

## Function review

Follow row 118 through these full source excerpts.

1. [encode](format-battery.md#encode) takes seconds 12–32 and leaves 3 dB of headroom. [inspect](format-battery.md#inspect) verifies the profile and decodes the entire file with desktop FDK.
2. [aac_profile](aac-playback.md#aac_profile) reads the first eleven bits of `f9 48`. Five ones escape the ordinary type field. The next six give ten, so the type is 32 + 10 = 42. The next two bytes, `44 22`, confirm a 44.1 kHz stereo layout. Try changing `22` to `42` as in the rejected example. That requests a different frame layout.
3. [aac_rate](aac-playback.md#aac_rate) gives playback the original settings in [AacFileConfig](../src/audio/codec.h). Browse passes NULL. [m4a_header](aac-playback.md#m4a_header) checks the first chunk offset. The exhale writer places two bytes, `7a 32`, before the first packet in these four files. Feeding those two bytes to FDK would misalign the packet.
4. [m4a_position](aac-playback.md#m4a_position) keeps the start of the containing group of packets. For a ten-second bookmark at 44.1 kHz, floor(441000 / 1024) is 430. This file starts a new group at packet 420, counting from zero. [open_aac](playback-review.md#open_aac) therefore decodes ten packets silently to restore the history. It rejects a warm-up longer than 100 packets. Other AAC profiles still seek directly.
5. [module_start](he-aac-stereo.md#module_start) checks the startup message length and passes the exact bytes to FDK. [decode_packet](he-aac-stereo.md#decode_packet) verifies the returned rate, channels and length. On row 120 it copies samples backwards into two slots per instant so it never overwrites a sample it still needs.
6. [song_uses_cpu](003-now-playing.md#song_uses_cpu) requests the chip. [song_badges](003-now-playing.md#song_badges) selects one of two theme drawings. [prepare_info](song-information.md#prepare_info) reads the translated profile name. The [header test](aac-eld.md#main) tries each incomplete prefix and two contradictory channel descriptions.

## Why the initial tracks sounded quiet

The listener reported that **all four** xHE tracks sounded too low. The
original PC reference used the same default FDK loudness adjustment as
the PSP. That comparison caught differences between machines but missed
a gain change common to both. The encoder had written the loudness of
each song into the file. FDK selected a target of −24 dBFS, with 0 dBFS
representing the digital maximum. Each track therefore lost a different
amount of level.

[The startup function](he-aac-stereo.md#module_start) passes −1 for
`AAC_DRC_REFERENCE_LEVEL` only on the new xHE decoder. Here −1 means
disable automatic normalization. It is not a gain of −1 dB. The decoder
closes on failure before the player can send it any audio. Existing
HE v2, LD and ELD instances retain their own defaults. System volume
and speaker gain remain unchanged.

| Row | Track | Original FDK output vs encoder input | Corrected PPSSPP and PSP vs input |
| --- | --- | ---: | ---: |
| 118 | New me | −12.27 dB | −0.02 dB |
| 119 | Biri-Biri | −12.51 dB | −0.01 dB |
| 120 | PLAYERS | −10.54 dB | −0.04 dB |
| 121 | UNDEAD | −11.05 dB | −0.05 dB |

The [level check](../tests/check-xhe-levels.py) recreates the encoder
input from the local source MP3, with the same fades, channel count and
3 dB of test headroom. No second xHE decoder sets the expected level.
For example, the first left channel originally carried about 2.33 trillion
units of squared sample energy. After the fix it carried 39.14 trillion.
Ten times the base-ten logarithm of 39.14 divided by 2.33 gives a
12.25 dB recovery. The displayed table rounds to the nearest 0.01 dB.

Run `python3 -B tests/check-xhe-levels.py trace.tsv` on a complete muted
diagnostic run. Each tab-separated line contains the row, open count,
rate, accepted stereo pairs, elapsed microseconds, largest submission
gap in microseconds, late count, left and right sums of squares, left
and right absolute peaks and number of pairs with unequal samples.
Row 118 is line 118. The script rejects a 0.1 dB deviation in either
ear or a peak reaching the signed 16-bit limit. The corrected full PSP run peaked at 28,179 of 32,767. Short bookmark runs
use the corresponding part of a full reference decode separately.

## Verification

- The hardware experiment used synthetic tones with the existing [AAC probe](he-aac.md). PPSSPP produced no usable xHE output. On PSP-3000 the LC controls completed all 16 packets. Every tested xHE combination failed on packet one with `0x807f00fd`. The probe tries raw and ADTS-wrapped packets with the available AAC settings. This establishes the result for that interface. FDK succeeded, so no shared FFmpeg fallback was needed.
- Regenerating all four tracks from the recipe reproduced their compressed payloads. The PC header test accepted both channel counts and rejected short descriptions, mismatched clocks, a mismatched element and an untested frame length.
- PPSSPP and PSPLink both played rows 118–121 automatically and repeated them from ten-second bookmarks. Both kept the altered fifth file silent and marked it Unsupported. The temporary file was removed after readback. The PSP song information panel identified xHE-AAC (USAC) and 00:20.
- Full runs submitted 882,688 pairs at 44.1 kHz and 960,512 at 48 kHz. Bookmarks submitted 442,368 and 481,280 respectively. No late submissions were recorded. The initial PSP run's longest measured gap outside the blocking audio call was 10.961 ms. The corrected full run reached 9.458 ms. This measures time between blocks, not CPU utilization or battery life.
- Both stereo tracks had distinct left and right output. The mono tracks had identical samples in both channels. Integrated channel energy differed from desktop FDK by less than 0.001 dB from the start and 0.003 dB at the bookmark. These are level checks. They do not prove every individual sample matched.
- Both packages built with English and Spanish strings and separate normal and selected drawings for all four themes. The packed pixels matched the PNGs. The installed v0.3 was left untouched. Standalone, physical POWER and sleep/wake remain untested for xHE.
- PPSSPP replayed ELD with SBR on rows 100–103 with identical per-channel energy, peak and sample counts before and after the xHE level correction. PSPLink finished row 100 and advanced to 101 before the automated stop.
- The listener reported low volume on all four original tracks. After disabling automatic normalization only for xHE, the listener confirmed good sound on the same files on the PSP-3000. PSPLink confirmed YAPMP_HE2 was loaded.
