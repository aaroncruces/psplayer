# AAC in the regular player

Go to **Kaizin Formats → AAC M4A** and choose a song with ×. The first
test track is Kaizin at 44.1 kHz. The second is Kaikai Kitan at 48 kHz.
Use L or R to see the credits, duration and folder cover. The chip warning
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
    File[Browse sees an M4A] --> Check[Check audio description and table bounds]
    Check --> Valid{Stereo AAC-LC at 44.1 or 48 kHz?}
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
owns a 1,536-byte aligned input and a 65-word firmware context. It uses
the player's existing pair of 4 KiB output banks. No new output banks or
graphics pages are reserved. The memory figures exclude firmware workspace
and C file buffers.

The [SDK](https://pspdev.github.io/pspsdk/pspaudiocodec_8h_source.html)
calls this codec PSP_CODEC_AAC. The [PPSSPP 1.20.4 implementation](https://github.com/hrydgard/ppsspp/blob/v1.20.4/Core/HLE/sceAudiocodec.cpp#L237-L248)
returns a sample count where the [firmware description](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceAudiocodec.cpp#L101-L106)
uses bytes. A complete frame is 1,024 stereo pairs or 4,096 bytes.

## Scope of the first check

Use unprotected, non-fragmented music-only M4A with a single AAC-LC
track, stereo, 1,024 pairs per packet, contiguous audio in one media
box, per-packet sizes and 32-bit chunk offsets. The reader accepts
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
    B --> C{LC stereo and same speed?}
    C -->|No| D[Cannot play]
    C -->|Yes| E[Skip checksum if present]
    E --> F[Pass only the compressed bytes to aac.prx]
    F --> G[Submit the next full bank]
    G --> B
```

The [header check](playback-review.md#adts_rate) accepts one raw block
per frame and 44.1 or 48 kHz. The [packet reader](playback-review.md#adts_packet)
skips an optional two-byte checksum without validating it. A header claiming
417 bytes with no checksum leaves 410 bytes of compressed music. A clean
end between packets can advance to the next song. A partial last header,
short payload or different rate is an error. See the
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

### [`big_word`](../src/audio/m4a.c#L35)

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

### [`child`](../src/audio/m4a.c#L52)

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

### [`prefix`](../src/audio/m4a.c#L85)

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

### [`aac_rate`](../src/audio/m4a.c#L103)

Follow the three nested records from tag 3 to tag 5. The same .m4a extension can describe Apple Lossless. A missing mp4a description leaves the rate unknown.

<details>
<summary>Read the full function</summary>

```c
static unsigned int aac_rate(FILE *file, Box description) {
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
    /* LC stereo with 1,024 pairs per frame. Reject explicit HE-AAC,
     * mono and descriptions that disagree with the declared rate. */
    unsigned int bits = h[pos - 2] * 256u + h[pos - 1];
    /* Index 3 encodes 48 kHz. Index 4 encodes 44.1 kHz. */
    return (rate == 44100 && bits == 0x1210) || (rate == 48000 && bits == 0x1190) ? rate : 0;
}
```

</details>

### [`credit`](../src/audio/m4a.c#L161)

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

### [`m4a_header`](../src/audio/m4a.c#L195)

Find the same size table when moov comes before or after the sound. Browse asks for no labels, so it never needs to read the credits or open the decoder.

<details>
<summary>Read the full function</summary>

```c
AudioHeader m4a_header(FILE *file, AudioTags *tags, M4aStream *stream) {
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
    Box media = child(file, track, 0, "mdia");
    Box table = child(file, child(file, media, 0, "minf"), 0, "stbl");
    unsigned int rate = aac_rate(file, child(file, table, 0, "stsd"));
    /* A second track, including video, would need separate indexing. */
    if (!rate || child(file, movie, track.end - movie.begin, "trak").begin) return bad;
    /* A long recording can have a new chunk every MiB. Read only the
     * first two offsets here, leaving the rest on the card until needed. */
    Box offsets = child(file, table, 0, "stco");
    /* A count and at least one position must fit. */
    if (!prefix(file, offsets, h, 12)) return bad;
    unsigned int chunks = big_word(h + 4), start = big_word(h + 8);
    /* All offsets must fit their table. Require audio from the very first
     * byte of mdat so we never start inside a different stream. */
    if (!chunks || chunks > (offsets.end - offsets.begin - 8) / 4 ||
        start != data.begin || start >= data.end) return bad;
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
    AudioHeader result = {rate, big_word(h + 16)};
    /* Only playback needs the two starting positions. */
    if (stream) *stream = (M4aStream){sizes.begin + 12, start, count, data.end - start,
                                      chunks, offsets.begin + 16, next - start};
    /* The selected song shares the same three labels as a WMA. */
    if (tags) {
        *tags = (AudioTags){0};
        Box meta = child(file, child(file, movie, 0, "udta"), 0, "meta");
        Box list = child(file, meta, 4, "ilst");
        credit(file, list, "\251nam", tags->title);
        credit(file, list, "\251ART", tags->artist);
        credit(file, list, "\251alb", tags->album);
    }
    /* No cursor or pointer into our stack is retained. */
    return result;
}
```

</details>

### [`packet_size`](../src/audio/m4a.c#L270)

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

### [`m4a_position`](../src/audio/m4a.c#L322)

Two skipped packets require two four-byte lengths but only one jump in the audio. The worked example above gives the resulting position.

<details>
<summary>Read the full function</summary>

```c
int m4a_position(FILE *index, FILE *data, M4aStream *stream, unsigned int skip) {
    /* At least one packet must remain after a successful seek. */
    if (skip >= stream->packets || fseek(index, stream->sizes, SEEK_SET)) return 0;
    unsigned int pos = stream->start;
    /* Consume one size per pass. Stop exactly before the requested packet. */
    for (unsigned int i = 0; i < skip; ++i) {
        int size = packet_size(index, stream);
        /* The cursor cannot be recovered from an invalid entry. */
        if (size <= 0) return 0;
        pos += size;
    }
    /* A seek returning zero placed us at the next compressed byte. */
    return fseek(data, pos, SEEK_SET) == 0;
}
```

</details>

### [`m4a_packet`](../src/audio/m4a.c#L350)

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

### [`aac_decode`](../src/codecs/aac.c#L45)

Compare the reported units with the actual output address. There is one block per frame regardless of which unit the service returns.

<details>
<summary>Read the full function</summary>

```c
static int aac_decode(int16_t *output, unsigned int bytes) {
    void *previous; /* Saved player global pointer, valid for this call. */
    __asm__ volatile("move %0, $gp\n\tla $gp, _gp" : "=r"(previous) : : "memory");
    context[6] = (unsigned long)input;
    context[7] = bytes; /* Also lets older emulators see the exact length. */
    context[8] = (unsigned long)output;
    context[9] = CODEC_PAIRS * 4; /* Available bytes in, actual bytes out. */
    int result = -1;
    /* AAC-LC always fills one 1,024-pair block after warm-up. Firmware
     * reports 4,096 bytes. PPSSPP 1.20.4 reports 1,024 pairs in the same
     * field. Accept only those complete-frame values or an empty result. */
    if (sceAudiocodecDecode(context, PSP_CODEC_AAC) >= 0) {
        /* An empty output keeps the same bank available for another try. */
        if (!context[9]) result = 0;
        /* Both conventions describe exactly 2,048 signed short values. */
        else if (context[9] == CODEC_PAIRS * 4 || context[9] == CODEC_PAIRS) result = CODEC_PAIRS;
    }
    __asm__ volatile("move $gp, %0" : : "r"(previous) : "memory");
    /* A negative result keeps the failed song selected for inspection. */
    return result;
}
```

</details>

### [`module_start`](../src/codecs/aac.c#L78)

The loader supplies an address in the player. Only successful initialization publishes the input row and function there. A failed startup returns any reservation.

<details>
<summary>Read the full function</summary>

```c
int module_start(SceSize args, void *argp) {
    AacLink *link = argp;
    /* Reject an incompatible caller before following the result pointer. */
    if (!link || args != sizeof(*link) || link->version != CODEC_VERSION || !link->decoder ||
        (link->rate != 44100 && link->rate != 48000)) return 1;
    context[10] = link->rate;
    /* Query the workspace before requesting it. An unavailable decoder
     * leaves both the input row and function address unpublished. */
    if (sceAudiocodecCheckNeedMem(context, PSP_CODEC_AAC) < 0 ||
        sceAudiocodecGetEDRAM(context, PSP_CODEC_AAC) < 0) return 1;
    /* Failure after reservation still owes the firmware its memory. */
    if (sceAudiocodecInit(context, PSP_CODEC_AAC) < 0) {
        sceAudiocodecReleaseEDRAM(context);
        return 1;
    }
    link->decoder->packet = input;
    link->decoder->decode = aac_decode;
    /* The module must remain resident while these addresses are in use. */
    return 0;
}
```

</details>

### [`module_stop`](../src/codecs/aac.c#L109)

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
