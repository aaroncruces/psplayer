# AAC in the regular player

## Mono HE-AAC v1

Open Format Battery and select 49 Yoruwahonoka. Browse and Now Playing
should show MONO, 44.1k and HE-AAC1. Row 51 uses the same passage with a
different description. Rows 50 and 52 repeat this experiment at 48 kHz.
All four go through the PSP's native AAC module. No extra decoder or
texture is loaded. Existing translated labels and the normal and selected
drawings from the current theme supply the badges.

| Row | Song | Container | Declared audio settings in hex | Rate and target |
| --- | --- | --- | --- | --- |
| 49 | Yoruwahonoka | M4A | 2b 8a 08 00 | 44.1 kHz, 40 kbps |
| 50 | Taikutsuwo Saienshinaide | MP4 | 13 08 56 e5 98 | 48 kHz, 48 kbps |
| 51 | Yoruwahonoka | MP4 | 13 88 56 e5 a0 | 44.1 kHz, 40 kbps |
| 52 | Taikutsuwo Saienshinaide | M4A | 2b 09 88 00 | 48 kHz, 48 kbps |

Follow row 49 through these complete functions.

1. [aac_profile](#aac_profile) reads the type and the channel count separately.
   Type 5 says to reconstruct treble. One channel is valid for this type.
   For row 51 the same instructions come after the core settings. A bare
   half-rate recording still has too little information. A cut-off stereo
   marker also fails, before it can be mistaken for mono.
2. [open_aac](playback-review.md#open_aac) sends one core channel to the
   module in version 3 of AacLink. The executable and aac.prx must be updated
   together. Two channels still use precisely the same packet positions.
3. [module_start](#module_start) shifts 1 left by 6 bits to write 0x40
   into the header. A stereo v1 recording gets 0x80. Both produce 2,048
   pairs per packet after warm-up. The existing two 8 KiB output rows suffice.

```mermaid
flowchart LR
    A[Read one channel and the treble extension] --> B[Keep HE1 and MONO]
    B --> C[Send rate and core channels to aac.prx]
    C --> D[Write 0x40 for one channel]
    D --> E[PSP Media Engine]
    E --> F[2048 pairs with equal left and right samples]
```

**PPSSPP** passed the six HE combinations, the undeclared half-rate
rejection, MP3 recovery and the two AAC-LC mono controls. All four new
music files played through. A separate silent check compared a 2,048-pair
block after warm-up. A 440 Hz tone and a 13.2 kHz tone test different
features. The upper tone is above the limit of either half-rate core.
If the decoder only duplicated the low frequencies it would fail this test.

| Platform | Rate | 440 Hz amplitude | Strongest treble amplitude | Left and right |
| --- | --- | ---: | ---: | --- |
| PPSSPP | 44.1 kHz | 5,237 | 2,017 | Equal |
| PPSSPP | 48 kHz | 5,206 | 1,000 | Equal |
| PSP-3000 | 44.1 kHz | 5,220 | 2,022 | Equal |
| PSP-3000 | 48 kHz | 5,182 | 661 | Equal |

Amplitudes use signed 16-bit sample units. The treble search covered
540 through 649 cycles per block to allow the reconstructed tone to move.
The PSP and emulator differ during decoder warm-up. These measurements
show that both recovered treble. They do not establish identical waveforms.
The [native v2 result](he-aac.md) led to a [separate stereo module](he-aac-stereo.md).

**PSPLink music check** — All four files matched their local copies byte
for byte. One press started 49. The player continued through 52 on its own
and then cleared the queue. The silent test measured 884,736 accepted pairs
per 44.1 kHz file and 962,560 per 48 kHz file. Both totals include packet
padding. See the [fixture recipe](format-battery.md#desktop-functions).
The listener approved the sound and transitions of all four samples on the PSP-3000. Standalone physical playback remains untested.

## HE-AAC music

In Format Battery, play row 52 then 53. The MONO label disappears
and the chip appears beside HE-AAC2. The [v2 decoder](he-aac-stereo.md)
reconstructs stereo on the CPU. The table below records the original
**native decoder** comparison in Kaizin Formats → HE AAC Music.
The [PSP-3000 measurements](he-aac.md) explain the change.

| Track | Full rate | Profile | PSP output |
| --- | --- | --- | --- |
| Bouto | 44.1 kHz | v1 | Stereo |
| Yoku | 44.1 kHz | v2 | Mono |
| Gunjo Sanka | 48 kHz | v1 | Stereo |
| Ao No Waltz | 48 kHz | v2 | Mono |

The four 30-second M4A files were encoded locally from the private WAV
album. Only compressed packets are on this playback path. The earlier
WAV replays let the listener compare the outputs of different decoders.

```mermaid
flowchart TD
    A[Read the AAC configuration] --> B{Declared recording type}
    B -->|LC at full rate| C[1024 pairs per packet]
    B -->|Explicit HE| D[Check half rate core and full rate extension]
    B -->|Bare half rate LC| E{Check first silent packet}
    E -->|SBR| F
    E -->|SBR and stereo extension| G
    E -->|Unrecognized| U[Unsupported]
    D -->|Mono or stereo without stereo instructions| F[HE-AAC1]
    D -->|Mono core plus stereo instructions| G[HE-AAC2 and CPU]
    F --> H[Prefix each packet with seven header bytes]
    G --> K[FDK produces 2048 stereo pairs]
    K --> J
    H --> I[Media Engine produces 2048 pairs]
    I --> J[Submit one bank and fill the other]
    C --> J
```

At 44,100 pairs per second, a ten-second bookmark covers 441,000
pairs. Skip 215 complete HE packets, each carrying 2,048 pairs.
The next packet begins at pair 440,320, about 15 milliseconds before
the requested position. Using the LC count of 430 packets would
land near twenty seconds. The player seeks to packet boundaries
and leaves encoder padding intact.

**Automated checks.** FFprobe identified both stereo source profiles.
For each song, the host reader matched every compressed byte from
the beginning, the ten-second bookmark and the final packet. PPSSPP
resumed Bouto at ten seconds, submitted 434, 650, 706 and 707 full
blocks and released the channel four times. The first file has 649
packets, so 649 minus 215 explains its shorter run.
See the [repeatable checks](003-playback-tests.md#he-aac).

**Listening check.** The listener tried the music in the regular
PSPLink player on the PSP-3000 and reported that it sounded awesome.
This is an overall listening verdict. The earlier signal comparison
establishes the firmware decoder’s v2 limitation. A separate launch of the installed
package from Game remains unverified.

## AAC-LC music

The AAC-LC badge identifies the original low-complexity profile.
Look for it on M4A, music-only MP4 and standalone ADTS songs.
[MONO](007-formats.md#mono-badges) appears beside a one-channel song.
HE-AAC1 and HE-AAC2 keep their own artwork.

Go to **Kaizin Formats → AAC M4A** and choose a song with ×. The first
test track is Kaizin at 44.1 kHz. The second is Kaikai Kitan at 48 kHz.
Press R twice to see the credits, duration and folder cover. The chip warning
stays off because the PSP's Media Engine decodes the sound. Only the PC
uses FFmpeg to turn the existing private WAV comparison into AAC-LC.

## From the card to the speaker

M4A describes how the file is organized. The music inside can be AAC or
something else, such as Apple Lossless. Browse reads the description
before drawing the AAC badge. A file we cannot play stays selectable with
no AAC badge. If the listener chooses it, Cannot play leaves the row in
place. A missing decoder should give the same result for a supported file.

```mermaid
flowchart TD
    File[Browse sees M4A or MP4] --> Check[Check one sound track and its table bounds]
    Check --> Valid{Supported AAC at 44.1 or 48 kHz?}
    Valid -->|Yes| Row[Rate and AAC badges]
    Valid -->|No| Unknown[Filename without an AAC badge]
    Row --> Press[Press Cross]
    Press --> FileWork[File worker reads credits and folder cover]
    Press --> Positions[Audio worker opens two file cursors]
    Positions --> Index[Read next four-byte size]
    Index --> Packet[Fill one packet in aac.prx]
    Packet --> ME[PSP Media Engine]
    ME --> Sound[Send bank A or B to speakers]
    Sound -->|Next packet| Index
    Sound -->|End or Stop| Drain[Drain channel then release decoder]
```

A long song has several chunks of audio. Kaizin has two and Kaikai Kitan
has six in our test files. The worker only needs the next chunk boundary
and the next packet size. One file handle follows the sizes. A second
reads sequentially from the music. Both refer to the same file. Neither
holds a second copy of the song.

Try this example with [m4a_position](#m4a_position). The first packet
begins at byte 44 and the first two sizes are 311 and 420. To start at
the third packet, read eight bytes from the size table and seek to byte
775 in the audio. If the first chunk ends at byte 700, the second packet
would cross its end. The reader rejects it before calling the hardware.

The [loader](playback-review.md#open_aac) reserves Sony's audio library
only after the file checks succeed. The [read loop](playback-review.md#read_aac)
can consume a few packets before the first audible output. The module
owns a 1,600-byte aligned input and a 65-word firmware context. Each
of its two 8 KiB output banks can fit a full HE block. Even LC has
this headroom in case a file declares the wrong profile. The worker
passes each row straight to the speaker and drains it before unloading
the module. The extra 16 KiB of rows live only while AAC is loaded.
The figures exclude firmware workspace and C file buffers.

The [SDK](https://pspdev.github.io/pspsdk/pspaudiocodec_8h_source.html)
calls this codec PSP_CODEC_AAC. The [PPSSPP 1.20.4 implementation](https://github.com/hrydgard/ppsspp/blob/v1.20.4/Core/HLE/sceAudiocodec.cpp#L237-L248)
returns a sample count where the [firmware description](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceAudiocodec.cpp#L101-L106)
uses bytes. A complete LC frame is 1,024 pairs or 4,096 bytes. HE doubles both counts.

## Mono AAC

Open **Kaizin Formats → AAC Mono** and press × on Heikousen. The
same sound should reach both ears. Each excerpt lasts about 30 seconds.
The middle transition changes both the file layout and the rate.

| Row | Song | File | Expected rate |
| --- | --- | --- | --- |
| 1 | Heikousen | M4A | 44.1 kHz |
| 2 | Shinkai | M4A | 48 kHz |
| 3 | Yuseiboushi | ADTS .aac | 44.1 kHz |
| 4 | Kotonoha | ADTS .aac | 48 kHz |

The PC made these mono excerpts from the local stereo WAV files.
On the PSP, Browse and playback both check the channel count. The
[M4A reader](#aac_rate) checks once in the song description. The
[ADTS reader](playback-review.md#adts_rate) checks every packet.
Both allow one or two channels. A zero asks for a separate channel map
that we do not read. Surround sound would need a mixing policy.

The player passes the same compressed packet to the existing Media
Engine decoder in either case. One packet still lasts 1,024 samples
per channel. At 48 kHz, five seconds advance by 234 complete packets,
with 384 samples left before the exact five-second mark. The existing
bookmark starts at that preceding packet. Mono needs no extra speaker
buffer, extra module or sample copying loop in the player.

The [emulator checks](003-playback-tests.md#aac-in-browse) compared
both ears. A separate host check matched the compressed bytes from
the start, packet 215 and the last packet of each song to the file
positions reported by ffprobe. The readers rejected 20 altered headers,
including unsupported channel selections and profiles.

**PSP-3000 listening check.** The listener confirmed good sound in
PSPLink and noticed a similar change in character to the earlier mono
WAV. The standalone package passed in PPSSPP. A separate Game menu
launch on hardware remains untested for these four files.

### What 16-bit output means

The test files contain AAC-LC at a target of 96 kilobits per second.
This describes the compressed data rate. After decoding, the player
stores [signed 16-bit samples](../src/audio/pcm_reader.c#L43) and
[submits the same buffer](../src/audio/audio_output.c#L69) to the PSP.
Each LC block uses 1,024 instants × 2 ears × 2 bytes = 4,096 bytes.
The file's bitrate cannot tell us how many bits each output sample uses.

In a separate PPSSPP run, all four songs advanced to the end. Four
banks per song gave 16,384 matching left and right pairs. Every bank
used 247 to 255 distinct values in its low byte. If the player simply
shifted eight-bit sound into the top half of each sample, that low
byte would always be zero.

The mono clips remove the original stereo separation. A separate
floating-point decode on the PC also found a few peaks above full
scale in all four excerpts. For Shinkai, 584 of the middle 1,344,000
samples exceeded the nominal range. Those peaks could clip during
conversion to integer output. This does not establish that the PSP
clipped or identify the audible cause. For a cleaner listening comparison,
use the same passage with matched levels and room below full scale.

## Music-only MP4

Open **Kaizin Formats → AAC MP4** and play the first row. Each pair
uses the same 30 seconds of music, first in stereo and then in mono.
The first pair is Yoruwahonoka at 44.1 kHz. The second is Aisai at
48 kHz. The title stays the same within each pair because both copies
carry the same song credits. The Browse filenames identify each mix.

| Row | Source channels | Rate | PC measurement after decoding, RMS in dBFS |
| --- | --- | --- | ---: |
| 1 · Yoruwahonoka | Stereo | 44.1 kHz | −16.58 |
| 2 · Yoruwahonoka | Mono | 44.1 kHz | −16.59 |
| 3 · Aisai | Stereo | 48 kHz | −16.90 |
| 4 · Aisai | Mono | 48 kHz | −16.90 |

RMS measures average signal level. Zero dBFS is the full-scale
reference. We matched the levels within each pair before encoding the
local WAV excerpts. The largest decoded peak on the PC reached about
70% of full scale. Player gain stays at 100%.

[audio_format](playback-review.md#audio_format) sends both extensions
to [m4a_header](#m4a_header). The filename can appear before the card
has supplied its contents. An unsupported MP4 stays in the list without
AAC or rate badges. Selecting it reports Cannot play. The audio worker
performs the same check even if the listener pressed × before the badge
appeared. The existing hardware decoder, buffers and theme handle both
extensions. Only single-track music is supported.

For a bookmark at 00:10 in row 1, the player advances by 430 complete
packets. In PPSSPP the first song then supplied 863 of its 1,293 packets.
The next three songs supplied 1,293, 1,408 and 1,408 respectively.
The album reached Finished on Aisai with four audio channel releases.
An independent PC check compared the reader with ffprobe at the start,
ten seconds in and the final packet of each song. All 12 positions
matched. Missing tracks, two sound tracks, a missing or incorrect
handler and Apple Lossless were rejected.

**PSP-3000 listening check.** The listener confirmed all four clips
sounded good in the regular player through PSPLink. The standalone
EBOOT passed the emulator checks. These clips have yet to be tested
from the physical PSP Game menu.

## Supported M4A and MP4 files

Use unprotected, non-fragmented music-only M4A or MP4 with one track.
The supported layouts are LC mono or stereo, explicit HE v1 with a
mono or stereo core and explicit HE v2 with a mono core. A [verified
silent opening](implicit-he.md) also identifies implicit v1 and v2. The rate must be
44.1 or 48 kHz. The audio must occupy a single continuous media box
with per-packet sizes and 32-bit chunk offsets. The reader accepts
version-zero audio and timing headers below the PSP's 2 GiB signed
file-position limit. The rate and time scale must match. It reads common
title, artist and album fields and reuses the existing folder picture.
It does not interpret edit lists or promise gapless timing. Bookmarks
use the nearest preceding packet. For standalone .aac files use the ADTS path below.

## Standalone AAC with ADTS headers

Open **Kaizin Formats → AAC ADTS**. These copies contain the same music
packets as the M4A versions. FFmpeg on the PC copied the packets without
re-encoding them. An ADTS header supplies a length and rate immediately
before every packet. The player needs only one file cursor.

```mermaid
flowchart LR
    A[Skip optional ID3 tag] --> B[Read seven header bytes]
    B --> C{Same supported profile, channels and rate?}
    C -->|No| D[Cannot play]
    C -->|Yes| E[Skip checksum if present]
    E -->|LC or HE v1| F[Send payload to aac.prx]
    E -->|HE v2| V[Send payload to he2.prx]
    V --> G
    E -->|Main or MPEG-4 LTP| H[Send payload to aac_main.prx]
    F --> G[Submit the next full bank]
    H --> G
    G --> B
```

The [header check](playback-review.md#adts_rate) accepts one raw block
per frame and 44.1 or 48 kHz output. A half-rate core first needs the
[HE check](implicit-he.md). The [packet reader](playback-review.md#adts_packet)
skips an optional two-byte checksum without validating it. A header claiming
417 bytes with no checksum leaves 410 bytes of compressed music. A clean
end between packets can advance to the next song. A partial last header,
short payload or change of rate, profile or channel count is an error.
[Rows 104–107](ffmpeg-aac.md) exercise the two FAAD2 profiles. See the
[ADTS field layout](https://github.com/FFmpeg/FFmpeg/blob/master/libavcodec/adts_header.c)
for the bit positions.

The [same ID3 reader](003-now-playing.md#read_tags) used by MP3 supplies
title, artist, album and TLEN in milliseconds. Without duration metadata
the player shows elapsed time and leaves the total unknown. Browse skips
scanning the entire song. A saved time needs a sequential walk through
earlier headers and payloads before the decoder starts. Long bookmarks
can take longer to open than the equivalent indexed M4A.

**ADTS checks** — `bash scripts/ppsspp-test.sh --adts` uses a tagged
44.1 kHz stream and a 48 kHz stream without tags. Both produced the expected
pitch and matched the reference screens. A separate host comparison matched
the raw packets in the two private recordings byte for byte from the start
and after 430 packets. Single, double and checksum-bearing packets passed.
Sixteen malformed inputs were rejected. On the PSP-3000 the listener
confirmed both songs worked. Automatic advance and bookmark timing were
not independently confirmed on the device.

## Verification

Run `bash scripts/ppsspp-test.sh --aac`. The test creates two 440 Hz
tones at different rates. It checks the visible labels and JPEG, actual
output speed, two bank addresses, pitch and signal amplitude. It also
tries an Apple Lossless file and returns to MP3. The emulator logged a
channel underrun during Stop immediately before channel release. The
listening test checks the hardware separately.

PPSSPP 1.20.4 passed both rate checks, matched all three reference
screens and switched to MP3 after refusing Apple Lossless. A disposable
host check compared the remaining compressed bytes with ffprobe at three
positions in each real song, including a position in the last chunk.
All six positions matched. Truncating the boxes or changing size, offset,
codec and configuration fields rejected 18 damaged copies in total.
The clean build packaged `codecs/aac.prx` in both output folders.

**PSP-3000 listening verdict** — the listener confirmed both Kaizin at
44.1 kHz and Kaikai Kitan at 48 kHz sounded good through the regular
player. PSPLink subsequently listed PSPlayerAAC. The only decode call
in that module is Sony's sceAudiocodecDecode. This run also had the WMA
startup helper present. Standalone EBOOT startup, battery cost and CPU
utilization were not measured.

## Functions in m4a.c

### [`big_word`](../src/audio/m4a.c#L49)

For 00 00 01 20 the first nonzero byte is worth 256. Adding the last 32 gives the 288-byte length used by the caller.

<details>
<summary>Read the full function</summary>

```c
static unsigned int big_word(const unsigned char *p) {
    /* The four shifted parts occupy separate groups of eight bits. */
    return (unsigned int)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
}
```

</details>

### [`child`](../src/audio/m4a.c#L66)

A sibling with length 100 at position 20 moves us to 120. A sibling of length zero is rejected before we could visit the same position twice.

<details>
<summary>Read the full function</summary>

```c
static Box child(FILE *file, Box parent, unsigned int skip, const char *name) {
    unsigned char h[8]; /* Four size bytes followed by the name. */
    /* A missing parent cannot have a valid prefix or child. */
    if (skip > parent.end - parent.begin) return (Box){0};
    unsigned int pos = parent.begin + skip;
    /* Each pass skips one complete sibling. Stop at the parent's edge
     * or after 256 boxes so a damaged file cannot stall a folder scan. */
    for (int i = 0; i < 256 && parent.end - pos >= 8; ++i) {
        /* A truncated header gives us no safe next offset. */
        if (fseek(file, pos, SEEK_SET) || fread(h, 1, 8, file) != 8) break;
        unsigned int size = big_word(h);
        /* Check before adding. A long or extended box is unsupported. */
        if (size < 8 || size > parent.end - pos) break;
        /* Return only the matched contents. The caller owns the cursor. */
        if (!memcmp(h + 4, name, 4)) return (Box){pos + 8, pos + size};
        pos += size;
    }
    /* Missing optional fields leave the filename or folder visible. */
    return (Box){0};
}
```

</details>

### [`prefix`](../src/audio/m4a.c#L99)

A short stco can claim two chunks yet omit the second position. Check that all requested bytes are present before trusting a field.

<details>
<summary>Read the full function</summary>

```c
static int prefix(FILE *file, Box box, unsigned char *out, unsigned int size) {
    /* Stop at the first failure so a bad seek never reads another box. */
    return size <= box.end - box.begin && !fseek(file, box.begin, SEEK_SET) &&
           fread(out, 1, size, file) == size;
}
```

</details>

### [`aac_profile`](../src/audio/m4a.c#L133)

For [AAC Scalable](aac-scalable.md), try the three bytes 32 10 00 from row 72. Change the last byte to 20. That requests a separate enhancement layer and sets Unsupported before any audio is sent.

Row 65 starts with 1A 10. Type 3 needs separate reconstruction of four bands. A type 3 header with a shortened frame flag returns AUDIO_UNKNOWN before a worker starts.

Take the two bytes 22 10 from row 61. The high five bits select LTP, the next four give rate index 4 and the next four select stereo. Change the last byte to 11 and the unsupported frame flag makes this function return AUDIO_UNKNOWN before a decoder loads.

The same channel field supplies the mono flag for both LC and HE.
For LC, 12 08 in hexadecimal sets MONO and 12 10 clears it. A later
validation failure discards the tentative answer.

Read Yoku's first byte, hexadecimal EB. Its first five bits are 11101,
or 29. The next four bits cross into the next byte and give index 7
for 22,050 Hz. The extension supplies 44,100 Hz and the core has one
channel. The player restores stereo and shows HE-AAC2 with the chip. Remove the last two bytes and
the check fails before it could read beyond the description.
Ao No Waltz instead starts with an LC description followed by
explicit instructions to recover treble and stereo. It earns the
same profile with a 48k badge.

<details>
<summary>Read the full function</summary>

```c
static AudioFormat aac_profile(const unsigned char *p, unsigned int size, unsigned int rate,
                               unsigned int *mono) {
    /* Only these two clocks have a tested speaker path and rate artwork. */
    if (rate != 44100 && rate != 48000) return AUDIO_UNKNOWN;
    unsigned int full = rate == 44100 ? 4 : 3; /* MPEG frequency indices. */
    unsigned int core = full + 3; /* 7 means 22,050 Hz and 6 means 24,000 Hz. */
    unsigned int bits = p[0] * 256u + p[1]; /* First 16 bits, high byte first. */
    unsigned int type = bits >> 11; /* 1 Main, 2 LC, 3 SSR, 4 LTP, 5 HE v1, 6 Scalable, 17 ER LC, 19 ER LTP, 20 ER Scalable, 23 LD, 29 HE v2. */
    /* Row 118 starts with f9 48 44 22. Five ones escape the usual
     * type field and the following six bits add ten to 32. Type 42
     * means Unified Speech and Audio Coding (xHE-AAC). It has its
     * own clock and channel layout inside the outer MPEG-4 settings. */
    if ((bits >> 5) == 0x7ca) {
        /* Accept the exhale layout tested at 1,024 samples per ear.
         * The next four bits hold the outer clock. Its last bit is
         * followed by a four-bit speaker count crossing into byte 2.
         * Check the length first so even a two-byte prefix is safe. */
        if (size != 17 || (bits & 31) != 2 * full) return AUDIO_UNSUPPORTED;
        unsigned int count = p[2] >> 5; /* 0x44 gives two channels. */
        /* Require matching inner and outer rates and channel counts.
         * In 0x22 the top three bits select 1,024 samples without SBR.
         * The remaining five bits describe the stereo arrangement. */
        if ((count != 1 && count != 2) || (p[2] & 31) != full || p[3] != 0x20 + count)
            return AUDIO_UNSUPPORTED;
        /* Only the tested single or paired element and loudness
         * extension fit this reader. Leave the varying loudness data
         * to FDK. A different element could need additional speakers. */
        if (p[4] != 0x1c || p[5] != 0xc0 || p[6] != (count == 1 ? 0x18 : 0x58) ||
            p[7] != 0x52 || p[8] || p[9] != 0x20 || p[10]) return AUDIO_UNSUPPORTED;
        *mono = count == 1;
        /* Ask the loader for the dedicated FDK module and its CPU badge. */
        return AUDIO_XHE;
    }
    /* On row 92 the first five bits are all ones. That means read
     * six more bits and add 32. The next six are 000111, so this
     * is type 39, enhanced low delay. Handle it before reading the
     * usual channel field because all following fields moved.
     *
     *   f8 e8 40 00 at 44.1 kHz, stereo, bit ranges exclude the end
     *   [0,5)  [5,11)  [11,15)  [15,19)   [19,32)
     *   11111  000111  0100     0010      zero flags and padding
     */
    if (type == 31 && ((bits >> 5) & 63) == 7) {
        /* The last five bits of the word hold the clock index and
         * the leading channel bit. Mono and stereo both need that bit
         * clear. The remaining three channel bits start the next byte.
         * Require enough bytes for the flag before reading it. The
         * mask 0x0e rejects three untested error recovery tools. */
        if (size < 4 || (bits & 31) != full * 2 || (p[2] & 0x0e))
            return AUDIO_UNSUPPORTED;
        unsigned int count = p[2] >> 5; /* Row 98 has 0x30, so count is one. */
        /* An external speaker map or surround mix needs a different reader. */
        if (count != 1 && count != 2) return AUDIO_UNSUPPORTED;
        *mono = count == 1;
        /* The last bit of byte 2 asks FDK to rebuild high frequencies.
         * Accept just the two single-rate descriptions measured here.
         * Bits count from the left, with the end excluded.
         *
         * [24,26) rate doubling and checksum flags, both clear
         * [26,40) treble band settings including two reserved zeros
         * [40,42) extra fields, 00 for none or 10 for five more bits
         * [42,48) or [47,56) no extensions, no protection, zero padding
         */
        if (p[2] & 1) {
            /* Both forms need six bytes. Refuse a doubled clock or
             * checksum before reading settings past that boundary. */
            if (size < 6 || (p[3] & 0xc0) || (p[4] & 3)) return AUDIO_UNSUPPORTED;
            /* In row 100 the sixth byte is 0xae. Its first two bits
             * are 10. The next five belong to FDK and the last must
             * be zero. Check size before looking at the seventh byte. */
            int plain = size == 6 && !p[5];
            int extra = size == 7 && (p[5] & 0xc1) == 0x80 && !p[6];
            /* Never let trailing extension data become speaker settings. */
            if (!plain && !extra) return AUDIO_UNSUPPORTED;
            /* SBR at the same rate preserves the packet duration. */
            return (p[2] & 0x10) ? AUDIO_AAC_ELD_SBR_480 : AUDIO_AAC_ELD_SBR;
        }
        /* Without SBR there is only one byte of flags and padding left. */
        if (size != 4 || p[3]) return AUDIO_UNSUPPORTED;
        /* Bit 4 selects 480 pairs. Keep it for both FDK and resume. */
        return (p[2] & 0x10) ? AUDIO_AAC_ELD_480 : AUDIO_AAC_ELD;
    }
    unsigned int speed = (bits >> 7) & 15;
    unsigned int channels = (bits >> 3) & 15; /* One or two channels in the core. */
    /* Reject an external channel map and any layout needing a surround mix. */
    if (channels != 1 && channels != 2) return AUDIO_UNKNOWN;
    /* This is the core channel count. The caller clears the mono flag
     * after confirming v2 because the extra instructions restore stereo.
     * A rejected description never reaches either screen. */
    *mono = channels == 1;
    /* Row 88 starts with ba 11 00. Its first five bits, 10111,
     * mean low delay. Each packet contains only 512 samples per
     * channel, so a bookmark needs twice as many packets as LC. */
    if (type == 23) {
        /* Accept the exact three-byte layout the worker can rebuild.
         * The low two bits 01 mean no dependency and an extension
         * byte. Check length before reading that byte. Nonzero
         * protection flags or a mismatched clock cannot be played. */
        if (size != 3 || speed != full || (bits & 3) != 1 || p[2])
            return AUDIO_UNSUPPORTED;
        /* Row 96 has ba 15 00. Only bit 2 differs from row 88,
         * shortening each packet from 512 to 480 pairs. */
        return (bits & 4) ? AUDIO_AAC_LD_480 : AUDIO_AAC_LD;
    }
    /* Both error-resilient layouts name the channel arrangement in the
     * file. In row 80, 9a 11 00 means stereo LTP with four-bit section
     * numbers. Row 84 uses 9a 11 80, so each number occupies five bits.
     * Losing the high bit would shift every following frequency band. */
    if (type == 17 || type == 19) {
        /* Require a three-byte description, 1,024 samples per channel,
         * no dependency and extensionFlag set. In the final byte only
         * bit 7 is allowed. Mask 0x7f rejects reversible scale codes,
         * reordered sound, further extensions and external protection.
         * Check size first so a short description never reads p[2]. */
        if (size != 3 || speed != full || (bits & 7) != 1 || (p[2] & 0x7f))
            return AUDIO_UNSUPPORTED;
        /* Type 19 needs FAAD2's history of earlier sound for prediction. */
        if (type == 19) return p[2] ? AUDIO_AAC_ER_LTP_VCB : AUDIO_AAC_ER_LTP;
        /* Both type 17 layouts still use the Media Engine adapter. */
        return p[2] ? AUDIO_AAC_ER_VCB : AUDIO_AAC_ER_LC;
    }
    /* Row 114 starts with a2 11 00 00. Type 20 is the error-resilient
     * form of AAC Scalable. Only an independent base layer contains
     * enough information to play without a second audio stream. */
    if (type == 20) {
        /* The low three bits 001 select 1,024 samples, no dependency
         * and an extension. Check the length before reading its bytes.
         * They must name layer zero, with no extra coding tools,
         * protection or padding bits set. For example, 20 00 would
         * request layer one, so Browse must mark it Unsupported. */
        if (size != 4 || speed != full || (bits & 7) != 1 || p[2] || p[3])
            return AUDIO_UNSUPPORTED;
        /* Keep the precise profile so the adapter can find the right ear. */
        return AUDIO_AAC_ER_SCL;
    }
    /* Type 6 adds three layer bits after the first two bytes. For
     * example, 32 10 00 is 44.1 kHz stereo with layer zero. A nonzero
     * layer needs another stream. Never play it as an independent song. */
    if (type == 6) {
        /* Accept only 1,024 samples, no core dependency or extension,
         * layer zero and zero padding. Check length before reading p[2]. */
        if (size != 3 || speed != full || (bits & 7) || p[2]) return AUDIO_UNSUPPORTED;
        /* This packet still needs the Scalable adapter before hardware. */
        return AUDIO_AAC_SCL;
    }
    /* Main, SSR and LTP use the full clock and 1,024 samples per packet. Accept
     * a two-byte description or an explicit "no SBR" extension.
     * Other flags can change the frame length or add another layer. */
    if (type == 1 || type == 3 || type == 4) {
        /* A mismatched rate would give the speaker the wrong pitch. */
        if (speed != full || (bits & 7)) return AUDIO_UNKNOWN;
        /* FFmpeg writes 56 e5 00 after the basic settings to indicate
         * no extra treble layer. A truncated marker cannot prove that. */
        if (size == 2 || (size == 5 && p[2] == 0x56 && p[3] == 0xe5 && !p[4])) {
            /* Type 3 carries four separate bands. Only ssr.prx puts
             * them back together. Its parser requires long windows. */
            if (type == 3) return AUDIO_AAC_SSR;
            /* 22 10 begins with 00100 (type 4). Losing that distinction
             * would make FAAD2 treat the LTP delay as Main reset flags. */
            return type == 4 ? AUDIO_AAC_LTP : AUDIO_AAC_MAIN;
        }
        /* Do not feed any unknown extensions to FAAD2. */
        return AUDIO_UNKNOWN;
    }
    /* An HE type comes first in the explicit, hierarchical description.
     * Four bytes are needed because the last required flag is bit 25. */
    if (type == 5 || type == 29) {
        /* Both one and two channels are valid for type 5. Only type 29
         * needs exactly one core channel for its stereo instructions.
         * Four readable bytes are essential before calling big_word. */
        if (size < 4 || speed != core || (type == 29 && channels != 1)) return AUDIO_UNKNOWN;
        unsigned int config = big_word(p);
        /* The extension names the full rate and a normal LC core. The
         * three flags after type 2 must all be zero for 1,024 core samples. */
        if (((config >> 15) & 15) != full || ((config >> 7) & 255) != (2u << 3)) return AUDIO_UNKNOWN;
        return type == 5 ? AUDIO_HE1 : AUDIO_HE2;
    }
    /* The remaining descriptions start with ordinary LC. A nonzero
     * flag can request shorter frames or additional parsing. */
    if (type != 2 || (bits & 7)) return AUDIO_UNKNOWN;
    /* Some writers put a sync extension after those two bytes. The
     * 11-bit marker 0x2b7, type 5 and the presence bit make 56 e5 8x.
     * AAC-LC encoders can also write the marker with that bit clear. */
    int sbr = size >= 5 && p[2] == 0x56 && p[3] == 0xe5 && (p[4] & 0x80);
    /* Ordinary stereo or mono AAC has no rate doubling. A bare
     * half-rate header gives us too little information to choose HE. */
    if (!sbr) return speed == full ? AUDIO_AAC : AUDIO_UNKNOWN;
    /* Confirm the extension doubles precisely the core speed we expect. */
    if (speed != core || ((p[4] >> 3) & 15) != full) return AUDIO_UNKNOWN;
    /* A second marker, 0x548 followed by a one, signals parametric
     * stereo. It starts in the last three bits of byte 4. */
    if ((p[4] & 7) == 5) {
        /* A cut-off stereo marker must not silently become mono v1.
         * Byte 6 holds the flag, so seven bytes must be available. */
        if (size < 7 || p[5] != 0x48) return AUDIO_UNKNOWN;
        /* Explicit stereo reconstruction requires a single core channel. */
        if (p[6] & 0x80) return channels == 1 ? AUDIO_HE2 : AUDIO_UNKNOWN;
    }
    /* The file declared treble reconstruction without declaring stereo.
     * For example 13 08 56 e5 98 is 48 kHz mono v1. The earlier check
     * still rejects a bare half-rate core with no extension at all. */
    return AUDIO_HE1;
}
```

</details>

### [`aac_rate`](../src/audio/m4a.c#L475)

A two-byte 13 88 configuration gives a possible 44.1 kHz HE recording.
Mark it for a first packet check and wait for the size table before deciding.
Keep the profile and mono flag in the same temporary song description.
If the record points outside its parent, returning zero prevents either
field from appearing in Browse.

Try Heikousen. Follow the three nested records from tag 3 to tag 5.
The first two settings bytes are `12 08` in hexadecimal. Shift right by
three and keep the lowest four bits to get one channel. Changing the
second byte to `10` gives two channels. The reader passes the complete inner record to [aac_profile](#aac_profile).
A six-channel description fails there. A truncated record fails here
if the advertised length reaches past its enclosing record.

<details>
<summary>Read the full function</summary>

```c
static unsigned int aac_rate(FILE *file, Box description, AudioHeader *song, AacFileConfig *file_config, int *implicit) {
    unsigned char h[128]; /* Bound the work for unusual private descriptors. */
    /* The first eight bytes contain flags and the number of descriptions. */
    if (!prefix(file, description, h, 8) || big_word(h + 4) != 1) return 0;
    Box audio = child(file, description, 8, "mp4a");
    /* Version zero uses 28 fixed bytes and a 16.16 sample rate. */
    if (!prefix(file, audio, h, 28) || h[8] || h[9]) return 0;
    unsigned int rate = big_word(h + 24) >> 16;
    Box config = child(file, audio, 28, "esds");
    unsigned int end = config.end - config.begin;
    /* Reject missing or oversized descriptions before touching h. */
    if (end < 6 || end > sizeof(h) || !prefix(file, config, h, end)) return 0;
    unsigned int pos = 4; /* Skip version and flags before descriptor 3. */
    /* Each pass descends one level. Tag 5 contains AudioSpecificConfig. */
    for (unsigned int tag = 3; tag <= 5; ++tag) {
        /* Each nested descriptor must be present in the expected order. */
        if (pos >= end || h[pos++] != tag) return 0;
        unsigned int length = 0, parts = 0;
        unsigned char part;
        /* Seven length bits per byte. Bit 7 says another byte follows. */
        do {
            /* Four bytes is the longest legal length encoding. */
            if (pos >= end || ++parts > 4) return 0;
            part = h[pos++];
            length = length * 128 + (part & 127);
            /* Repeat only while the high bit promises more length bits. */
        } while (part & 128);
        /* Descend only when the whole child fits its enclosing record. */
        if (length > end - pos) return 0;
        end = pos + length;
        /* Three bytes hold the stream ID and flags, thirteen describe
         * the codec and bit rate. The final record needs two bytes. */
        unsigned int fixed = tag == 3 ? 3 : tag == 4 ? 13 : 2;
        /* Optional stream prefixes would change the next offset. */
        if (length < fixed || (tag == 3 && (h[pos + 2] & 0xe0))) return 0;
        /* Object type 0x40 names MPEG-4 Audio. Reject other codec families. */
        if (tag == 4 && h[pos] != 0x40) return 0;
        pos += fixed;
    }
    /* The loop consumed the first two settings bytes. Step back to
     * include both and stop at the innermost record's exclusive end.
     * No following metadata may supply a missing profile flag. */
    song->codec = aac_profile(h + pos - 2, end - (pos - 2), rate, &song->mono);
    /* A two-byte LC description can leave treble inside the packets.
     * 13 88 means 22,050 Hz mono. Only investigate it when the outer
     * clock is twice that rate and every LC option bit is clear. */
    if (song->codec == AUDIO_UNKNOWN && end == pos && (rate == 44100 || rate == 48000)) {
        unsigned int settings = (h[pos - 2] << 8) | h[pos - 1];
        unsigned int core = rate == 44100 ? 7 : 6;
        unsigned int lc = (2u << 11) | (core << 7);
        /* Bits 3 through 6 describe the core. Only mono or stereo
         * can be checked using the single silent section below. */
        if (settings == (lc | 8) || settings == (lc | 16)) {
            song->mono = settings == (lc | 8);
            *implicit = 1;
            /* This rate is provisional until m4a_header checks packet one. */
            return rate;
        }
    }
    /* Only the playback worker needs these bytes after the local
     * array h disappears. Browse passes NULL and keeps only the ID.
     * The checked layouts take 6 or 7 bytes for ELD and 17 for xHE. */
    if (file_config && (song->codec == AUDIO_AAC_ELD_SBR ||
                        song->codec == AUDIO_AAC_ELD_SBR_480 || song->codec == AUDIO_XHE)) {
        file_config->size = end - (pos - 2);
        memcpy(file_config->bytes, h + pos - 2, file_config->size);
    }
    /* A mono core plus parametric stereo is a stereo song. Keep MONO
     * only for actual single-channel playback, including HE v1. */
    if (song->codec == AUDIO_HE2) song->mono = 0;
    /* Both screens and the audio worker need the full playback clock. */
    return song->codec == AUDIO_UNKNOWN ? 0 : rate;
}
```

</details>

### [`credit`](../src/audio/m4a.c#L561)

The first eight bytes of a data item say what sort of value follows. Skip those bytes and reserve the last position in the title for a zero.

<details>
<summary>Read the full function</summary>

```c
static void credit(FILE *file, Box list, const char *name, char *out) {
    Box text = child(file, child(file, list, 0, name), 0, "data");
    unsigned char h[8]; /* UTF-8 is type 1, followed by a locale word. */
    /* Unknown types and empty labels leave the normal fallback in use. */
    if (!prefix(file, text, h, 8) || big_word(h) != 1) return;
    unsigned int n = text.end - text.begin - 8;
    /* Save one byte for the terminating zero, even for a very long title. */
    if (n > 95) n = 95;
    /* A failing read must not publish a partial label. */
    if (fread(out, 1, n, file) != n) {
        out[0] = 0;
        return;
    }
    /* Advance by one byte until every stored character is safe to display. */
    for (unsigned int i = 0; i < n; ++i) {
        /* Classic lacks non-ASCII glyphs. Keep their positions visible. */
        if (out[i] < 32 || (unsigned char)out[i] > 126) out[i] = '?';
    }
    out[n] = 0;
}
```

</details>

### [`m4a_header`](../src/audio/m4a.c#L599)

For BABY the 48 kHz clock is provisional until the first size fits the
first chunk and the opening packet contains SBR. Read those bytes before
publishing the header so Browse and playback select the same decoder.

When the optional destination is present, 00 03 and 00 07 in the track box become 3/7. Ordinary playback avoids these extra searches.

Try Yuseiboushi.m4a in FFmpeg Shared. With a null packet cursor,
the reader recognizes an `alac` entry and returns its rate and codec.
A hardware AAC open needs a cursor, so the same file fails that request.

A valid AAC-LC description can precede a broken packet table. Only
the successful path returns the header containing MONO. The failure
path returns a separate, empty result.

Take row 1 in [AAC MP4](#music-only-mp4). The reader finds one track
and checks bytes 8 through 11 inside its handler description. The four
letters `soun` mean this track carries audio. Only then does the reader
check the AAC profile and locate its packet sizes. A second track would
make the assumption of consecutive music packets unsafe, so the
reader returns a zero rate before opening the decoder. The same
checks apply when the description follows the sound, as in row 2.

<details>
<summary>Read the full function</summary>

```c
AudioHeader m4a_header(FILE *file, AudioTags *tags, M4aStream *stream, AacFileConfig *file_config) {
    AudioHeader bad = {0};
    unsigned char h[20]; /* Reuse this space for fixed table headers. */
    /* Stay within the signed byte positions used by the PSP file library. */
    if (fseek(file, 0, SEEK_END)) return bad;
    long length = ftell(file);
    /* A failed size query or an address beyond 2 GiB cannot be used. */
    if (length <= 0 || length > INT32_MAX) return bad;
    Box root = {0, length};
    Box movie = child(file, root, 0, "moov");
    Box data = child(file, root, 0, "mdat");
    Box track = child(file, movie, 0, "trak");
    /* Search again starting just past the first track. The search
     * expects an offset from the start of moov. A missing first
     * track stops us before that subtraction could go below zero. */
    if (!track.begin || child(file, movie, track.end - movie.begin, "trak").begin) return bad;
    Box media = child(file, track, 0, "mdia");
    /* The track's handler describes what its packets carry. In hdlr,
     * bytes [0,4) are version and flags, [4,8) are reserved and
     * [8,12) must spell soun. A missing or different label leaves
     * the row without a badge and stops playback before module load. */
    if (!prefix(file, child(file, media, 0, "hdlr"), h, 12) || memcmp(h + 8, "soun", 4)) return bad;
    Box table = child(file, child(file, media, 0, "minf"), 0, "stbl");
    /* Keep the profile and MONO together until every size and rate
     * passes. Failure always returns the separate empty header. */
    AudioHeader result = {0};
    Box description = child(file, table, 0, "stsd");
    int implicit = 0; /* Explicit profiles need no extra packet read. */
    unsigned int rate = aac_rate(file, description, &result, file_config, &implicit);
    /* An unsupported layer or ER mode should show Unsupported in
     * Browse and fail before the worker reserves any firmware memory. */
    if (result.codec == AUDIO_UNSUPPORTED) return (AudioHeader){.codec = AUDIO_UNSUPPORTED};
    /* A second kind of M4A contains Apple Lossless. Its sample entry
     * stores channel count at byte 16 and a 16.16 Hz value at byte 24.
     * Only the probe may report ALAC. Never feed it to the AAC worker. */
    if (!rate) {
        unsigned char entry[28];
        /* A missing or short ALAC description leaves both routes unavailable. */
        if (stream || !prefix(file, child(file, description, 8, "alac"), entry, sizeof(entry))) return bad;
        rate = big_word(entry + 24) >> 16;
        unsigned int channels = entry[16] * 256u + entry[17];
        /* The player accepts one or two channels at its two output rates. */
        if ((rate != 44100 && rate != 48000) || !channels || channels > 2) return bad;
        result.codec = AUDIO_ALAC;
        result.mono = channels == 1;
    }
    /* A long recording can have a new chunk every MiB. Read only the
     * first two offsets here, leaving the rest on the card until needed. */
    Box offsets = child(file, table, 0, "stco");
    /* A count and at least one position must fit. */
    if (!prefix(file, offsets, h, 12)) return bad;
    unsigned int chunks = big_word(h + 4), start = big_word(h + 8);
    /* exhale writes a short version and padding prefix inside mdat.
     * On row 118 it is 7a 32. Follow the first chunk offset past it,
     * keeping the original exact boundary for every other codec.
     * Check the lower bound before subtracting unsigned offsets. */
    unsigned int padding = result.codec == AUDIO_XHE ? 3 : 0;
    /* Reject truncated offset tables and any first packet outside mdat. */
    if (!chunks || chunks > (offsets.end - offsets.begin - 8) / 4 ||
        start < data.begin || start - data.begin > padding || start >= data.end) return bad;
    unsigned int next = data.end;
    /* A single chunk occupies the entire media box. Otherwise its end
     * is the byte just before the second chunk begins. */
    if (chunks > 1) {
        /* A missing or reversed boundary cannot guide playback. */
        if (!prefix(file, offsets, h, 16)) return bad;
        next = big_word(h + 12);
        /* Every chunk must hold at least one compressed byte. */
        if (next <= start || next >= data.end) return bad;
    }
    Box sizes = child(file, table, 0, "stsz");
    /* A zero default size indicates an individual length for each packet. */
    if (!prefix(file, sizes, h, 12) || big_word(h + 4)) return bad;
    unsigned int count = big_word(h + 8);
    /* Refuse an empty, truncated or impossible table before publishing it. */
    if (!count || count > (sizes.end - sizes.begin - 12) / 4 || count > data.end - start) return bad;
    /* Version zero mdhd gives time units per second and total units.
     * Use the actual duration since the final packet can include padding. */
    if (!prefix(file, child(file, media, 0, "mdhd"), h, 20) || h[0] ||
        big_word(h + 12) != rate || !big_word(h + 16)) return bad;
    result.rate = rate;
    result.frames = big_word(h + 16);
    /* Only a half-rate core without an extension needs this extra read.
     * Save the duration above before reusing h for the first packet size. */
    if (implicit) {
        /* The first packet must stay in the first chunk. */
        if (!prefix(file, sizes, h, 16) || big_word(h + 12) > next - start ||
            fseek(file, start, SEEK_SET)) return bad;
        result.codec = aac_implicit(file, big_word(h + 12), rate, result.mono);
        /* Keep a temporary card read failure distinct from an unknown layout. */
        if (result.codec == AUDIO_UNKNOWN) return bad;
        /* No valid opening means no decoder may consume these packets. */
        if (result.codec == AUDIO_UNSUPPORTED) return (AudioHeader){.codec = AUDIO_UNSUPPORTED};
        /* The mono flag describes what the listener hears after reconstruction. */
        if (result.codec == AUDIO_HE2) result.mono = 0;
    }
    /* Only playback needs the two starting positions. */
    if (stream) *stream = (M4aStream){sizes.begin + 12, start, count, data.end - start,
                                      chunks, offsets.begin + 16, next - start};
    /* The selected song shares the same three labels as a WMA. */
    if (tags) {
        *tags = (AudioTags){.credits = tags->credits};
        Box meta = child(file, child(file, movie, 0, "udta"), 0, "meta");
        Box list = child(file, meta, 4, "ilst");
        credit(file, list, "\251nam", tags->title);
        credit(file, list, "\251ART", tags->artist);
        credit(file, list, "\251alb", tags->album);
        /* Only Song information pays for extra searches through the list.
         * \251 is the single copyright byte at the start of iTunes keys. */
        if (tags->credits) {
            SongCredits *more = tags->credits;
            credit(file, list, "aART", more->album_artist);
            credit(file, list, "\251wrt", more->composer);
            credit(file, list, "\251day", more->date);
            credit(file, list, "\251gen", more->genre);
            credit(file, list, "\251cmt", more->comment);
            /* Read track first, then disc. Both store a binary number
             * after eight type/locale bytes and two reserved bytes. */
            for (int disc = 0; disc < 2; ++disc) {
                Box item = child(file, list, 0, disc ? "disk" : "trkn");
                unsigned char pair[14];
                /* Missing boxes or short records leave the row empty. */
                if (!prefix(file, child(file, item, 0, "data"), pair, sizeof(pair))) continue;
                unsigned int number = pair[10] * 256 + pair[11];
                unsigned int total = pair[12] * 256 + pair[13];
                char *out = disc ? more->disc : more->track;
                /* A zero number means the encoder supplied no position. */
                if (!number) continue;
                /* A missing total should read 3 instead of 3/0. */
                if (total) snprintf(out, sizeof(more->track), "%u/%u", number, total);
                /* Keep the known position even when the total is absent. */
                else snprintf(out, sizeof(more->track), "%u", number);
            }
        }
    }
    /* No cursor or pointer into our stack is retained. */
    return result;
}
```

</details>

### [`packet_size`](../src/audio/m4a.c#L749)

After the last byte of a chunk, read the next boundary and put the table cursor back. A length that crosses a boundary must fail before playback.

<details>
<summary>Read the full function</summary>

```c
static int packet_size(FILE *index, M4aStream *stream) {
    unsigned char raw[4]; /* One size, in big-endian order. */
    /* Only exhausting the advertised packet count is a normal end. */
    if (!stream->packets) return 0;
    /* Reaching the exact boundary advances to the next chunk. In a
     * two-chunk song the second one lasts until the media box ends. */
    if (!stream->until) {
        /* More packets after the last declared chunk means damage. */
        if (stream->chunks <= 1) return -1;
        --stream->chunks;
        stream->until = stream->bytes;
        /* Borrow the table cursor for one offset and return it to the
         * next packet size. The audio file keeps streaming sequentially. */
        if (stream->chunks > 1) {
            long saved = ftell(index);
            /* Any failed jump invalidates both cursors for this song. */
            if (saved < 0 || fseek(index, stream->offsets, SEEK_SET) ||
                fread(raw, 1, 4, index) != 4 || fseek(index, saved, SEEK_SET)) return -1;
            stream->offsets += 4;
            unsigned int next = big_word(raw);
            /* Later chunks must still begin within the same media box. */
            if (next <= stream->start || next - stream->start >= stream->bytes) return -1;
            stream->until = next - stream->start;
        }
    }
    /* A missing entry cannot safely be treated as a final packet. */
    if (fread(raw, 1, 4, index) != 4) return -1;
    unsigned int size = big_word(raw);
    /* Neither the file boundary nor the native input buffer may be crossed. */
    if (!size || size > stream->until || size > AAC_PACKET_BYTES) return -1;
    stream->start += size;
    stream->until -= size;
    stream->bytes -= size;
    --stream->packets;
    /* End only when all the media bytes and sizes agree. */
    if (!stream->packets && stream->bytes) return -1;
    /* The caller can now read or skip exactly this many bytes. */
    return size;
}
```

</details>

### [`m4a_position`](../src/audio/m4a.c#L807)

Two skipped packets require two four-byte lengths but only one jump in the audio. The worked example above gives the resulting position.

<details>
<summary>Read the full function</summary>

```c
int m4a_position(FILE *index, FILE *data, M4aStream *stream, unsigned int skip,
                 unsigned int *warmup) {
    /* At least one packet must remain after a successful seek. */
    if (skip >= stream->packets || fseek(index, stream->sizes, SEEK_SET)) return 0;
    /* exhale groups packets into runs that can start a fresh decoder.
     * Save the latest boundary while walking the length table once.
     * A bookmark inside the first run needs the original position. */
    M4aStream boundary = *stream;
    unsigned int first = 0; /* Packet number at the saved boundary. */
    /* Consume one size per pass. Stop exactly before the requested packet. */
    for (unsigned int i = 0; i < skip; ++i) {
        int size = packet_size(index, stream);
        /* The cursor cannot be recovered from an invalid entry. */
        if (size <= 0) return 0;
        /* Zero bytes left in this run means the next packet starts
         * another one. packet_size will fetch its next offset on demand. */
        if (warmup && !stream->until) {
            boundary = *stream;
            first = i + 1;
        }
    }
    /* FDK needs the preceding audio in this run. Rewind the table and
     * sound together. Other AAC profiles retain the exact target. */
    if (warmup) {
        *warmup = skip - first;
        /* Limit startup work to at most 100 packets, about two seconds
         * of encoded audio. Refuse huge runs or a failed table seek. */
        if (*warmup > 100 || fseek(index, stream->sizes + 4 * first, SEEK_SET)) return 0;
        *stream = boundary;
    }
    /* A seek returning zero placed us at the next compressed byte. */
    return fseek(data, stream->start, SEEK_SET) == 0;
}
```

</details>

### [`m4a_packet`](../src/audio/m4a.c#L854)

A short last read is a damaged packet. A normal end comes from an exhausted size table. The two answers must reach the queue separately.

<details>
<summary>Read the full function</summary>

```c
int m4a_packet(FILE *index, FILE *data, M4aStream *stream, unsigned char *packet) {
    int size = packet_size(index, stream);
    /* Preserve the distinction between Next and Cannot play. */
    if (size <= 0) return size;
    /* A removed card must never produce half a frame of sound. */
    if (fread(packet, 1, size, data) != (unsigned int)size) return -1;
    memset(packet + size, 0, AAC_PACKET_BYTES - size);
    /* The module keeps this packet until the synchronous decode returns. */
    return size;
}
```

</details>

## Functions in aac.c

### [`aac_decode`](../src/modules/codecs/aac.c#L74)

Feed a 300-byte HE packet. The seven-byte prefix makes 307 bytes for
the Media Engine. A result of 8,192 bytes on PSP or 2,048 pairs in
PPSSPP describes the same amount of sound. A short result of 4,096
would leave half the HE row stale, so the worker reports a failed song.

<details>
<summary>Read the full function</summary>

```c
static int aac_decode(int16_t *output, unsigned int bytes) {
    void *previous; /* Saved player global pointer, valid for this call. */
    __asm__ volatile("move %0, $gp\n\tla $gp, _gp" : "=r"(previous) : : "memory");
#if defined(YAPMP_SCALABLE) || defined(YAPMP_ER_LC)
#ifdef YAPMP_ER_LC
    bytes = er_lc_packet(base_packet, bytes, base_channels, base_profile, input);
#else
    /* Type 20 puts two flags beside each ear's gain. Type 6 groups
     * all the flags before the left ear. Both yield the same LC layout. */
    bytes = scalable_packet(base_packet, bytes, base_channels,
                            base_profile == AUDIO_AAC_ER_SCL, input);
#endif
    /* A bad boundary or unsupported tool must never replay stale data.
     * Restore the worker's global pointer before returning the error. */
    if (!bytes) {
        __asm__ volatile("move $gp, %0" : : "r"(previous) : "memory");
        return -1;
    }
#endif
    /* The table gives the raw length. For HE, include the header
     * itself in the 13-bit ADTS length. The longest total is 1,543,
     * so the top two bits in byte 3 always stay zero. For example,
     * 300 + 7 = 307 stores 38 in byte 4 and 3 in the top of byte 5. */
    if (pairs == AAC_HE_PAIRS) {
        bytes += ADTS_BYTES;
        input[4] = bytes >> 3;
        input[5] = ((bytes & 7) << 5) | 31; /* Start of the all-ones fullness field. */
    }
    context[6] = (unsigned long)input;
    context[7] = bytes;
    context[8] = (unsigned long)output;
    context[9] = pairs * 4; /* Available bytes in, actual bytes out. */
    int result = -1;
    /* The console counts bytes. PPSSPP 1.20.4 counts stereo pairs.
     * A 4 KiB core-only result cannot qualify as full HE output. */
    if (sceAudiocodecDecode(context, PSP_CODEC_AAC) >= 0) {
        /* An empty output keeps the same bank available for another try. */
        if (!context[9]) result = 0;
        /* Both units must describe exactly one packet at the expected rate. */
        else if (context[9] == pairs * 4 || context[9] == pairs) result = pairs;
    }
    __asm__ volatile("move $gp, %0" : : "r"(previous) : "memory");
    /* A negative result keeps the failed song selected for inspection. */
    return result;
}
```

</details>

### [`module_start`](../src/modules/codecs/aac.c#L134)

Try Ao No Waltz at 48 kHz. Word 10 receives the 24 kHz core rate.
Setting both option bytes in word 11 enables framed input and a full
HE output row. Only successful initialization publishes the input,
output and function addresses. A failed startup returns any reservation.

<details>
<summary>Read the full function</summary>

```c
int module_start(SceSize args, void *argp) {
    AacLink *link = argp;
    /* Reject an incompatible caller before following the result pointer. */
    if (!link || args != sizeof(*link) || link->version != AAC_LINK_VERSION || !link->decoder ||
        (link->rate != 44100 && link->rate != 48000)) return 1;
    unsigned int profile = link->profile;
#if defined(YAPMP_SCALABLE) || defined(YAPMP_ER_LC)
#ifdef YAPMP_ER_LC
    /* Refuse any description that does not tell us the ER section width. */
    if (profile != AUDIO_AAC_ER_LC && profile != AUDIO_AAC_ER_VCB) return 1;
#else
    /* An ordinary LC packet would be corrupted by the extra step. */
    if (profile != AUDIO_AAC_SCL && profile != AUDIO_AAC_ER_SCL) return 1;
#endif
    base_profile = profile;
    base_channels = link->channels;
#else
    /* A stale or unknown profile must not select a firmware mode. */
    if (profile != AUDIO_AAC && profile != AUDIO_HE1 && profile != AUDIO_HE2) return 1;
#endif
    unsigned int channels = link->channels; /* One or two in the compressed core. */
    /* Reject a bad startup message before borrowing firmware memory.
     * The stereo information in v2 always accompanies a mono core. */
    if ((channels != 1 && channels != 2) || (profile == AUDIO_HE2 && channels != 1)) return 1;
    /* A repacked base layer uses the same full clock as AAC-LC. */
    int he = profile == AUDIO_HE1 || profile == AUDIO_HE2;
    pairs = he ? AAC_HE_PAIRS : CODEC_PAIRS;
    context[10] = he ? link->rate / 2 : link->rate;
    /* The two bytes at offsets 0x2c and 0x2d request a framed input
     * and a double-length output. Zero keeps LC on its raw path. */
    context[11] = he ? 0x0101 : 0;
    /* Both the PSP and PPSSPP accept HE in ADTS framing. Synthesize
     * the fixed fields once from the verified music description.
     *
     *   ff f1 | LC + rate | channels | length | fullness | one block
     *    0  1       2          3        4..5      5..6        6
     */
    if (he) {
        unsigned int index = link->rate == 44100 ? 7 : 6; /* 22,050 or 24,000 Hz. */
        input[0] = 0xff;
        input[1] = 0xf1; /* End of sync, MPEG-4, layer zero, no checksum. */
        input[2] = 0x40 | (index << 2); /* LC core with the chosen frequency index. */
        input[3] = channels << 6; /* 0x40 for mono or 0x80 for stereo. */
        input[6] = 0xfc; /* End of fullness and zero additional blocks. */
    }
    /* Query the workspace before requesting it. An unavailable decoder
     * leaves both the input row and function address unpublished. */
    if (sceAudiocodecCheckNeedMem(context, PSP_CODEC_AAC) < 0 ||
        sceAudiocodecGetEDRAM(context, PSP_CODEC_AAC) < 0) return 1;
    /* Failure after reservation still owes the firmware its memory. */
    if (sceAudiocodecInit(context, PSP_CODEC_AAC) < 0) {
        sceAudiocodecReleaseEDRAM(context);
        return 1;
    }
#if defined(YAPMP_SCALABLE) || defined(YAPMP_ER_LC)
    /* Preserve the original packet until both channel ends are known. */
    link->decoder->packet = base_packet;
#else
    link->decoder->packet = input + (he ? ADTS_BYTES : 0);
#endif
    link->decoder->banks = banks;
    link->decoder->decode = aac_decode;
    /* The module must remain resident while these addresses are in use. */
    return 0;
}
```

</details>

### [`module_stop`](../src/modules/codecs/aac.c#L210)

The audio worker has already drained the channel. A failed release leaves the module present so its context survives a cleanup retry.

<details>
<summary>Read the full function</summary>

```c
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* The player checks this result before discarding the module ID. */
    return sceAudiocodecReleaseEDRAM(context) < 0;
}
```

</details>
