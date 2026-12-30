# Enhanced low-delay AAC in M4A and audio MP4

Play Yoku on row 92 of [Format Battery](format-battery.md). Browse
and Now Playing show AAC-ELD and the CPU chip. On row 94 the MONO
drawing appears too. One channel goes to both ears. The chip tells
you that the main processor decodes the music.

ELD stands for enhanced low delay. At 48 kHz the decoder delivers
512 pairs in about 10.67 ms of music. The earlier [AAC-LD](aac-ld.md)
recordings have the same timing. FDK needs a different description
to make sense of the compressed sound.

## Supported recordings

Use one audio track in M4A or MP4 with a matching 44.1 or 48 kHz clock
and one or two channels. Plain ELD has a four-byte description.
[Single-rate spectral band replication](#eld-with-sbr) uses six or seven
bytes to explain how to rebuild treble. Both support 480 or 512 samples
per channel. Unsupported layouts include extra protection and a doubled clock. See [short packets](#short-packets) for the length flag.

The [firmware probe](he-aac.md) tested locally generated mono and
stereo tone packets at both rates. We kept an AAC-LC control for each
clock. The raw trials passed the original ELD payloads. Framed trials
added the test harness's ordinary ADTS header, which cannot signal ELD.
PPSSPP returned 1,024 pairs for each control and zero for the ELD
trials. The PSP-3000 returned 4,096 bytes per control block and rejected
the first packet in all 32 ELD trials with `0x807f00fd`. This describes
the firmware interface and settings we tried.

## Function review

```mermaid
flowchart TD
    A[Read AAC description] --> B{Extended type 39?}
    B -->|No| C[Keep existing profile selection]
    B -->|Yes| D{Supported clock, channel count and ELD settings?}
    D -->|No| E[Show Unsupported and skip]
    D -->|Yes| F[Open he2.prx with the ELD profile]
    F --> G[FDK decodes 480 or 512 samples per channel]
    G --> H{One channel?}
    H -->|Yes| I[Duplicate samples backwards]
    I --> J[Submit the decoded stereo pairs]
    H -->|No| J
```

1. [aac_profile](aac-playback.md#aac_profile) reads the four bytes
   `f8 e8 40 00`. The first five bits are all ones. That instructs the
   reader to add 32 to the next six bits, `000111`. The result is
   type 39. The four clock bits are `0100`, which means 44,100 Hz.
   The four channel bits straddle two bytes and give `0010`, or stereo.
   Changing 40 to 50 in hexadecimal sets the shorter frame flag.
   [m4a_header](aac-playback.md#m4a_header) preserves the short
   layout in the profile ID sent to the worker.
2. [open_aac](playback-review.md#open_aac) uses 512 pairs per packet on row 92.
   At ten seconds, skip the first 861 complete packets at 44,100 Hz.
   The file has 1,724 packets, leaving 863 × 512 = 441,856 pairs.
   Elapsed time comes from RAM when resuming, independent of the normal
   startup preference.
3. [module_start](he-aac-stereo.md#module_start) reconstructs the four
   bytes while the module owns the startup message. For row 93,
   `e0 | (3 << 1)` gives `e6` for 48 kHz. The same FDK 2.0.3 module
   already serves LD and HE-AAC v2. It keeps its 1 MiB private heap,
   64 KiB worker stack and two 8 KiB output banks. A rejected setup
   releases its allocations without publishing the decoder.
4. [decode_packet](he-aac-stereo.md#decode_packet) checks each decoded
   block against the configured clock, channel count and length.
   Mono expands from the end so that the extra right sample never
   overwrites unread data. On row 92 only the first 2 KiB of each bank reach
   the speakers. [module_stop](he-aac-stereo.md#module_stop) joins the
   worker before closing FDK and releasing the allocator.
5. [song_uses_cpu](003-now-playing.md#song_uses_cpu) selects the chip.
   [song_badges](003-now-playing.md#song_badges) skips the two extra
   IDs that share ER artwork. ELD's offset 8 becomes slot 6, one past LD.
   Each theme supplies separate 28 × 6 drawings at x = 432, rows 72–77
   and 78–83 on the existing menu texture. English and Spanish supply
   the short fallback and the full name for
   [prepare_info](song-information.md#prepare_info).
6. [encode](format-battery.md#encode) selects the ELD encoder for the
   new rows. [inspect](format-battery.md#inspect) checks profile, rate,
   channels, packet count and decoded duration. The private music and
   measured manifest stay out of Git.

### [`main`](../tests/check-aac-eld.c#L27)

Run this from the project root. It tests the actual profile reader.
The same byte that identifies stereo can also request a 480-sample
packet. The test checks both results and preserves the LD control.

```sh
cc -Isrc -Wall -Wextra -Werror tests/check-aac-eld.c -o /tmp/check-aac-eld
/tmp/check-aac-eld
```

```c
int main(void) {
    /* Rows 92 through 95. The second byte changes the clock, and the
     * third distinguishes two speakers from one duplicated channel. */
    const unsigned char songs[][4] = {
        {0xf8, 0xe8, 0x40, 0}, {0xf8, 0xe6, 0x40, 0},
        {0xf8, 0xe8, 0x20, 0}, {0xf8, 0xe6, 0x20, 0}
    };
    unsigned int mono = 0; /* Read this result only after a successful match. */
    /* Test each row once. Even indices use 44.1 kHz and odd ones use
     * 48 kHz. The last two rows must set MONO in both cases. */
    for (unsigned int i = 0; i < 4; ++i) {
        unsigned int rate = i % 2 ? 48000 : 44100;
        assert(aac_profile(songs[i], 4, rate, &mono) == AUDIO_AAC_ELD);
        assert(mono == (i >= 2));
    }
    /* A short record ends before the decoder flags. Matching the two
     * leading bytes cannot justify reading beyond the caller's length. */
    assert(aac_profile(songs[0], 2, 44100, &mono) == AUDIO_UNSUPPORTED);
    assert(aac_profile(songs[0], 3, 44100, &mono) == AUDIO_UNSUPPORTED);
    /* The clock in the sound entry must match the encoded rate. */
    assert(aac_profile(songs[0], 4, 48000, &mono) == AUDIO_UNSUPPORTED);
    /* Try each rate twice, first stereo then mono. Keep each
     * description local to one pass so changing a flag cannot affect
     * the next case. LD starts the channel field six bits earlier. */
    for (unsigned int i = 0; i < 4; ++i) {
        unsigned int rate = i % 2 ? 48000 : 44100;
        unsigned char eld[] = {0xf8, songs[i][1], songs[i][2] | 0x10, 0};
        /* In LD the clock index ends at bit 7 of the second byte.
         * 0xba is the start of a 44.1 kHz header. At 48 kHz the
         * index is 3, split between 0xb9 and the following 0x80. */
        unsigned char ld[] = {i % 2 ? 0xb9 : 0xba,
                              (i % 2 ? 0x80 : 0) | (i >= 2 ? 0x08 : 0x10) | 1, 0};
        assert(aac_profile(eld, 4, rate, &mono) == AUDIO_AAC_ELD_480);
        assert(mono == (i >= 2));
        assert(aac_profile(ld, 3, rate, &mono) == AUDIO_AAC_LD);
        assert(mono == (i >= 2));
        /* Toggle only the length. A mono file must stay mono. */
        ld[1] |= 4;
        assert(aac_profile(ld, 3, rate, &mono) == AUDIO_AAC_LD_480);
        assert(mono == (i >= 2));
        /* A missing or unfamiliar last byte makes even a short LD
         * packet unsafe. Neither result may select a decoder. */
        assert(aac_profile(ld, 2, rate, &mono) == AUDIO_UNSUPPORTED);
        ld[2] = 1;
        assert(aac_profile(ld, 3, rate, &mono) == AUDIO_UNSUPPORTED);
    }
    /* Keep refusing extra tools, three channels and nonzero padding
     * even when the 480-pair bit by itself is supported. */
    const unsigned char extra_tool[] = {0xf8, 0xe8, 0x51, 0};
    const unsigned char surround[] = {0xf8, 0xe8, 0x60, 0};
    const unsigned char extra[] = {0xf8, 0xe8, 0x40, 1};
    assert(aac_profile(extra_tool, 4, 44100, &mono) == AUDIO_UNSUPPORTED);
    assert(aac_profile(surround, 4, 44100, &mono) == AUDIO_UNSUPPORTED);
    assert(aac_profile(extra, 4, 44100, &mono) == AUDIO_UNSUPPORTED);
    /* The four music clips use one common clock for the compressed
     * and reconstructed sound. Rows 100 and 103 add five settings bits.
     * Rows 101 and 102 use a shorter description and shorter packets. */
    const unsigned char sbr[][7] = {
        {0xf8, 0xe8, 0x41, 0x2e, 0xc0, 0xae, 0},
        {0xf8, 0xe6, 0x51, 0x2e, 0xe0, 0},
        {0xf8, 0xe8, 0x31, 0x30, 0xc0, 0},
        {0xf8, 0xe6, 0x21, 0x28, 0x80, 0xbc, 0}
    };
    /* Try each row at its recorded rate. Removing the last byte
     * must fail even when the surviving prefix looks like ELD. */
    for (unsigned int i = 0; i < 4; ++i) {
        unsigned int rate = i % 2 ? 48000 : 44100;
        unsigned int size = i == 0 || i == 3 ? 7 : 6;
        AudioFormat expected = size == 6 ? AUDIO_AAC_ELD_SBR_480 : AUDIO_AAC_ELD_SBR;
        assert(aac_profile(sbr[i], size, rate, &mono) == expected);
        assert(mono == (i >= 2));
        assert(aac_profile(sbr[i], size - 1, rate, &mono) == AUDIO_UNSUPPORTED);
    }
    /* The clock bit and extra protection each require handling that
     * the ordinary single-rate worker does not provide. */
    unsigned char variant[] = {0xf8, 0xe8, 0x41, 0xae, 0xc0, 0xae, 0};
    assert(aac_profile(variant, 7, 44100, &mono) == AUDIO_UNSUPPORTED);
    variant[3] = 0x2e;
    variant[6] = 1;
    assert(aac_profile(variant, 7, 44100, &mono) == AUDIO_UNSUPPORTED);
    /* Row 118 uses one stereo element and two matching 44.1 kHz
     * clock fields. The last bytes carry the recording's loudness. */
    unsigned char xhe[] = {0xf9, 0x48, 0x44, 0x22, 0x1c, 0xc0, 0x58, 0x52,
                           0, 0x20, 0, 0x96, 0x98, 0x46, 0xe0, 0xb8, 0};
    assert(aac_profile(xhe, sizeof(xhe), 44100, &mono) == AUDIO_XHE && !mono);
    /* Byte two ends in 4. An outer 48 kHz clock would play the same
     * samples at a different speed, so neither clock may win by default. */
    assert(aac_profile(xhe, sizeof(xhe), 48000, &mono) == AUDIO_UNSUPPORTED);
    /* Starting at the two-byte minimum read by the caller, try each
     * incomplete prefix. Only the full layout may start the FDK worker. */
    for (unsigned int n = 2; n < sizeof(xhe); ++n) {
        assert(aac_profile(xhe, n, 44100, &mono) == AUDIO_UNSUPPORTED);
    }
    /* Keep both channel counts and the actual element in agreement.
     * A stereo element with a mono label would mislead the listener. */
    xhe[2] = 0x24;
    xhe[3] = 0x21;
    assert(aac_profile(xhe, sizeof(xhe), 44100, &mono) == AUDIO_UNSUPPORTED);
    xhe[6] = 0x18;
    assert(aac_profile(xhe, sizeof(xhe), 44100, &mono) == AUDIO_XHE && mono);
    /* Switch the frame length away from the tested 1,024 samples. */
    xhe[3] = 0x41;
    assert(aac_profile(xhe, sizeof(xhe), 44100, &mono) == AUDIO_UNSUPPORTED);
    /* All accepted and rejected descriptions produced the expected result. */
    return 0;
}
```

## Verification

The original build below tested 512 pairs. It rejected the short flag, which [rows 96–99](#short-packets) now exercise as a valid layout.

| Row | Track | File | Channels | Hz | Target kb/s | Description | Output pairs on both systems | Longest PSP gap |
| --- | --- | --- | ---: | ---: | ---: | --- | ---: | ---: |
| 92 | Yoku | M4A | 2 | 44100 | 128 | f8 e8 40 00 | 882688 | 4.848 ms |
| 93 | Taikutsuwo Saienshinaide | MP4 | 2 | 48000 | 160 | f8 e6 40 00 | 960512 | 4.079 ms |
| 94 | Yoruwahonoka | MP4 | 1 | 44100 | 72 | f8 e8 20 00 | 882688 | 2.515 ms |
| 95 | Kotonoha | M4A | 1 | 48000 | 80 | f8 e6 20 00 | 960512 | 2.659 ms |

- **PC and packages.** The header test passed. Both development and
  standalone builds passed package checks for English, Spanish and
  four themes. Both ELD badge drawings in each packed texture matched
  the corresponding PNG after conversion to RGB565.
- **PPSSPP.** All four tracks completed with zero late blocks, as did
  earlier HE-AAC v2 rows 53 and 56 and LD rows 88 and 91. In Spanish
  the shorter packet flag produced No compatible. The player could
  still play and pause a valid file. A private wrapper supplied ten
  seconds directly to the decoder and measured 441,856 output pairs.
- **PSPLink.** All four files matched the original copies after upload.
  Each opened once and advanced without late submissions during muted
  playback. The table measures the longest time between returning from
  one driver call and submitting the next block. It includes file reads
  and decoding. It does not measure battery drain or CPU utilization.
  The English player showed AAC-ELD in Browse and Song information,
  CPU on the details page and MONO only on 94 and 95. Cross on a
  temporary `f8 e8 50 00` copy left playback idle. The test removed
  that file after verifying its bytes. The ten-second decoder start
  produced the same 441,856 remaining pairs and advanced to row 93.
  Separate short runs switched through rows 53–56 and 88–91 with
  output on every row and no late submissions.

The initialization guard still wraps the existing module load and
audio setup. The interval before YAPMP installs its switch handler
remains outside its control. Actual POWER, sleep and wake, standalone
playback and independent encoder variants remain unverified. The
installed v0.3 is unchanged.

## Listening check

The listener reported that the four tracks sounded good and requested
a change of album for the next listening sessions.

## Short packets

Play UNDEAD on row 96. The screen still says AAC-LD. Each packet now
contains 480 samples for each ear. At 48 kHz, 100 such packets play
for exactly one second. Both packet lengths use the same on-demand
FDK module, stack, heap and two output banks. The player adds no
per-song field and allocates no new texture.

### Follow a ten-second bookmark

1. [aac_profile](aac-playback.md#aac_profile) sees `ba 15 00` on row
   96. The difference from `ba 11 00` is bit 2 of the second byte.
   ELD puts its length flag in bit 4 of the third byte. On row 98,
   `0x30` means mono plus the short flag. If the description ends
   too early or requests extra tools the reader returns Unsupported.
2. [open_aac](playback-review.md#open_aac) divides ten seconds times
   44,100 pairs per second by 480 and skips 918 complete packets.
   That starts at pair 440,640, within one packet of 441,000.
   Try dividing by 512 instead. Skipping only 861 packets of 480
   would replay about 0.63 seconds. The module receives the original
   short profile ID in the same startup message as before.
3. [module_start](he-aac-stereo.md#module_start) puts the bit back
   for FDK. [decode_packet](he-aac-stereo.md#decode_packet) checks
   for 480 pairs before sending 1,920 bytes to the two speakers.
   A different count fails the packet. This keeps the unused tail
   of the previous block out of the sound.
4. [song_uses_cpu](003-now-playing.md#song_uses_cpu) includes both
   short layouts. [song_badges](003-now-playing.md#song_badges)
   changes only its local ID before selecting the existing normal or
   highlighted artwork. [prepare_info](song-information.md#prepare_info)
   reuses the matching profile and MPEG-4 names in both dictionaries.
5. [The fixture builder](../scripts/prepare-mixed.py#L277) takes the
   named private MP3s from THE BOOK 4. [encode](format-battery.md#encode)
   keeps the artist and separates the bitrate from the length.
   [inspect](format-battery.md#inspect) checks the decoded recording and
   catches a wrong packet count even if the profile label is correct.
   The [host test](#main) exercises both lengths at both rates for
   mono and stereo, including malformed descriptions.

### Short packet measurements

| Row | YOASOBI recording | Profile | Configuration | Hz | Channels | Output pairs on each platform | Longest PSP gap |
| --- | --- | --- | --- | ---: | ---: | ---: | ---: |
| 96 | UNDEAD | LD | ba 15 00 | 44100 | 2 | 882720 | 4.542 ms |
| 97 | PLAYERS | LD | b9 8d 00 | 48000 | 1 | 960480 | 2.615 ms |
| 98 | Biri-Biri | ELD | f8 e8 30 00 | 44100 | 1 | 882240 | 3.257 ms |
| 99 | New me | ELD | f8 e6 50 00 | 48000 | 2 | 960480 | 4.139 ms |

- **Native check.** Stereo LD and mono ELD tones at both clocks
  gave no output in PPSSPP and failed with `0x807f00fd` on the PSP
  in all 32 trials. Both LC controls succeeded. Framed trials used
  ordinary ADTS, which cannot describe these profiles. The raw trials
  used the original payloads.
- **PPSSPP.** All four clips and 512-pair rows 88, 91, 92 and 95
  completed with no late blocks. The Spanish UI showed the CPU,
  rate, profile and mono indicators. The malformed LD copy showed
  No compatible and a valid song still played and paused.
- **PSPLink.** All four uploaded clips matched the originals byte for
  byte and completed with no late blocks. English Song information
  showed AAC-LD for UNDEAD and CPU for Biri-Biri. The temporary
  `ba 15 01` file stayed Unsupported with no decoder open. It was
  removed after readback. Switching through 91–96 also gave output
  on every track with no late submissions. Both platforms produced exactly 442,080
  pairs at the ten-second start on 96, or (1,839 − 918) × 480.
- **Package.** Checked both trees including the dictionaries, modules
  and four themes. The installed v0.3 was left alone. Standalone
  playback, physical POWER and wake, other encoders and other treble
  configurations still need separate tests.

**Listener check.** The listener reported that rows 96–99 sounded OK on the PSP-3000.

## ELD with SBR

Select BABY on row 100. Browse shows the existing AAC-ELD artwork.
In Song information the codec reads **AAC-ELD + SBR**. SBR means
spectral band replication. It tells the decoder how to reconstruct
high frequencies using lower ones. The second BABY on row 102
also has SBR, with a single channel and shorter packets.

The supported layouts keep the clock at 44.1 or 48 kHz throughout.
We accept the six-byte and seven-byte forms below, without error
protection, a second optional field group or spatial audio. An ELD
description requesting a doubled clock is still Unsupported.

### Follow the settings from the file to FDK

```mermaid
flowchart TD
    A[Read the ELD description] --> B{SBR flag set?}
    B -->|No| C[Check plain ELD]
    B -->|Yes| D{Verified clock, channels and settings?}
    D -->|No| E[Unsupported]
    D -->|Yes| F{Playback requested?}
    F -->|No| G[Keep only the profile and labels]
    F -->|Yes| H[Copy six or seven original bytes]
    H --> I[Open the existing FDK module]
    I --> J[Decode and verify 480 or 512 pairs]
```

1. [aac_profile](aac-playback.md#aac_profile) reads `f8 e8 41 2e c0 ae 00`.
   Byte 2 is `0x41`. The upper bits describe stereo and the last bit asks
   for SBR. Byte 5 is `0xae`, binary `10101110`. Its first two bits
   request five extra settings bits. A seventh byte must be present
   and zero. Changing `2e` to `ae` in byte 3 requests rate doubling.
   The player refuses that combination before loading any decoder.
2. [audio_probe](playback-review.md#audio_probe) and
   [track_info_load](003-now-playing.md#track_info_load) ask
   [m4a_header](aac-playback.md#m4a_header) for labels without
   retaining these settings. Only playback gives
   [aac_rate](aac-playback.md#aac_rate) a place to copy them before
   its local file buffer disappears.
3. [open_aac](playback-review.md#open_aac) creates one temporary
   [startup message](../src/audio/codec.h). The original 20 bytes on
   PSP describe the decoder, rate, profile and channel count. The
   extended message adds eight bytes, one for length and seven for
   content. Other AAC modules still receive exactly 20 bytes.
4. [module_start](he-aac-stereo.md#module_start) checks the message
   size before accessing that extra space. FDK reads the actual band
   settings before the call returns. The same on-demand heap, worker
   and banks serve the entire song. The SBR description needs no
   permanent copy in the queue. A failed setup releases its decoder
   and leaves the caller without an output function.
5. [song_uses_cpu](003-now-playing.md#song_uses_cpu) and
   [song_badges](003-now-playing.md#song_badges) keep the CPU warning
   and both theme drawings. [prepare_info](song-information.md#prepare_info)
   reads the longer label from the English or Spanish dictionary.
6. [encode](format-battery.md#encode) enables SBR and
   [inspect](format-battery.md#inspect) checks the ELD flag and
   decoded duration using desktop FDK. The default desktop decoder
   rejected this variant. Compare the [host cases](#main) with the
   real descriptions, including the last byte in each one.

### ELD with SBR results

| Row | Song | Hz | Channels | Pairs per packet | Description | Pairs submitted on each platform | Longest PSP gap |
| --- | --- | ---: | ---: | ---: | --- | ---: | ---: |
| 100 | BABY | 44100 | 2 | 512 | f8 e8 41 2e c0 ae 00 | 882688 | 7.247 ms |
| 101 | HEART BEAT | 48000 | 2 | 480 | f8 e6 51 2e e0 00 | 960480 | 6.213 ms |
| 102 | BABY | 44100 | 1 | 480 | f8 e8 31 30 c0 00 | 882720 | 4.139 ms |
| 103 | HEART BEAT | 48000 | 1 | 512 | f8 e6 21 28 80 bc 00 | 960512 | 3.621 ms |

- **Firmware.** All 32 ELD-SBR trials yielded no output in the emulator
  and failed at the first packet on the PSP with `0x807f00fd`. Both
  AAC-LC controls returned sound. As in the earlier probe, ordinary ADTS
  framing cannot signal ELD. Raw trials used the unmodified payloads.
- **PC.** Header assertions passed. Address and undefined behavior
  checks read all twelve low-delay files from rows 92–103 with and
  without the optional startup copy. Only the last four filled it.
  The mono encoder targets of 32 kb/s produced about 36 kb/s.
- **PPSSPP.** The four clips and earlier rows 53, 92, 96 and 98
  finished with zero late blocks. The Spanish details showed the
  full label. The unsupported clock case stayed silent. A normal song
  could still play and pause. At ten seconds, row 100 produced 441,856
  remaining pairs.
- **PSPLink.** The four copies matched the PC files. All opened once
  and played to the end with no late submissions. The English details
  showed AAC-ELD + SBR. The doubled-clock copy stayed Unsupported
  without a decoder open.
  Starting at ten seconds matched PPSSPP exactly. That check sets
  the requested second directly and does not simulate POWER.
- **Treble and channel check.** In a separate muted run we copied
  512 pairs from block 16 of each generated test tone. Those two
  blocks were byte-identical between emulator and PSP. The stereo
  example kept distinct low tones and the left high band. Its
  strongest high-frequency component was at bin 172 of a 512-point
  spectrum, also the peak on desktop FDK. The mono example peaked
  at bin 164 on both and gave identical left and right samples on
  PSP. This checks one block per tone. Listening is still a separate test.
  Both tones and the unsupported test copy were removed after readback.
- **Packages.** Both package trees passed checks including the four
  themes and both dictionaries. The regular player still loads FDK
  on demand. The installed v0.3 was unchanged. Standalone playback,
  POWER during startup and sleep and wake remain untested here.

The listener reported the music sounded right. The listener wants
to enjoy music and leaves technical verification to the developer.

### Compare the decoded music

A muted playback run checked decoder output just before submission to
the speaker driver. The measurement wrapper was private to that run.
It used a separate statistics table during playback and wrote results
only on exit. The regular player has no statistics table or extra work.

Reproduce the reference on a PC with the same private recording.
Ignoring the MP4 edit list and disabling automatic trimming preserves
whole packets so that the reference can include the decoder warm-up.
Read the output as signed 16-bit values, little byte first. Repeat each
mono value in both channels without applying a stereo mix or attenuation.

```sh
ffmpeg -v error -ignore_editlist 1 -flags2 +skip_manual -codec:a libfdk_aac \
  -i "$file" -af asetpts=N/SR/TB -f s16le -
```

For each packet, count pairs, accumulate the squares of all samples in
64 bits, find the peak magnitude, count values reaching either 16-bit
limit and count pairs with unequal channels. To check the waveform too,
compare both channels at the start and each quarter of the packet.
For example, a 480-pair block supplies pairs 0, 120, 240 and 360.
The level comparison uses every sample. The waveform comparison uses
only the selected pairs.

A separate transition check moved from 98 through 100 and back to 99.
The timing counter included time spent playing 100 when it saw 99 again.
On a second run going from 100 to 99 to 98 with one visit per song,
all three submitted audio with no late blocks.

**Result for rows 96–103.** The separate measurement run submitted
7,372,320 stereo pairs in each environment. Both PPSSPP and the PSP
opened each recording once with zero late blocks. Their per-packet
statistics, checksums and sampled values matched byte for byte.
Every mono pair had equal left and right values. Every stereo clip
had more than 880,000 pairs with distinct left and right values.

Against desktop FDK, each clip's overall level differed by less than
0.001 dB. Some samples reached the 16-bit limits. The counts matched
desktop FDK on each track, with the largest proportion on UNDEAD
at 0.1801%. This check found no additional full-scale samples on PSP.

The first four clips aligned with the reference without a shift.
On 100–103 the PSP waveform followed desktop FDK by 32 pairs
(0.73 ms at 44.1 kHz or 0.67 ms at 48 kHz). We measured a constant
offset, without changing playback. After alignment the sampled
comparison covered 120,944 channel values across the eight clips.
The signal to error ratio ranged from 70.9 to 86.8 dB. This comparison
checks the digital output and leaves the physical speakers and headphones
to the listening check.
