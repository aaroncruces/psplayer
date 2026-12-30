# Vorbis in Matroska and WebM

Choose **Vorbis Containers → Gunjo Sanka MKV**. The first track is a
picture. The next is Eve singing at 48 kHz. Browse shows the chip, 48k
and VORBIS beside the filename. Now Playing shows the title, artist and
folder cover. The video stays compressed on disk.

The file extension gets a row. The [track list](#music_track) decides
which badge to show. Play the first supported audio track, either stereo
Vorbis at 44.1 or 48 kHz or [Opus](opus-playback.md) at 48 kHz.
A movie with only pictures has no audio badge and cannot play.

## How the music reaches the speakers

```mermaid
flowchart TD
    A[Open candidate song] --> B{First byte}
    B -->|Ogg| C[libvorbisfile reads Ogg pages]
    B -->|0x1A| D[Read Matroska or WebM tracks]
    D -->|A_OPUS| K[Opus reader skips startup samples]
    K --> J
    D -->|No usable audio| E[Stop with an error]
    D -->|A_VORBIS| F[Read three setup packets]
    F --> G{Next block}
    G -->|Other track| G
    G -->|Music| H[Split packets and decode with libvorbis]
    H --> I[Interleave left and right]
    C --> J[Alternate two PSP audio banks]
    I --> J
```

The file worker and audio worker each use a separate file position.
The same container code is linked into the player and its on-demand
`ogg.prx` and `opus.prx`. Only the selected module keeps a playback cursor and the 64 KiB
compressed packet buffer, allocated inside its existing 1 MiB heap.
The file worker reads no packet index for the whole song. Rendering
uses the same VORBIS images and VRAM layout. See the
[Vorbis command](vorbis-playback.md#vorbis_command) for the handoff.

The parser follows the [Matroska element table](https://www.matroska.org/technical/elements.html),
[Vorbis header mapping](https://www.matroska.org/technical/codec_specs.html#_a_vorbis)
and [block layout and lacing rules](https://www.rfc-editor.org/rfc/rfc9559.html#section-10.3).
Lacing means storing several packets inside a block with one shared header.

## Limits and checks

- Use seekable files with the track list before the first cluster. Read
  unencrypted, untransformed packets up to 65,536 bytes each. Files need
  to fit the PSP's signed file offsets. No track picker or video playback.
- A movie's displayed duration uses the segment estimate. Audio can
  end before the picture. Playback follows the sequence of audio packets.
  This version does not reproduce gaps or offsets on a movie timeline.
- Saved positions count decoded pairs. Resuming late in a long song can
  take longer because the reader visits earlier packets to count overlap.
- Run `bash scripts/ppsspp-test.sh --matroska` for MKA and video-first MKV.
  Use `--webm` for a switch from Ogg to video-first WebM. Each test
  compares the screens and checks output banks, pitch, pause, a video-only
  WebM, recovery to MP3 and a switch from FLAC.
- On the PC the test songs yielded 12,598, 17,892 and 12,583 audio
  packets respectively, matching ffprobe. Starting each at 00:27 gave
  the same decoded samples as dropping 27 seconds from a complete decode.

**Automated checks.** The clean package check passed. PPSSPP passed
both new modes and the two existing Ogg runs. One WebM debugger read
timed out during a concurrent clean build. The isolated repeat passed.
A local check of the packet sizes exercised ungrouped, fixed-size,
Xiph and EBML groups and rejected four invalid size tables or lengths.

**PSP-3000 listening check.** The listener confirmed Yoku (MKA),
Gunjo Sanka (MKV) and Avant (WebM) worked in the regular PSPLink
player. The installed EBOOT and late bookmarks on hardware still
need a separate check.

## Functions

### [`matroska_candidate`](../src/audio/matroska.c#L33)

An Ogg file starts with O. Reading that letter changes the file position, so put it back. The Ogg reader must still see OggS. A file beginning with 0x1a is only a candidate until the track list passes inspection.

<details>
<summary>Read the full function</summary>

```c
int matroska_candidate(FILE *file) {
    int first = fgetc(file);
    /* There is no byte to restore in an empty file. */
    if (first == EOF) return 0;
    return ungetc(first, file) == 0x1a;
}
```

</details>

### [`vint`](../src/audio/matroska.c#L53)

Read a one-byte track number 0x82. Its top bit marks the width, leaving 2 as the value. For a field ID the marker stays. Zero has no width marker, so there is no safe next byte.

<details>
<summary>Read the full function</summary>

```c
static int64_t vint(FILE *file, long end, int id, int *width) {
    long start = ftell(file);
    /* A missing position or an empty range cannot supply a marker. */
    if (start < 0 || start >= end) return -1;
    int first = fgetc(file);
    /* Zero has no leading one within eight bytes of encoded width. */
    if (first <= 0) return -1;
    int bit = 128;
    *width = 1;
    /* Move the mask right one bit per leading zero. The first set
     * bit must appear because the first byte was nonzero. */
    while (!(first & bit)) {
        bit >>= 1;
        ++*width;
    }
    /* IDs fit four bytes. All sizes occupy at most 56 useful bits. */
    if ((id && *width > 4) || *width > end - start) return -1;
    int64_t value = id ? first : first ^ bit;
    /* Append one lower byte per step until the declared width is reached. */
    for (int i = 1; i < *width; ++i) {
        int byte = fgetc(file);
        /* Card removal must never become a valid size. */
        if (byte == EOF) return -1;
        value = value * 256 + byte;
    }
    return value;
}
```

</details>

### [`element`](../src/audio/matroska.c#L93)

Suppose an unwanted picture has 100 bytes starting at 20. The next sibling starts at 120 even if we never read the picture. If the parent ends at 119 the size is impossible and playback stops.

<details>
<summary>Read the full function</summary>

```c
static int element(FILE *file, MkvRange *list, MkvRange *item) {
    /* Exact exhaustion is the only normal end of a list. */
    if (list->next == list->end) return 0;
    /* Sequential audio usually lands here already. Seek past skipped data only. */
    if (ftell(file) != list->next && fseek(file, list->next, SEEK_SET)) return -1;
    int width;
    int64_t id = vint(file, list->end, 1, &width);
    /* An invalid ID gives no way to interpret the following length. */
    if (id < 0) return -1;
    int64_t size = vint(file, list->end, 0, &width);
    long start = ftell(file);
    /* Check both results before using the width or subtracting offsets. */
    if (size < 0 || start < 0 || start > list->end) return -1;
    /* Only a Segment or Cluster may extend to an unspecified end.
     * Seven value bits per encoded byte, all ones, mark that case. */
    if (size == ((INT64_C(1) << (7 * width)) - 1)) {
        /* A leaf without a known end cannot safely be skipped. */
        if (id != 0x18538067 && id != 0x1f43b675) return -1;
        size = list->end - start;
    }
    /* Test the distance before adding, so a huge size cannot wrap. */
    if (size > list->end - start) return -1;
    list->next = start + (long)size;
    *item = (MkvRange){start, list->next};
    return (int)id;
}
```

</details>

### [`number`](../src/audio/matroska.c#L130)

The two bytes 1 and 2 encode 258. A premature end returns zero. Since track numbers start at one, this cannot accidentally select the first track.

<details>
<summary>Read the full function</summary>

```c
static uint64_t number(FILE *file, MkvRange data) {
    uint64_t value = 0;
    /* Longer values would push useful bits out of the integer. */
    if (data.end - data.next > 8) return 0;
    /* Consume one byte at a time until the local range is empty. */
    for (long pos = data.next; pos < data.end; ++pos) {
        int byte = fgetc(file);
        /* A partial number cannot identify the music. */
        if (byte == EOF) return 0;
        value = value * 256 + byte;
    }
    return value;
}
```

</details>

### [`label`](../src/audio/matroska.c#L155)

For a 96-byte label the reader keeps 95 characters at most. The last slot holds a terminating zero even if the tag was longer. A missing field leaves the existing fallback in place.

<details>
<summary>Read the full function</summary>

```c
static void label(FILE *file, MkvRange field, char *out, size_t capacity) {
    size_t bytes = field.end - field.next;
    /* A missing tag leaves the caller's default unchanged. */
    if (!bytes || fseek(file, field.next, SEEK_SET)) return;
    /* Reserve the last byte so even a long title ends safely. */
    if (bytes >= capacity) bytes = capacity - 1;
    out[fread(out, 1, bytes, file)] = 0;
}
```

</details>

### [`credits`](../src/audio/matroska.c#L175)

A file may spell the same credit ALBUM_ARTIST or ALBUMARTIST. Both fill the band row. The track artist can still name a guest.

Try an MKV with a video title and an audio title. Read each tag target before the text so a tag for a different track cannot supply the song name. Untargeted album credits can still be used.

<details>
<summary>Read the full function</summary>

```c
static void credits(FILE *file, MkvRange list, uint64_t uid, AudioTags *tags) {
    MkvRange tag, item, value;
    int id;
    /* Each step consumes one Tag or padding. A malformed tail ends
     * the search without losing earlier text. */
    while ((id = element(file, &list, &tag)) > 0) {
        /* Only a Tag groups a target and one or more name/text pairs. */
        if (id != 0x7373) continue;
        MkvRange fields = tag;
        uint64_t target = 0; /* Zero applies to the whole recording. */
        /* Look for Targets before trusting any text, even if it comes last. */
        while ((id = element(file, &fields, &item)) > 0) {
            /* Other children are handled in the second pass. */
            if (id != 0x63c0) continue;
            /* TrackUID is a permanent identifier, distinct from the
             * short track number used for each sound packet. */
            while ((id = element(file, &item, &value)) > 0) {
                /* Leave album and chapter identifiers out of this comparison. */
                if (id == 0x63c5) target = number(file, value);
            }
        }
        /* A video title should not replace our song name. */
        if (target && target != uid) continue;
        /* Revisit this Tag and read each SimpleTag once. */
        while ((id = element(file, &tag, &item)) > 0) {
            /* Ignore the Targets we just checked. */
            if (id != 0x67c8) continue;
            char name[16] = {0}; /* Long unrelated names cannot match our three keys. */
            MkvRange text = {0};
            /* Save the key and value in either order. Skip embedded pictures. */
            while ((id = element(file, &item, &value)) > 0) {
                /* TagName holds the key. TagString holds the human-readable label. */
                if (id == 0x45a3) label(file, value, name, sizeof(name));
                /* Save the text range until its key is known. */
                else if (id == 0x4487) text = value;
            }
            /* Writers use either case. Unknown names leave all labels alone. */
            if (!strcasecmp(name, "ARTIST")) label(file, text, tags->artist, sizeof(tags->artist));
            /* Album names go on the third line. */
            else if (!strcasecmp(name, "ALBUM")) label(file, text, tags->album, sizeof(tags->album));
            /* A title can replace the default track name. */
            else if (!strcasecmp(name, "TITLE")) label(file, text, tags->title, sizeof(tags->title));
            /* The same value can supply another credit when a listener
             * asks for details. Unknown names are harmless and skipped. */
            else if (tags->credits) {
                char *out = NULL;
                /* Match the name inside this tag to a single text row. */
                if (!strcasecmp(name, "ALBUMARTIST") || !strcasecmp(name, "ALBUM_ARTIST"))
                    out = tags->credits->album_artist;
                /* A composer may be different from the track artist. */
                else if (!strcasecmp(name, "COMPOSER")) out = tags->credits->composer;
                /* Genre is descriptive text, so preserve its spelling. */
                else if (!strcasecmp(name, "GENRE")) out = tags->credits->genre;
                /* Accept either spelling used for the release date. */
                else if (!strcasecmp(name, "DATE_RELEASED") || !strcasecmp(name, "DATE")) out = tags->credits->date;
                /* Some writers use the generic part number for a song. */
                else if (!strcasecmp(name, "PART_NUMBER") || !strcasecmp(name, "TRACK")) out = tags->credits->track;
                /* A disc can have the same track number as another disc. */
                else if (!strcasecmp(name, "DISC")) out = tags->credits->disc;
                /* Do not treat a free-form comment as a title. */
                else if (!strcasecmp(name, "COMMENT")) out = tags->credits->comment;
                /* All rows have the same capacity as the ordinary title. */
                if (out) label(file, text, out, sizeof(tags->title));
            }
        }
    }
}
```

</details>

### [`setup_packets`](../src/audio/matroska.c#L255)

Find the three packets in CodecPrivate. Each full 255-byte piece of the second length means another piece follows. A packet too large for the scratch space fails before any copy.

<details>
<summary>Read the full function</summary>

```c
static unsigned int setup_packets(FILE *file, MkvRange data, MatroskaStream *stream) {
    /* The first length must be exactly 30 for the Vorbis identification. */
    if (data.end - data.next < 3 || fseek(file, data.next, SEEK_SET) ||
        fgetc(file) != 2 || fgetc(file) != 30) return 0;
    unsigned int comments = 0;
    int piece;
    long left = data.end - data.next - 2; /* Exclude the count and first size. */
    /* Each 255 adds another piece. A shorter byte terminates the length.
     * Reject a missing terminator or a packet too large for the scratch area. */
    do {
        /* Do not borrow a length byte from the following field. */
        if (left-- == 0) return 0;
        piece = fgetc(file);
        /* No valid comment can cross the end of this field. */
        if (piece < 0 || comments + piece > MKV_PACKET_LIMIT) return 0;
        comments += piece;
    /* A short piece ends the second length. */
    } while (piece == 255);
    long start = ftell(file);
    long used = 30 + comments; /* Combined lengths before the final setup packet. */
    /* Check remaining space before calculating or publishing the third size. */
    if (start < 0 || comments < 7 || data.end - start <= used ||
        data.end - start - used > MKV_PACKET_LIMIT) return 0;
    unsigned char header[30];
    /* Bytes 7–10 are version zero, byte 11 counts channels, and byte
     * 29 ends a valid identification packet with its framing bit set. */
    if (fread(header, 1, 30, file) != 30 || header[0] != 1 ||
        memcmp(header + 1, "vorbis", 6) || header[7] || header[8] ||
        header[9] || header[10] || header[11] != 2 || !(header[29] & 1)) return 0;
    unsigned int rate = header[12] | (header[13] << 8);
    /* Both supported rates fit two bytes. Reject higher nonzero bytes. */
    if (header[14] || header[15] || (rate != 44100 && rate != 48000)) return 0;
    /* A folder scan never keeps a packet cursor. */
    if (stream) {
        stream->block = (MkvRange){start, data.end};
        stream->count = 3;
        stream->lengths[0] = 30;
        stream->lengths[1] = comments;
        stream->lengths[2] = data.end - start - used;
    }
    return rate;
}
```

</details>

### [`music_track`](../src/audio/matroska.c#L352)

A video track comes first in Gunjo Sanka. Its type is 1, so skip it. The second entry has type 2, the name A_VORBIS and stereo headers. Save its track number for subsequent blocks.
For A_OPUS, [opus_setup](opus-playback.md#opus_setup) also returns the
input rate in OpusHead. Even if it is zero, a valid 48 kHz playback clock
means this song can still play.

<details>
<summary>Read the full function</summary>

```c
static AudioHeader music_track(FILE *file, MkvRange list, uint64_t *uid,
                                AudioTags *tags, MatroskaStream *stream) {
    MkvRange entry, field;
    int id;
    /* Each TrackEntry can describe a different language, sound or picture. */
    while ((id = element(file, &list, &entry)) > 0) {
        /* Ignore padding outside an actual track. */
        if (id != 0xae) continue;
        uint64_t track = 0, type = 0, delay = 0; /* No implicit Matroska delay. */
        MkvRange data = {0}, name = {0};
        char codec[16] = {0};
        *uid = 0;
        /* Read one field per step. Defer setup until all the fields agree. */
        while ((id = element(file, &entry, &field)) > 0) {
            /* Keep the block number, tag identifier, media type, codec,
             * setup bytes and display name. Skip unsupported transformations. */
            switch (id) {
                case 0xd7: track = number(file, field); break;
                case 0x73c5: *uid = number(file, field); break;
                case 0x83: type = number(file, field); break;
                case 0x86: label(file, field, codec, sizeof(codec)); break;
                case 0x56aa: delay = number(file, field); break; /* Opus CodecDelay. */
                case 0x63a2: data = field; break;
                case 0x536e: name = field; break;
                case 0x6d80: id = -1; break;
            }
            /* ContentEncodings means these bytes may not be plain audio. */
            if (id < 0) break;
        }
        /* A failed entry or different codec can precede a valid track. */
        if (id < 0 || type != 2 || !track || track > UINT32_MAX) continue;
        AudioHeader music = {0}; /* Unrecognized names leave both fields empty. */
        /* Vorbis starts with three setup packets. Opus stores its
         * startup settings separately, before the first music packet. */
        if (!strcmp(codec, "A_VORBIS")) {
            music.codec = AUDIO_VORBIS;
            music.rate = setup_packets(file, data, stream);
        } else if (!strcmp(codec, "A_OPUS")) {
            /* Keep both rates even when Browse requested no playback cursor. */
            music = opus_setup(file, data, delay, stream);
        }
        /* Only validated headers can publish a track or label. */
        if (!music.rate) continue;
        /* The decoder needs the number, the file worker may need the name. */
        if (stream) stream->track = track;
        /* Only the selected track supplies a visible title. */
        if (tags) label(file, name, tags->title, sizeof(tags->title));
        return music;
    }
    /* A video or unsupported soundtrack gets no codec badge. */
    return (AudioHeader){0};
}
```

</details>

### [`matroska_header`](../src/audio/matroska.c#L419)

Find the Segment, examine its track list, and stop at its first Cluster. The default tick is one millisecond. A 3,000-tick segment at 48 kHz estimates 144,000 stereo pairs. Missing timing leaves a blank duration.

<details>
<summary>Read the full function</summary>

```c
AudioHeader matroska_header(FILE *file, AudioTags *tags, MatroskaStream *stream) {
    AudioHeader empty = {0};
    /* Find the outer bound once. A failed seek makes all child sizes unsafe. */
    if (fseek(file, 0, SEEK_END)) return empty;
    MkvRange root = {0, ftell(file)}, segment, item, field, text = {0};
    /* EBML describes the file before its Segment. Require a complete header. */
    if (root.end <= 0 || element(file, &root, &item) != 0x1a45dfa3) return empty;
    char type[16] = {0};
    int id;
    /* DocType distinguishes Matroska and WebM from unrelated EBML files. */
    while ((id = element(file, &item, &field)) > 0) {
        /* Skip version fields and keep only the document name. */
        if (id == 0x4282) label(file, field, type, sizeof(type));
    }
    /* A malformed or different document cannot supply music. */
    if (id < 0 || (strcmp(type, "matroska") && strcmp(type, "webm"))) return empty;
    /* Skip padding until the first Segment or a failed read. */
    do {
        id = element(file, &root, &segment);
    /* Void (0xec) is padding, so try the next ID. */
    } while (id == 0xec);
    /* Without a Segment there are no playable tracks. */
    if (id != 0x18538067) return empty;
    AudioHeader music = {0}; /* A track must supply both codec and rate. */
    uint64_t uid = 0, scale = 1000000; /* Nanoseconds per tick. */
    double ticks = 0;
    /* The two callers may independently omit either result. */
    if (tags) *tags = (AudioTags){.credits = tags->credits};
    /* A new decoder starts with no buffered packets. */
    if (stream) *stream = (MatroskaStream){0};
    /* Inspect only the fields preceding the first Cluster. Large pictures
     * and seek tables cost a jump over their declared byte range. */
    while ((id = element(file, &segment, &item)) > 0) {
        /* Segment Info has a title, tick length and optional duration. */
        if (id == 0x1549a966) {
            /* Each pass advances to the next independent property. */
            while ((id = element(file, &item, &field)) > 0) {
                /* Numeric fields are big-endian. Copy their bit pattern
                 * into the matching float type without converting to integer. */
                if (id == 0x2ad7b1) scale = number(file, field);
                /* A segment title can serve as a fallback. */
                else if (id == 0x7ba9 && tags) label(file, field, tags->title, sizeof(tags->title));
                /* Duration needs the scale even if it comes first. */
                else if (id == 0x4489) {
                    uint64_t bits = number(file, field);
                    /* Only the standard four- and eight-byte floats carry a clock. */
                    if (field.end - field.next == 8) memcpy(&ticks, &bits, 8);
                    /* Four bytes describe a single-precision duration. */
                    else if (field.end - field.next == 4) {
                        uint32_t word = bits;
                        float value;
                        memcpy(&value, &word, 4);
                        ticks = value;
                    }
                }
            }
        } else if (id == 0x1654ae6b) {
            /* Select by track type and validated setup, never by filename. */
            music = music_track(file, item, &uid, tags, stream);
            /* An unsupported track list must not reach the speaker. */
            if (!music.rate) return empty;
        } else if (id == 0x1254c367) {
            /* Save Tags for later because Tracks can follow them. */
            text = item;
        } else if (id == 0x1f43b675) {
            /* The first Cluster starts the payload. Save its children
             * and the position of all later clusters separately. */
            if (!music.rate) return empty;
            /* Browse needs no position after it learns the speed. */
            if (stream) {
                stream->segment = segment;
                stream->cluster = item;
            }
            /* Only the selected song needs text. An invalid or implausible
             * duration leaves its clock unknown without silencing playback. */
            if (tags) credits(file, text, uid, tags);
            double pairs = ticks * scale * music.rate / 1e9;
            music.frames = pairs > 0 && pairs < 1e15 ? (uint64_t)pairs : 0;
            return music;
        }
    }
    /* A header alone never earns a playable row. */
    return empty;
}
```

</details>

### [`split_block`](../src/audio/matroska.c#L518)

For a 300-byte block payload with two fixed-size packets, keep lengths 150 and 150. With 301 bytes an exact split is impossible, so reject it before reading any audio.

<details>
<summary>Read the full function</summary>

```c
static int split_block(FILE *file, MkvRange block, int mode, MatroskaStream *stream) {
    /* The common ungrouped case has one packet and no count byte. */
    int count = mode ? fgetc(file) + 1 : 1;
    long start = ftell(file);
    /* A lace needs at least two packets. Require some payload too. */
    if ((mode && count < 2) || start < 0 || start >= block.end) return 0;
    long remaining = block.end - start;
    long table_limit = remaining; /* Xiph lengths must stay inside this block. */
    /* Equal-sized packets must divide the payload exactly. */
    if (mode == 2 && remaining % count) return 0;
    /* Store each explicit length. The last always consumes the remainder. */
    for (int i = 0; i < count - 1; ++i) {
        int64_t length = (block.end - start) / count; /* Fixed-size case. */
        /* Xiph counts bytes in pieces no larger than 255. */
        if (mode == 1) {
            length = 0;
            int part;
            /* Each full piece promises another byte. Keep even malformed
             * lengths bounded by the scratch capacity. */
            do {
                /* The next block cannot finish this length table. */
                if (table_limit-- == 0) return 0;
                part = fgetc(file);
                /* Stop on missing input or an impossible packet. */
                if (part < 0 || length + part > MKV_PACKET_LIMIT) return 0;
                length += part;
            /* Only 255 asks for one more length byte. */
            } while (part == 255);
        } else if (mode == 3) {
            /* EBML gives the first size directly, then signed changes.
             * One byte uses bias 63, so value 65 adds two bytes. */
            int width;
            length = vint(file, block.end, 0, &width);
            /* A missing size invalidates the entire group. */
            if (length < 0) return 0;
            /* Only the second and later explicit sizes use a difference. */
            if (i) length += stream->lengths[i - 1] - ((INT64_C(1) << (7 * width - 1)) - 1);
        }
        /* Reject empty or oversized packets before narrowing to 32 bits. */
        if (length <= 0 || length > MKV_PACKET_LIMIT || length >= remaining) return 0;
        stream->lengths[i] = length;
        remaining -= length;
    }
    long data = ftell(file);
    /* Subtract the length table itself as well as the earlier packets. */
    if (data < start || data - start >= remaining) return 0;
    remaining -= data - start;
    /* The implicit last packet shares the same scratch space. */
    if (remaining > MKV_PACKET_LIMIT) return 0;
    stream->lengths[count - 1] = remaining;
    stream->index = 0;
    stream->count = count;
    stream->block = (MkvRange){data, block.end};
    return 1;
}
```

</details>

### [`matroska_packet`](../src/audio/matroska.c#L587)

The first three calls deliver setup packets. Next, an incoming video block can be skipped after reading its track number. A block from the selected track can supply several calls. End of segment means normal completion, while a partial packet stops the queue.

<details>
<summary>Read the full function</summary>

```c
int matroska_packet(FILE *file, MatroskaStream *stream, unsigned char *data) {
    /* Each pass takes one block or moves to the next cluster. Stop as
     * soon as the cursor holds one or more packets for our track. */
    while (stream->index == stream->count) {
        MkvRange block;
        int id = element(file, &stream->cluster, &block);
        /* Never turn a broken block into an automatic song change. */
        if (id < 0) return -1;
        /* An exhausted cluster hands control back to the outer list. */
        if (!id) {
            /* Skip indexes and tags. End of Segment ends the song. */
            do {
                id = element(file, &stream->segment, &stream->cluster);
                /* Propagate zero for clean end and -1 for truncated data. */
                if (id <= 0) return id;
            /* Repeat until the next group of blocks begins. */
            } while (id != 0x1f43b675);
            continue; /* Read the first block from this new cluster. */
        }
        /* A group may describe silent padding after its last packet.
         * A plain SimpleBlock has no such field. Reset it per block. */
        stream->trim = 0;
        if (id == 0xa0) {
            /* Visit every child because DiscardPadding may follow Block.
             * Keep the payload range so we can return to its track number. */
            MkvRange group = block, child;
            block = (MkvRange){0};
            /* Each pass consumes a field until the group ends or a read fails. */
            while ((id = element(file, &group, &child)) > 0) {
                /* A Block contains the audio or video bytes. */
                if (id == 0xa1) block = child;
                /* A positive padding duration trims the end. One Opus
                 * packet holds at most 120 ms. Ignore unrelated durations. */
                else if (id == 0x75a2) {
                    uint64_t ns = number(file, child);
                    /* Round nanoseconds to the nearest 48 kHz pair. */
                    if (ns <= 120000000) stream->trim = (ns * 48 + 500000) / 1000000;
                }
            }
            /* Missing payload or failed seek is damage, never Next. */
            if (id < 0 || !block.next || fseek(file, block.next, SEEK_SET)) return -1;
        } else if (id != 0xa3) {
            /* Timestamps, padding and indexes carry no samples. */
            continue;
        }
        int width;
        int64_t track = vint(file, block.end, 0, &width);
        /* Zero is reserved. A missing number cannot select a track. */
        if (track <= 0) return -1;
        /* Jump to the next block before touching any picture bytes. */
        if (track != stream->track) continue;
        unsigned char head[3]; /* Two timestamp bytes followed by flags. */
        /* Continuous music follows packet order. Bits 1 and 2 select
         * the size table layout. Reject a missing or short payload. */
        if (block.end - block.next < width + 4 || fread(head, 1, 3, file) != 3 ||
            !split_block(file, block, (head[2] >> 1) & 3, stream)) return -1;
    }
    unsigned int bytes = stream->lengths[stream->index];
    long next = stream->block.next;
    /* Setup may be far from the first cluster. Later audio packets
     * normally follow each other without a seek. */
    if (ftell(file) != next && fseek(file, next, SEEK_SET)) return -1;
    /* Only hand over complete packets. An interrupted read ends playback. */
    if (fread(data, 1, bytes, file) != bytes) return -1;
    ++stream->index;
    stream->block.next += bytes;
    return bytes;
}
```

</details>

### [`movie_close`](../src/modules/codecs/ogg.c#L67)

Closing during an unsuccessful open may find a file but no decoder. Free only the initialized resources. An ordinary Ogg keeps this pointer empty and follows its own cleanup path.

<details>
<summary>Read the full function</summary>

```c
static void movie_close(void) {
    /* No Matroska resources were acquired for a regular Ogg. */
    if (!movie) return;
    /* Header rejection can happen before the decoder workspace exists. */
    if (movie->ready) {
        vorbis_block_clear(&movie->block);
        vorbis_dsp_clear(&movie->dsp);
    }
    vorbis_comment_clear(&movie->comments);
    vorbis_info_clear(&movie->info);
    fclose(movie->file);
    free(movie);
    movie = NULL;
}
```

</details>

### [`movie_packet`](../src/modules/codecs/ogg.c#L92)

The first packet gets sequence number zero and the beginning flag. Later packets reuse the same temporary bytes. A failed read ends this request before the old contents can be decoded again.

<details>
<summary>Read the full function</summary>

```c
static int movie_packet(ogg_packet *packet) {
    int bytes = matroska_packet(movie->file, &movie->stream, movie->data);
    /* A failed or empty read must never reuse the preceding packet. */
    if (bytes <= 0) return bytes;
    *packet = (ogg_packet){.packet = movie->data, .bytes = bytes,
        .b_o_s = movie->sequence == 0, .granulepos = -1, .packetno = movie->sequence};
    ++movie->sequence;
    return bytes;
}
```

</details>

### [`movie_open`](../src/modules/codecs/ogg.c#L113)

At 48 kHz a 27-second bookmark asks to skip 1,296,000 pairs. This function sets the count. Only after all three headers succeed can the normal read path consume it.

<details>
<summary>Read the full function</summary>

```c
static int movie_open(FILE *file, unsigned int second) {
    movie = calloc(1, sizeof(*movie));
    /* Before the allocation succeeds Close has no way to find the file. */
    if (!movie) {
        fclose(file);
        return -1;
    }
    movie->file = file;
    vorbis_info_init(&movie->info);
    vorbis_comment_init(&movie->comments);
    AudioHeader header = matroska_header(file, NULL, &movie->stream);
    /* The file can change after the player chose this module. Never
     * send packets for an Opus track to the Vorbis decoder. */
    if (header.codec != AUDIO_VORBIS || !header.rate) return -1;
    ogg_packet packet;
    /* A missing or invalid header prevents every later decoding step. */
    for (int i = 0; i < 3; ++i) {
        /* Consume this header before the next read reuses its bytes. */
        if (movie_packet(&packet) <= 0 ||
            vorbis_synthesis_headerin(&movie->info, &movie->comments, &packet)) return -1;
    }
    /* Both the container reader and the actual decoder must agree. */
    if (movie->info.channels != 2 || movie->info.rate != header.rate ||
        vorbis_synthesis_init(&movie->dsp, &movie->info)) return -1;
    /* A failed block has no workspace to clear, but the DSP is live. */
    if (vorbis_block_init(&movie->dsp, &movie->block)) {
        vorbis_dsp_clear(&movie->dsp);
        return -1;
    }
    movie->ready = 1;
    movie->skip = (uint64_t)second * header.rate;
    return header.rate;
}
```

</details>

### [`movie_decode`](../src/modules/codecs/ogg.c#L157)

Two adjacent 2,048-sample windows produce 1,024 pairs. Count them without decoding distant packets, then prime the overlap before the target. A missing packet before the target gives an error instead of restarting the song.

<details>
<summary>Read the full function</summary>

```c
static int movie_decode(void) {
    ogg_packet packet;
    long previous = 0; /* The first block primes the overlap and produces no pairs. */
    /* Each pass consumes a packet. Stop at the first block needed by
     * the decoder, a damaged packet or the end of the recording. */
    for (;;) {
        int bytes = movie_packet(&packet);
        /* Reaching the end before the bookmark is a failed seek. */
        if (bytes <= 0) return movie->skip ? -1 : bytes;
        /* The largest legal Vorbis block is 8,192 samples. Keeping
         * 4,096 pairs in hand prevents a skipped overlap from crossing
         * the target. Only the first call after Open can take this path. */
        if (previous || movie->skip > 4096) {
            long size = vorbis_packet_blocksize(&movie->info, &packet);
            /* Invalid mode bits mean there is no reliable time to resume. */
            if (size <= 0 || size > 8192) return -1;
            /* No preceding block means no samples to count yet. */
            if (previous) movie->skip -= (previous + size) / 4;
            previous = size;
            /* Leave the first overlap to the decoder once close enough. */
            if (movie->skip > 4096) continue;
        }
        /* Only a successfully reconstructed block may enter the overlap
         * buffer. A bad block stops playback instead of advancing songs. */
        if (vorbis_synthesis(&movie->block, &packet) ||
            vorbis_synthesis_blockin(&movie->dsp, &movie->block)) return -1;
        return 1;
    }
}
```

</details>

### [`movie_read`](../src/modules/codecs/ogg.c#L197)

Suppose there are 900 pairs in the bank and 300 available. Copy 124, leaving 176 for the next call. The two channel pointers point into decoder memory, so read their values before releasing that part of the block.

<details>
<summary>Read the full function</summary>

```c
static int movie_read(int16_t *output) {
    int filled = 0;
    /* Each pass consumes samples or requests the next compressed packet.
     * Stop at one full bank. A short final bank is also valid. */
    while (filled < CODEC_PAIRS) {
        float **pcm; /* Borrow both channel pointers until synthesis_read. */
        int count = vorbis_synthesis_pcmout(&movie->dsp, &pcm);
        /* No remaining samples means the decoder needs another packet. */
        if (!count) {
            int result = movie_decode();
            /* On normal end return the final partial bank once. */
            if (result <= 0) return result < 0 ? -1 : filled;
            continue; /* Recheck how many pairs the new block supplied. */
        }
        /* Invalid decoder state cannot safely supply channel pointers. */
        if (count < 0) return -1;
        /* Discard only the remaining fraction of a saved position. */
        if (movie->skip) {
            /* A bookmark inside this block leaves the rest audible. */
            if (movie->skip < (uint64_t)count) count = (int)movie->skip;
            movie->skip -= count;
        } else {
            /* Cap the transfer at the empty part of this PSP bank. */
            if (count > CODEC_PAIRS - filled) count = CODEC_PAIRS - filled;
            /* Each pair advances the output by two signed 16-bit values. */
            for (int i = 0; i < count; ++i) {
                /* Write the left channel first, then its matching right. */
                for (int ch = 0; ch < 2; ++ch) {
                    float value = pcm[ch][i] * 32768.0f;
                    output[2 * (filled + i) + ch] = value > 32767 ? 32767 :
                        value < -32768 ? -32768 : (int16_t)value;
                }
            }
            filled += count;
        }
        /* Tell the decoder exactly how many pairs we consumed. */
        if (vorbis_synthesis_read(&movie->dsp, count)) return -1;
    }
    return filled;
}
```

</details>
