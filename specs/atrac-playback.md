# ATRAC3 and ATRAC3plus on the PSP

In **Kaizin Formats → ATRAC**, start row one, then switch to row two.
Both files end in `.oma`. The small plus on the second badge means Sony
will give the player twice as many samples per call. Both songs still
play at the same speed.

```mermaid
flowchart TD
    A[Open a folder] --> B[Read the EA3 or RIFF header]
    B --> C[Store the badge and rate in the row]
    C --> D[Press Cross]
    D --> E[Reopen and check the file on the audio thread]
    E -->|Bad header or partial packet| F[Stay on this song and report failure]
    E -->|Complete packets| G[Load Sony services and at3.prx]
    G --> H[Read one packet]
    H --> I[Decode into the free sound row]
    I -->|Failure| F
    I -->|First plus packet used with no output| H
    I -->|Success| J[Submit to speakers]
    J -->|More packets| H
    J -->|Last packet| K[Drain sound and release decoder]
```

## How to read the numbers

| Example in the comparison album | Input bytes per packet | Output pairs | Time at 44,100 Hz |
| --- | ---: | ---: | ---: |
| AT3 on rows 1 and 3 | 384 | 1,024 | 23.2 ms |
| AT3+ on rows 2 and 4 | 2,048 | 2,048 | 46.4 ms |

Each pair holds two 16-bit values. The larger row needs 8,192 bytes.
Two rows plus one 2,048-byte input give **18 KiB** of audio buffers in
the on-demand module. This excludes code, firmware workspace and the
player's existing allocations. Neither file length nor album size changes
these buffers. The two badge pairs fit the existing Classic format page.

Try a saved position of one second. In the first recording, skip 43 packets,
or 16,512 bytes after the header. That lands 68 pairs before 44,100.
A missing file or an out-of-range bookmark fails the open. The reader
uses whole packets, including encoder padding. It does not promise exact
gapless cuts, read loop markers or apply game loop points.

## What to open in the source

1. [Recognize both wrappers](playback-review.md#audio_atrac) and
   [record the result in Browse](../src/files/file_worker.c).
2. [Start playback](playback-review.md#open_atrac) only after rechecking
   the file. A folder scan loads no codec.
3. [Pass each packet](playback-review.md#pcm_read) to the module below.
   [Close the song](playback-review.md#pcm_close) after sound drains,
   then [return both Sony services](playback-review.md#pcm_release).
4. [Firmware imports](../src/modules/codecs/at3_import.S) use the packet calls
   listed in [PPSSPP's Sony API table](https://github.com/hrydgard/ppsspp/blob/v1.20.4/Core/HLE/sceAtrac.cpp#L1063-L1097).
   These two calls are absent from the installed SDK header.

## Profile badges

Move between HEART BEAT on rows 123 and 124. Both names end in .at3.
The small badge changes because the header tells us how many bytes hold
the next 1,024 pairs of samples. Each pair gives one instant of left and
right sound. The clock stays at 44,100 pairs per second.

| Bytes per packet | Browse, Playlist and Now Playing | Song information |
| ---: | --- | --- |
| 192 | AT3-LP4 | ATRAC3 LP4 · 66.15 kb/s |
| 304 | AT3-105 | ATRAC3 105 · 104.7375 kb/s |
| 384 | AT3-LP2 | ATRAC3 LP2 · 132.3 kb/s |

1. [Read the packet size](playback-review.md#audio_atrac) from OMA or
   RIFF. Only complete ATRAC3 packets qualify. A short final packet fails
   validation. ATRAC3plus keeps its own badge even at the same byte count.
2. [Open the selected song](003-now-playing.md#track_info_load) and
   [calculate its rate](song-information.md#read_properties). Try
   192 × 8 × 44,100 ÷ 1,024 = 66,150 bits per second. A cover and tags
   add no sound, so their file sizes never enter the calculation.
3. [Format the number](song-information.md#prepare_info) with the dictionary's
   decimal separator. Spanish shows 66,15 kb/s. The rate is the encoded
   payload per second, which can differ slightly from a rounded RIFF field.
4. [Choose the normal or highlighted picture](003-now-playing.md#song_badges)
   in the [theme](../src/themes/classic/README.md#change-the-start-key-and-atrac3-badges).
   All three still use Sony's decoder through at3.prx.

### Badge checks

- **Package and emulator.** Compared the six packed badge rectangles with
  their own original PNGs in all four themes, in both builds. Checked the
  START key and arrow crops too. PPSSPP showed the three badges in Browse
  and Now Playing, decimal points in English and decimal commas in Spanish.
  The ATRAC playback check passed, including a damaged tail and MP3 recovery.
  For the other screens, previously matched frame captures supplied the
  unchanged pixels around the new key. The library checks passed. Wider
  tab, folder and remapping runs stopped during debugger reads, so the
  complete set of screen references still needs a clean run.
- **PSP-3000.** On Classic the START key appeared in both footers. Browse
  identified LP4 in OMA and RIFF, LP2 in RIFF and the 304-byte OMA test
  tone. Song information showed 104.7375 kb/s. After screenshots the first
  muted run opened 123 but produced zero frames. PSPLink then stopped
  responding. The cause remains unknown. Retried after restarting PSPLink
  with no screenshot transfers. The PSP accepted 883,712 stereo pairs
  each on 123 and 124, then 134,144 on the temporary tone, all at
  44,100 Hz. The 20 sampled blocks per song matched the earlier run
  byte for byte. The tone was read back, verified and removed.
- **Listener.** The badges looked good. HEART BEAT still sounded poor in
  LP4. The change identifies the recording and leaves the decoder alone.
  The installed standalone copy was not updated or tested on the PSP.

## LP4 in Format Battery

Play BABY on row 122 and let it advance to HEART BEAT on 123. The
badge says AT3-LP4 on both. LP4 is a lower bitrate
of ATRAC3. It uses joint stereo, which lets the encoder share information
between the two ears. The PSP still delivers separate left and right samples.

Try the calculation for BABY. The OMA header ends at byte 96.
[The reader](../src/audio/audio_format.c#L172) finds 24 groups of eight
bytes per packet. One 192-byte packet gives 1,024 stereo pairs, so the
rate is 192 × 8 × 44,100 / 1,024 = 66,150 bits/s. HEART BEAT's RIFF
header stores the same packet length and rounds the average down to
8,268 whole bytes/s. That explains the 66,144 bits/s in the
[table](decoder-compatibility.md#format-battery-by-track).
Removing just one byte from the OMA leaves an incomplete packet.
The reader rejects that file before reserving Sony's decoder.

For a ten-second start, [open_atrac](../src/audio/pcm_reader.c#L360)
divides 441,000 pairs by 1,024 and discards the remainder.
It advances 430 × 192 = 82,560 bytes from the first packet.
There are 433 packets left out of 863. The existing
[at3.prx decoder](../src/modules/codecs/at3.c#L74) delivers 443,392
pairs, about 10.054 seconds. The test calls the ordinary decoder with
that starting position. A physical sleep and wake was outside this test.

The [generator](format-battery.md#encode) uses the same atracdenc revision
as below with `-e atrac3_lp4`. Both regenerated clips matched byte for byte.
The [format check](format-battery.md#inspect) rejected ordinary 132.3 kb/s
ATRAC3 passed off as LP4 in both wrappers.

| Muted check | PPSSPP | PSP-3000 through PSPLink |
| --- | --- | --- |
| Each full song at 44.1 kHz | 883,712 pairs | 883,712 pairs |
| Each ten-second start | 443,392 pairs | 443,392 pairs |
| Left 440 Hz and right 880 Hz tones in each wrapper | 439 and 880 Hz measured | 439 and 880 Hz measured |
| Largest full-song level difference from the encoder WAV, either ear | 0.058 dB | 0.056 dB |
| Clipped samples or gaps longer than one block between submissions | None observed | None observed |
| OMA missing its final byte | Cannot play | Cannot play |

The private test measured each channel before muting the speakers.
For each file it divided the sum of squared samples by the pair count
and took the square root to compare average levels. Both full clips
matched the desktop LP4 decode within 0.01 dB. The second passage was
about 6 dB louder in the WAV too. A separate PSP run showed 44.1k and
AT3 on both rows and a 00:20 duration in HEART BEAT's song information.
The two tone files, two resume copies and damaged file were removed
after checking their contents. No change to the installed player was needed.

The listener reported that HEART BEAT on row 123 sounded low quality.
Playback passed the timing and level checks, but the recording lost
treble. To check the file separately from the PSP, we decoded the PC
copies with FFmpeg and compared the same passage to the encoder WAV.

| Change in energy from 12 to 16 kHz | BABY | HEART BEAT |
| --- | ---: | ---: |
| ATRAC3 LP4 at 66.15 kb/s | −0.8 dB | −5.8 dB |
| ATRAC3 at 132.3 kb/s | +0.1 dB | −0.1 dB |

Each pair of encodes came from the same local MP3 excerpt converted to
WAV with 3 dB of headroom. Align by the largest absolute correlation
(1,162 samples of delay), then omit 10,000 pairs at each end. Split the
remaining samples into 4,096-pair Hann windows with 50% overlap.
Sum the squared FFT magnitudes from 12 kHz up to 16 kHz across windows
and channels. Ten times the base-ten logarithm of the encoded-to-WAV
energy ratio gives the numbers above. This measures the upper treble
in these particular files. It cannot measure subjective quality or
rule out other audible differences in the device's output.

## HEART BEAT comparison

Start row 123. After 20 seconds the same passage starts again on 124.
Both files use the same RIFF .at3 wrapper and the same hardware decoder.
The two intermediate WAVs matched byte for byte. Only the encoder preset
changed. LP4 uses 192 bytes per packet and the other version uses 384.
Swapping the test labels made the generator reject both files.

We sampled the decoder output before muting the PSP. A short, private
test saved 20 blocks per clip in RAM and wrote them to the PC after
playback. Use packets 21, 64 and every 43rd packet thereafter up to
838, counting from zero. Each block contains 1,024 stereo pairs. Apply
a Hann window to each block and compare the energy from 12 to 16 kHz
with the same moments of the source WAV, accounting for the 1,162-pair
delay. Sampling these moments gives different numbers from measuring
the whole recording in the previous section.

| Output compared to the same WAV blocks | Row 123 LP4 | Row 124 at 132.3 kb/s |
| --- | ---: | ---: |
| Desktop FFmpeg | −6.66 dB | +0.15 dB |
| PPSSPP | −7.02 dB | +0.04 dB |
| PSP-3000 through PSPLink | −6.66 dB | +0.15 dB |

The PPSSPP LP4 result differed from the desktop by 0.37 dB. The physical
PSP matched the desktop treble measurements within 0.01 dB. Both PSP
channels had opposite polarity to FFmpeg in these samples. Flipping both
signs for comparison left less than one 16-bit step of RMS error on
each clip. No signs or levels are changed in the player.

PPSSPP and the PSP each submitted 883,712 pairs per song with no late
blocks or clipped samples. On the PSP the overall level rose by about
0.05 dB between versions. The measured 6.81 dB increase in the sampled
treble band comes from the files. Browse showed both rows together
with 44.1k and AT3. This check used PSPLink. The standalone build was
not separately exercised with the pair.

The listener heard a large difference between rows 123 and 124 on the
PSP. Their first report described 123 as low quality. The comparison
confirms an audible difference in this passage. It does not establish
which specific sound or frequency range the listener noticed.

## Reproduce the comparison

Use [atracdenc at cb17070](https://github.com/dcherednik/atracdenc/tree/cb170709f836cb43dc0312455188c791159d81dc)
on the computer. Its output extension selects the container. The player
needs only the resulting files and the normal release folder.

```sh
atracdenc -e atrac3 -i input.wav -o example.oma
atracdenc -e atrac3plus -i input.wav -o example.at3
ATRACDENC=/path/to/atracdenc bash scripts/ppsspp-test.sh --atrac
```

The automated test generates a 440 Hz tone, compares the compressed
payloads of both containers, checks for two alternating output addresses
and counts waveform cycles in live sound. A final file missing one byte
must fail without advancing. A manual selection then plays MP3.
The private listening album uses two local WAVs, one pair in each wrapper.
No recordings from the listener's card are included in the project.

**Scope** — Unprotected 44.1 kHz stereo. File extensions are candidates.
Sony OMA with an EA3 sound header can use .oma or .aa3. RIFF uses .at3.
[ATRAC1 in .aea](minidisc.md) uses a separate CPU module. Other bitrates, tagged
Sony library exports and real game files need separate listening tests.

## What the tests found

**PPSSPP** — Both generations played in both wrappers. The 440 Hz
tone produced about ten cycles in 1,024 pairs and twenty in 2,048.
The bad tail produced no sound. The MP3 recovery check passed.

**PSP-3000 listening test** — On the first build, the listener heard
rows 1 and 3. Rows 2 and 4 both said Cannot play.

**Separate silent check on the PSP** — On both plus files the first
successful call consumed 2,048 bytes and wrote zero. The second consumed
2,048 and wrote 8,192. The old reader rejected the first result.
The fix allows that first blank result only for plus. Try tracing the
zero from [atrac_decode](#atrac_decode) to [pcm_read](playback-review.md#pcm_read).
The latter has another packet available and reads it immediately. Zero
never reaches the queue as a false end. A second blank result fails.

**PSP-3000 retest** — The listener confirmed playback worked after the
warm-up fix. The retest covered the two AT3+ rows and returning to AT3.
The module list showed the player unloaded afterwards.

**Header checks on the PC** — Eleven cases covered payload position,
lowercase ea3 credits, an odd-sized padded RIFF section, truncation,
encrypted input, invalid codec and identifier, oversized fields and a
zero packet length. These were separate from the PSP listening check.

## Functions in at3.c

### [`atrac_decode`](../src/modules/codecs/at3.c#L74)

Follow the address of the first row. After submission the next call writes into row one, leaving row zero alone until the speaker channel takes the next block. On the PSP the first plus packet produces zero bytes, so bank zero stays free for the next packet. A partial write fails.

<details>
<summary>Read the full function</summary>

```c
static int atrac_decode(int16_t **samples) {
    void *previous; /* Keep the player's address base while using our own. */
    __asm__ volatile("move %0, $gp\n\tla $gp, _gp" : "=r"(previous) : : "memory");
    int consumed = 0, written = 0; /* Firmware reports both lengths in bytes. */
    int result = -1; /* Missing or partial output must stop this song. */
    /* Accept only a successful call that used the whole input packet.
     * Losing part of a packet would put the next read out of step. */
    if (sceAtracLowLevelDecode(id, packet, &consumed, output[bank], &written) >= 0 &&
        consumed == bytes) {
        /* LP2 writes 4,096 bytes. Plus writes 8,192. Both give the worker
         * a complete block even when every sample happens to be silent. */
        if (written == pairs * 4) {
            *samples = output[bank];
            bank ^= 1; /* The next write must leave this row alone. */
            result = pairs;
        } else if (first && pairs == 2048 && written == 0) {
            /* The PSP-3000 consumes the first plus packet to get ready.
             * It produced no samples. Reuse this free row for packet two. */
            result = 0;
        }
    }
    first = 0; /* A second empty result is an error, even during startup. */
    __asm__ volatile("move $gp, %0" : : "r"(previous) : "memory");
    /* The worker distinguishes a failed decode from a normal file end. */
    return result;
}
```

</details>

### [`module_start`](../src/modules/codecs/at3.c#L112)

Try a 384-byte recording. The request for 1,024 pairs selects ATRAC3. A failed configuration returns the reservation here because only successful starts get a stop call.

<details>
<summary>Read the full function</summary>

```c
int module_start(SceSize args, void *argp) {
    AtracLink *link = argp;
    /* Reject stale interfaces before reading the pointer to the reply. */
    if (!link || args != sizeof(*link) || link->version != CODEC_VERSION ||
        !link->decoder || !link->bytes || link->bytes > sizeof(packet) ||
        (link->pairs != 1024 && link->pairs != 2048)) return 1;
    first = 1; /* A fresh decoder can need one packet to begin. */
    bytes = link->bytes;
    pairs = link->pairs;
    id = sceAtracGetAtracID(pairs == 2048 ? PSP_CODEC_AT3PLUS : PSP_CODEC_AT3);
    /* No reservation means there is nothing to return on this path. */
    if (id < 0) return 1;
    int settings[3] = {2, 2, bytes}; /* Stereo input and stereo speakers. */
    /* A failed start receives no stop call. Release the slot here. */
    if (sceAtracLowLevelInitDecoder(id, settings) < 0) {
        sceAtracReleaseAtracID(id);
        return 1;
    }
    *link->decoder = (AtracDecoder){packet, atrac_decode};
    /* Both addresses stay valid until the worker requests a stop. */
    return 0;
}
```

</details>

### [`module_stop`](../src/modules/codecs/at3.c#L145)

The channel has already drained. Sony takes back the decoder slot before the worker unloads the module. A failed release leaves its ID available for a retry.

<details>
<summary>Read the full function</summary>

```c
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* Convert Sony's negative error to the module's keep-loaded result. */
    return sceAtracReleaseAtracID(id) < 0;
}
```

</details>
