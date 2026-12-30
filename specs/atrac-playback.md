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
