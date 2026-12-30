# HE-AAC identified inside the music

Play Biri-Biri on row 111 of Format Battery. Browse should show HE-AAC2,
48k and the CPU chip. The ADTS header says 24 kHz and one channel.
The treble and stereo instructions inside the first packet explain both
differences. Row 112, PLAYERS, has treble instructions but no stereo
instructions. Its MONO badge stays visible.

## How the player decides

A **core** is the lower-rate recording inside a high-efficiency AAC
file. **SBR** describes how to rebuild higher frequencies. **Parametric
stereo** tells the decoder how to produce distinct left and right sound
from a single channel. Explicit HE lists the extensions up front.
Implicit HE leaves the evidence in the music packets.

```mermaid
flowchart TD
    A[Read ADTS header or M4A description] --> B{Low-rate LC core only?}
    B -->|No| C[Use the ordinary profile checks]
    B -->|Yes| D[Read 32 bytes from packet one]
    D --> E{Recognized silent section and SBR?}
    E -->|No| F[Unsupported layout]
    E -->|Stereo core| G[HE v1 on PSP hardware]
    E -->|One core channel| H{Verified opening grid}
    H -->|No stereo extension| G
    H -->|Parametric stereo| I[HE v2 through FDK]
    H -->|Unrecognized| F
    G --> J[2048 pairs per packet]
    I --> J
```

Start at [audio_probe](playback-review.md#audio_probe) for .aac or
[m4a_header](aac-playback.md#m4a_header) for .m4a and audio .mp4. Both
readers lend the first compressed packet to [aac_implicit](#aac_implicit).
A short card read can be retried. An unsupported opening leaves the
speaker free. For an accepted recording, [open_aac](playback-review.md#open_aac)
starts at the beginning or skips one 2,048-pair packet at a time.
At 48 kHz the packet containing second 10 follows 234 complete packets.

## Limits

This is an intentionally narrow reader for the silent initial frames
produced by FDK on the test recordings. It recognizes single zero-book
sections, a shared window for stereo, and SBR with its header present.
For a mono core it checks two measured frequency layouts and the corresponding
noise and stereo fields. The grid values are examples from those encodes,
not universal AAC constants. A different first window, a populated first
packet, delayed SBR, CRC-protected SBR, another mono grid or another stereo
header can still be unsupported. The ordinary explicit HE path stays
available. The probe never loads a codec while browsing or searches the
whole file. An unknown low-rate song is never promoted solely by its clock.

## Verification

- A local reader check opened all six files, rejected a 31-byte prefix
  and a cleared SBR marker, and caught changes of the ADTS clock.
- In PPSSPP, `bash scripts/ppsspp-test.sh --he-aac` checks the original
  six explicit HE tones plus implicit stereo in audio MP4. Count low
  and high cycles separately and require identical ears for rows 5–6.
  Row 8 is genuine 22.05 kHz LC. Selecting it must produce no audio.
  Row 9 then plays MP3. The mono LC ADTS regression also passed.
- The regular playback path with a muted measurement wrapper opened
  each new music file once in PPSSPP and then on the PSP-3000. The PSP
  readback matched every file. All six advanced with zero late blocks.
  The longest measured wait between submissions was 23.909 ms on row 111,
  below the 42.67 ms available for 2,048 pairs at 48 kHz. The measurements
  include the work of reading and decoding the next packet, excluding the
  previous blocking speaker call.

| Rows | Decoder | PPSSPP pairs per song | PSP pairs per song |
| --- | --- | ---: | ---: |
| 108, 112 | PSP AAC at 44.1 kHz | 888,832 | 884,736 |
| 109, 113 | PSP AAC at 48 kHz | 966,656 | 962,560 |
| 110 | FDK at 44.1 kHz | 890,880 | 890,880 |
| 111 | FDK at 48 kHz | 968,704 | 968,704 |

The hardware path returned two fewer 2,048-pair blocks on the PSP for
each v1 song. Total energy per ear was within 0.001 dB of the desktop
FFmpeg decode. For v2 the PSP and emulator measurements agreed and were
within 0.001 dB of desktop FDK. FFmpeg's own v2 decoder produced about
0.51–0.61 dB more energy. No playback gain adjustment was applied.
Rows 112 and 113 had no unequal left/right pairs. Every stereo row had
different output in the two ears. These checks establish timing and
levels for the clips. They cannot establish sample alignment or gapless
playback.

A separate PSPLink run showed HE-AAC1 on 108, 109, 112 and 113 and the
CPU chip with HE-AAC2 on 110 and 111. Only 112 and 113 showed MONO.
Song information reported ADTS on Biri-Biri. Pressing × on the temporary
22.05 kHz LC control left the player on Ready with Unsupported visible.
The temporary tone was verified and removed. The six new music files
remain in the private Format Battery and manifest.

The development and standalone packages passed theme, translation and
module checks. Both reuse existing badges, labels, private stacks and the
decoder initialization guard. Physical installation, POWER, sleep and
resume remain untested for these six recordings. The installed v0.3 was
left unchanged.

The listener confirmed good sound on the regular PSPLink player with the
volume meter and physical controls.

## Function review

### [`opening_bits`](../src/audio/m4a.c#L351)

On the mono clips the first fill element begins at bit 38. Two bits come from byte 4 and the third from byte 5. Together 110 gives 6. Starting at the next whole byte would skip the beginning of this field.

<details>
<summary>Read the full function</summary>

```c
static unsigned int opening_bits(const unsigned char *data, unsigned int at, unsigned int count) {
    unsigned int value = 0; /* The earliest bit becomes the most significant. */
    /* Move one place right in the packet each time. Stop as soon as
     * the requested field is complete, leaving its neighbours alone. */
    for (unsigned int i = 0; i < count; ++i) {
        unsigned int bit = at + i;
        value = (value << 1) | ((data[bit / 8] >> (7 - bit % 8)) & 1);
    }
    /* A zero field is legitimate. The caller checks its meaning. */
    return value;
}
```

</details>

### [`aac_implicit`](../src/audio/m4a.c#L387)

Follow Biri-Biri. The first mono section has five silent bands. Its fill contains 13 bytes of treble information, or 104 bits. At bit 78 of those 104 bits the extension says 1 0010 10 1. There is room for the five announcement bits and 16 extension bits. Changing the extension length to exceed the field prevents the stereo route from opening.

<details>
<summary>Read the full function</summary>

```c
AudioFormat aac_implicit(FILE *file, unsigned int bytes, unsigned int rate, unsigned int mono) {
    unsigned char data[32]; /* At most 256 bits, local to this worker. */
    /* Do not borrow bytes from packet two to complete packet one. */
    if (bytes < sizeof(data) || bytes > AAC_PACKET_BYTES ||
        (rate != 44100 && rate != 48000)) return AUDIO_UNSUPPORTED;
    /* A failed card read is temporary. Let the file worker try later. */
    if (fread(data, 1, sizeof(data), file) != sizeof(data)) return AUDIO_UNKNOWN;
    unsigned int window = mono ? 15 : 8; /* Skip the element tag and any first gain. */
    unsigned int bands = opening_bits(data, window + 4, 6);
    /* Require a single channel or a pair with shared settings and no
     * stereo mask. A short window or prediction changes every later offset. */
    if (opening_bits(data, 0, 3) != (mono ? 0u : 1u) ||
        (!mono && (!opening_bits(data, 7, 1) || opening_bits(data, 19, 2))) ||
        opening_bits(data, window, 1) || opening_bits(data, window + 1, 2) == 2 ||
        !bands || bands >= 31 || opening_bits(data, window + 10, 1)) return AUDIO_UNSUPPORTED;
    /* Each ear must use a single section of silence. In twelve bits
     * expect book 0000, the five-bit band count and three unused tools.
     * Five bands therefore read as 5 << 3, or 40. */
    unsigned int silent = bands << 3;
    /* Any different section could contain sound of variable length.
     * In that case the following fill position is no longer known. */
    if (opening_bits(data, mono ? 26 : 29, 12) != silent ||
        (!mono && opening_bits(data, 49, 12) != silent)) return AUDIO_UNSUPPORTED;
    unsigned int fill = mono ? 38 : 61;
    /* Type 6 means fill. Other element types can contain unrelated data. */
    if (opening_bits(data, fill, 3) != 6) return AUDIO_UNSUPPORTED;
    unsigned int length = opening_bits(data, fill + 3, 4);
    unsigned int start = fill + 7; /* First bit after the ordinary size. */
    /* Size 15 adds an extra byte. Its value counts bytes beyond 14. */
    if (length == 15) {
        length = 14 + opening_bits(data, start, 8);
        start += 8;
    }
    /* 1101 means spectral band replication (SBR), which restores treble.
     * The next 1 promises its settings. Leave room for the packet end. */
    if (length < 5 || start + 8 * length + 3 > bytes * 8 ||
        opening_bits(data, start, 5) != 27) return AUDIO_UNSUPPORTED;
    /* Two core channels already carry stereo, so no reconstruction is needed. */
    if (!mono) return AUDIO_HE1;

    /* Limit mono to the two tested frequency grids. The opening SBR
     * header gives start/stop bands 11/10 or 13/11. Both use one fixed
     * envelope. Other grids move the extension flag to another bit.
     * Compare the first 32 bits in two parts, including the grid flags. */
    unsigned int grid = rate == 44100 ? 0xdee8 : 0xdf6c;
    /* Stop before reading the noise or stereo fields at an incorrect offset. */
    if (opening_bits(data, start, 16) != grid ||
        opening_bits(data, start + 16, 16) != 0x1381) return AUDIO_UNSUPPORTED;
    /* In these silent grids the envelope differences are zero. The
     * next nonzero field is either the initial noise level (mono)
     * or the stereo extension after a zero noise floor (v2). */
    unsigned int noise = rate == 44100 ? 73 : 71;
    unsigned int extension = rate == 44100 ? 81 : 78;
    /* Require the complete silent envelope before inspecting its tail. */
    if (length * 8 <= extension || opening_bits(data, start + 32, 24) ||
        opening_bits(data, start + 56, noise - 56)) return AUDIO_UNSUPPORTED;
    /* A noise level of 14 followed only by zeros has no stereo extension.
     * Exclude extra bytes that might describe an untested tool. */
    if (length == (extension + 8) / 8 &&
        opening_bits(data, start + noise, 5) == 14 &&
        !opening_bits(data, start + noise + 5, length * 8 - noise - 5)) return AUDIO_HE1;
    /* 1 0010 10 1 announces two extension bytes, ID 2 (parametric
     * stereo) and a present stereo header. Check all 21 bits fit before
     * accepting the marker. An unknown tail could otherwise lose an ear. */
    if (length == (extension + 21 + 7) / 8 &&
        !opening_bits(data, start + noise, extension - noise) &&
        opening_bits(data, start + extension, 8) == 0x95) return AUDIO_HE2;
    /* Silence alone cannot distinguish mono from reconstructed stereo. */
    return AUDIO_UNSUPPORTED;
}
```

</details>
