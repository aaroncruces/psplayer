# Ogg Vorbis playback

In Browse, open **Kaizin Formats → Ogg Vorbis**. The VORBIS label identifies
stereo Vorbis at 44.1 or 48 kHz. The chip warns that the CPU decodes this
song. The player uses the PSP's regular audio output at full gain. Only
a single Vorbis stream is supported. [Opus](opus-playback.md) has its own
reader. Neither supports chained recordings.

Ogg is a container. To see why the [badge](003-now-playing.md#song_badges)
uses the codec name, put Vorbis and Opus files together with the same
`.ogg` extension. Both should show a rate and the chip. Check for
VORBIS on one row and OPUS on the other. The normal and highlighted labels each take 26 × 10 pixels on the
existing format sheet. If that sheet is missing, the larger text font
uses the shorter fallback VOR.

## Ogg audio and video files

Browse accepts `.ogg`, `.oga`, `.ogv` and `.ogx` regardless of case.
Try rows 3–5 of the test album. OGA and OGX carry Kaizin. In the OGV,
Kaikai Kitan shares a file with a Theora video. Only the music plays.
The existing decoder reads the Vorbis packets. There is no video buffer,
conversion step or copy of the soundtrack on the card.

The [header search](#audio_ogg) examines at most 32 pages. A later
stream can miss a badge. Only the selected track needs a clock. If the
audio end marker lies more than 261,228 bytes before the end, the
duration can stay blank. The decoder uses its own sample count.

**PSP-3000 Ogg check.** The listener confirmed that the three new
rows played successfully. The fourth row carried video as well as audio.

See [Matroska and WebM](matroska.md) for the second packet reader
inside the same module.

## What happens when you press Cross

The [probe](playback-review.md#audio_probe) finds the Vorbis identification
packet. For plain Ogg music the worker reads just 58 bytes. Only the
selected song needs its [comments](#ogg_details) and [duration](#ogg_length).
This follows the [Vorbis packet layout](https://xiph.org/vorbis/doc/Vorbis_I_spec.html)
and the [Ogg page format](https://www.rfc-editor.org/rfc/rfc3533.html).
If a large comment spans pages, the first page supplies only complete
fields. A missing final page leaves the displayed length unknown.

```mermaid
sequenceDiagram
    participant B as Browse
    participant F as File worker
    participant A as Audio worker
    participant V as ogg.prx
    B->>F: List names, then check identification pages
    B->>A: Play a selected song
    A->>V: Load and open at the saved second
    B->>F: Get credits, duration and folder art
    loop Each speaker bank
        A->>V: Fill up to 1024 pairs
        V-->>A: Pair count or error
    end
    A->>V: Close after the channel drains
```

The [module loader](playback-review.md#load_software) keeps at most one
FLAC or Vorbis reader. Adjacent songs can reuse matching code. A switch
to a different format or an idle player releases the closed reader.
The Vorbis module has a 1 MiB heap limit. The two existing 4 KiB output
banks stay in the player. Neither a peak RAM figure nor a battery estimate
has been measured for this format.

## Checks

Run `bash scripts/ppsspp-test.sh --vorbis` after building the regular
EBOOT. The test compares Browse and both Now Playing screens, checks
the pitch of a 440 Hz tone at both rates, and watches the two output
addresses. It also exercises pause, resume, a FLAC file with an .ogg
extension, recovery to MP3 and a live FLAC to Vorbis switch. Even if
all of those look and sound right, the test fails when PPSSPP logs
an invalid memory access. See the [file reader](005-file-worker.md#file_thread)
for the copy that failed during the switch to 48 kHz. The exact reason
the slash search failed during module startup remains unknown.

Run `bash scripts/ppsspp-test.sh --ogg` to repeat the checks with an
uppercase OGA, a video-first OGV and an OGX carrying unsupported FLAC.
Both runs passed with identical Browse and Now Playing screen hashes.
The OGV contains a generated solid picture and the same 48 kHz tone.

The first fixed-point Tremor trial clipped at 32,767 and crossed zero
upward 176 times in a 1,024-pair block. A 440 Hz tone at 44.1 kHz should
cross about 10 times. The SDK's libvorbisfile passed that check. The
specific cause of the Tremor distortion remains unknown. Only the
libvorbisfile build ships. Include the two notices under `licenses/`.

**Automated results.** PPSSPP passed both rates, the screen and audio
checks, pause and resume, unsupported stream rejection, recovery to MP3
and switching from FLAC. The clean build check compared both copies of
`ogg.prx`, both notices and the two VORBIS drawings. Folder navigation
and silent bookmark restore also passed in PPSSPP. The first folder
run timed out waiting for a debugger reply and passed on a separate run.

**PSP-3000 listening result.** The listener reported good sound with
the regular PSPLink player. The test folder contained Kaizin at 44.1 kHz
and Kaikai Kitan at 48 kHz. The automatic transition and resuming from
an exit bookmark were not individually confirmed. Launching the installed
EBOOT on the console remains untested for Vorbis.

**PSP-3000 badge check.** On the updated PSPLink build the listener
confirmed both songs played and displayed the correct VORBIS badge.

## Functions

### [`audio_ogg`](../src/audio/audio_format.c#L759)

In OpusHead, a 1 at byte 9 sets MONO even if the original rate is
zero. The supported Vorbis layout always has two channels and leaves
the flag clear.

Try an OGV with video on stream 6 and music on stream 9. The first
page describes the picture. Skip its payload. Stream 9 supplies the
rate and Browse can stop. For Opus that page supplies two clues. Its
signature selects the 48 kHz clock, while bytes 12 through 15 of the
identification packet supply the source label. For the selected song, skip another page
from stream 6 and leave the file at stream 9's comment packet. A
video-only file reaches ordinary data without identifying Vorbis,
so the row gets no codec or speed badge.

<details>
<summary>Read the full function</summary>

```c
AudioHeader audio_ogg(FILE *file, OggComments *comments) {
    AudioHeader music = {0}; /* A zero rate means we still need the first music page. */
    unsigned char page[27], lengths[255], id[30]; /* Enough for either identification packet. */
    /* Each pass consumes one page. Limit work on broken files or many
     * unrelated streams. A late comment can cost tags, never a known rate. */
    for (int i = 0; i < 32; ++i) {
        /* Without a complete header and table there is no safe next offset. */
        if (fread(page, 1, sizeof(page), file) != sizeof(page) ||
            memcmp(page, "OggS", 4) || page[4] || (page[5] & ~7) ||
            fread(lengths, 1, page[26], file) != page[26]) break;
        unsigned int bytes = 0; /* At most 255 pieces of 255 bytes each. */
        unsigned int first = 0; /* Count only the first packet for the tag reader. */
        /* Add one piece per step. A length below 255 ends the packet.
         * Still count all following pieces so we can skip an entire video page. */
        for (int piece = 0; piece < page[26]; ++piece) {
            bytes += lengths[piece];
            /* For piece 2, only 510 means both earlier pieces were full.
             * Even a zero-length packet breaks that equality. */
            if (first == 255u * piece) first += lengths[piece];
        }
        unsigned int serial = audio_little_word(page + 14);
        /* All opening pages precede ordinary data. Bit 1 (value 2)
         * marks an opening page. Stop probing a video-only file early. */
        if (!music.rate && !(page[5] & 2)) break;
        /* A common mono or stereo OpusHead is 19 bytes. A Vorbis
         * identification packet takes 30. Both start on their own page. */
        if (!music.rate && page[5] == 2 && page[26] == 1 && (bytes == 19 || bytes == 30)) {
            /* An incomplete packet cannot supply a reliable rate. */
            if (fread(id, 1, bytes, file) != bytes) break;
            unsigned int skip = 0; /* Vorbis counts only audible pairs. */
            /* Opus stores the encoder's input rate too. Use the decoder's
             * 48 kHz clock even for a song originally recorded at 44.1 kHz. */
            if (bytes == 19 && !memcmp(id, "OpusHead", 8)) {
                /* Version 1 and mapping family zero describe a single
                 * mono or stereo stream. Other layouts need routing. */
                if (id[8] != 1 || (id[9] != 1 && id[9] != 2) || id[18]) break;
                skip = id[10] | (id[11] << 8);
                /* In OpusHead bytes 12..15, 44 AC 00 00 means 44,100 Hz.
                 * Save it for the label without changing the clock above. */
                /* Byte 9 counts channels even when the source rate is
                 * unspecified. Only the mono layout needs a label. */
                music = (AudioHeader){48000, 0, AUDIO_OPUS, audio_little_word(id + 12), id[9] == 1};
            } else if (bytes == 30 && id[0] == 1 && !memcmp(id + 1, "vorbis", 6)) {
                /* For Vorbis, bytes 12 through 15 give the real speed. */
                unsigned int rate = audio_little_word(id + 12);
                /* Require version zero, stereo and the framing bit. */
                if (audio_little_word(id + 7) || id[11] != 2 || !(id[29] & 1) ||
                    (rate != 44100 && rate != 48000)) break;
                music = (AudioHeader){rate, 0, AUDIO_VORBIS};
            } else {
                /* A video header of the same length was already consumed. */
                continue;
            }
            /* Browse has its answer. It never scans ahead for comments. */
            if (!comments) return music;
            *comments = (OggComments){serial, 0, skip};
            continue; /* The next page may belong to another stream. */
        }
        /* A known rate means Now Playing supplied a destination. Stop
         * at the first following page of this stream. Flags zero means
         * a fresh packet, with no continuation from an earlier page. */
        if (music.rate && serial == comments->serial) {
            /* Without a fresh packet leave the default filename in place. */
            if (!page[5]) comments->bytes = first;
            break;
        }
        /* Skip a foreign payload without allocating space for a video
         * frame. A seek failure ends this search at the last valid page. */
        if (fseek(file, bytes, SEEK_CUR)) break;
    }
    /* An incomplete comment does not invalidate an earlier identification. */
    return music;
}
```

</details>

### [`ogg_length`](../src/audio/track_info.c#L470)

Start with a three-minute recording at 48 kHz. Its last page should report 8,640,000 pairs. The reader works backwards in 4 KiB windows. The 26 extra bytes let a 27-byte header straddle the join. Without the end marker, the clock stays unknown.

<details>
<summary>Read the full function</summary>

```c
static uint64_t ogg_length(FILE *file, unsigned int serial) {
    /* The fixed header is 27 bytes. At most 255 entries describe up
     * to 255 bytes apiece, so a page cannot exceed 65,307 bytes.
     *
     * [start, end) candidates   [end, end + 26) overlap
     *  |<----- up to 4096 ---->|<-- rest of a split header -->|
     * A header beginning at end - 1 still fits in this window. */
    unsigned char window[4096 + 26];
    /* No reliable end means no safe place to start the search. */
    if (fseek(file, 0, SEEK_END)) return 0;
    long size = ftell(file);
    /* Reject a failed tell and files shorter than one page header. */
    if (size < 27) return 0;
    /* A video page may follow the music. Search up to four maximum
     * pages from the end, reading just one window at a time. A longer
     * video tail leaves the duration unknown instead of scanning it all. */
    long tail = 4 * 65307;
    long first = size > tail ? size - tail : 0;
    long end = size - 26; /* First excluded header position. */
    /* Each pass moves end to the start of the preceding window.
     * Stop once every possible final header position has been tried. */
    while (end > first) {
        long start = end - first > 4096 ? end - 4096 : first;
        size_t bytes = end - start + 26;
        /* Card removal must never turn leftover bytes into a length. */
        if (fseek(file, start, SEEK_SET) || fread(window, 1, bytes, file) != bytes) return 0;
        /* Walk candidate starts from right to left. Index zero is the
         * last check before fetching the previous window. */
        for (int i = end - start - 1; i >= 0; --i) {
            const unsigned char *h = window + i;
            /* Require an Ogg page of version zero, the end flag (4)
             * and the same recording. Skip unrelated compressed bytes. */
            if (memcmp(h, "OggS", 4) || h[4] || !(h[5] & 4) ||
                audio_little_word(h + 14) != serial) continue;
            /* Bytes 6..13 hold a low word followed by a high word.
             * The top bit marks a negative or unknown position. */
            if (h[13] & 128) return 0;
            return audio_little_word(h + 6) | ((uint64_t)audio_little_word(h + 10) << 32);
        }
        end = start;
    }
    /* A truncated recording may lack a final page. Keep the clock blank. */
    return 0;
}
```

</details>

### [`ogg_details`](../src/audio/track_info.c#L529)

The first music page after identification can contain several packets. Lengths 255, 12 and 90 put the first boundary at 267 bytes. For Vorbis, skip its seven-byte signature and give the remaining 260 bytes to the FLAC comment reader. OpusTags takes eight bytes, leaving 259. A missing artist leaves the normal fallback.

<details>
<summary>Read the full function</summary>

```c
static uint64_t ogg_details(TrackInfo *info, FILE *file, OggComments comments, SongCredits *extra) {
    /* OpusTags takes eight bytes. Vorbis uses type 3 plus six letters.
     * After either signature the FLAC comment reader can use the same
     * length-prefixed fields. Never read into a following video page. */
    unsigned char signature[8];
    int opus = info->format == AUDIO_OPUS;
    size_t prefix = opus ? 8 : 7;
    /* A missing or damaged comment leaves the filename visible. The
     * final audio page can still tell us how long the recording lasts. */
    if (comments.bytes >= prefix && fread(signature, 1, prefix, file) == prefix &&
        !memcmp(signature, opus ? "OpusTags" : "\3vorbis", prefix)) {
        read_credits(info, file, comments.bytes - prefix, extra);
    }
    /* For Opus, position 48,312 with a lead-in of 312 means exactly
     * one audible second. Guard against a missing or shorter end. */
    uint64_t end = ogg_length(file, comments.serial);
    return end > comments.skip ? end - comments.skip : 0;
}
```

</details>

### [`vorbis_open`](../src/modules/codecs/ogg.c#L250)

Select a song saved at 00:05. At 44.1 kHz the first wanted pair is 220,500. For Ogg, libvorbisfile finds that pair from the page positions and rejects a bookmark past the end. For Matroska, [movie_decode](matroska.md#movie_decode) counts overlap while reading packets. A bookmark beyond the end fails during that read.

<details>
<summary>Read the full function</summary>

```c
static int vorbis_open(const char *path, unsigned int second) {
    FILE *file = fopen(path, "rb");
    /* A missing file leaves both readers closed. */
    if (!file) return -1;
    /* The actual container chooses the reader. A partial Matroska open
     * still owns resources, so close them before returning an error. */
    if (matroska_candidate(file)) {
        int rate = movie_open(file, second);
        /* A rejected track can still own a file and setup data. */
        if (rate < 0) movie_close();
        /* Only a live decoder may service a later Read request. */
        else opened = 1;
        return rate;
    }
    /* Only a successful ov_open transfers ownership to libvorbisfile. */
    if (ov_open(file, &song, NULL, 0) < 0) {
        fclose(file);
        return -1;
    }
    opened = 1;
    vorbis_info *info = ov_info(&song, 0);
    /* Our one PSP channel expects two signed samples per pair and one
     * fixed rate. Refuse chained files before submitting any sound. */
    if (!info || ov_streams(&song) != 1 || info->channels != 2 ||
        (info->rate != 44100 && info->rate != 48000)) return -1;
    int rate = info->rate;
    ogg_int64_t total = ov_pcm_total(&song, 0);
    /* Widen before multiplying so even a damaged bookmark cannot wrap
     * around to an apparently valid position near the beginning. */
    ogg_int64_t skip = (ogg_int64_t)second * rate;
    /* A missing end position or an empty remainder cannot start a song. */
    if (total <= skip) return -1;
    /* A fresh open already starts at zero. A failed seek must never
     * make a track silently restart at the wrong time. */
    if (skip && ov_pcm_seek(&song, skip) < 0) return -1;
    remaining = total - skip;
    return rate;
}
```

</details>

### [`vorbis_read`](../src/modules/codecs/ogg.c#L299)

One bank holds 1,024 pairs or 4,096 bytes. If the first call gives 512 bytes, ask for up to 3,584 more in the same bank. A damaged packet returns an error so the player cannot mistake it for permission to advance.

<details>
<summary>Read the full function</summary>

```c
static int vorbis_read(int16_t *output) {
    /* Two 16-bit values occupy four bytes. The limit is at most 4,096
     * bytes, including when a long file has billions of pairs left. */
    int pairs = remaining < CODEC_PAIRS ? (int)remaining : CODEC_PAIRS;
    int bytes = 0;
    /* Each successful read shrinks the unfilled tail. With no pairs
     * left, skip the loop and report a normal end to the queue. */
    while (bytes < pairs * 4) {
        int stream = 0; /* Only the original stream, number zero, is valid. */
        /* Request little-endian (0), two-byte (2), signed (1)
         * samples. Those are the bytes the PSP speaker channel uses. */
        long got = ov_read(&song, (char *)output + bytes, pairs * 4 - bytes, 0, 2, 1, &stream);
        /* A hole, an early end or half a pair is a playback error.
         * Reporting zero here would skip to the next song by mistake. */
        if (got <= 0 || got % 4 || stream != 0) return -1;
        bytes += got;
    }
    remaining -= pairs;
    return pairs;
}
```

</details>

### [`vorbis_command`](../src/modules/codecs/ogg.c#L333)

Follow one press of Stop. After the last block drains, the worker calls Close. The command switches to this module's data, closes the stream once and restores the worker's global pointer before returning.

<details>
<summary>Read the full function</summary>

```c
static int vorbis_command(CodecCommand command, const char *path,
                          unsigned int second, int16_t *output) {
    void *previous; /* Keep the caller's register until this command ends. */
    __asm__ volatile("move %0, $gp\n\tla $gp, _gp" : "=r"(previous) : : "memory");
    int result = -1; /* A second open or a read without a song is invalid. */
    /* Never replace a file that the caller has yet to close. */
    if (command == CODEC_OPEN && !opened) {
        result = vorbis_open(path, second);
    } else if (command == CODEC_READ && opened) {
        /* Only a live track can fill a speaker bank. */
        result = movie ? movie_read(output) : vorbis_read(output);
    } else if (command == CODEC_CLOSE) {
        /* Exactly one reader owns the file. A rejected Open may
         * already have released everything, making Close a no-op. */
        if (movie) movie_close();
        /* An ordinary Ogg has no movie cursor but owns a libvorbisfile handle. */
        else if (opened) ov_clear(&song);
        opened = 0;
        result = 0;
    }
    __asm__ volatile("move $gp, %0" : : "r"(previous) : "memory");
    return result;
}
```

</details>

### [`module_start`](../src/modules/codecs/ogg.c#L367)

A compatible startup message points at a slot in the player. Filling that slot gives the worker a callable address. A missing slot or different version fails before the module creates a heap.

<details>
<summary>Read the full function</summary>

```c
int module_start(SceSize args, void *argp) {
    CodecLink *link = argp;
    /* A wrong size or version means we cannot trust the destination. */
    if (args != sizeof(*link) || !link || link->version != CODEC_VERSION || !link->entry) return 1;
    char *argv[] = {"ogg.prx", NULL}; /* The SDK expects a program name. */
    __libcglue_init(1, argv);
    *link->entry = vorbis_command;
    return 0;
}
```

</details>

### [`module_stop`](../src/modules/codecs/ogg.c#L387)

A paused file still owns decoder memory. Stop refuses to unload until Close releases that file. After the runtime returns its heap the PSP can unload the module.

<details>
<summary>Read the full function</summary>

```c
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* Refuse an early stop so the worker can still close the file. */
    if (opened) return 1;
    __libcglue_deinit();
    return 0;
}
```

</details>
