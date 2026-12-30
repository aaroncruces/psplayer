# Playing Opus in YAPMP

Open **Kaizin Formats → Opus**. Press × on Yoruwahonoka and then
Yuseiboushi. One filename ends in .opus and the other in .ogg. Both
carry Opus music, so both should show **OPUS**, **48k** and the chip
warning in Browse and Now Playing. Heikousen (MKA), Ao No Waltz (MKV)
and Shinkai (WebM) exercise the second reader. Only their sound plays. Move down from Shinkai
to Kotonoha. The badge changes from **48k** to **44.1k** because their
files record different source rates.

The chip means the CPU decodes the music. No FFmpeg library runs on the
PSP. The audio worker loads the same user module, `codecs/opus.prx`, from
both the installed package and the PSPLink build. Its 1 MiB private heap
exists only while that module is loaded. Close releases song data. The
module can stay for another Opus song. Switching to Vorbis releases it
before loading the Vorbis module. The [two OPUS images](theme-design.md)
use 20 × 10 pixels each on the existing 16 KiB sheet.

## From Cross to sound

A filename tells Browse which headers to check. It cannot tell .ogg
Vorbis from .ogg Opus. You can press × before the label appears, so the
audio worker checks its own file even when the file worker is busy.

```mermaid
flowchart TD
    A[Cross on a song] --> B[Read the container header]
    B -->|Unsupported or broken| C[Show playback error]
    B -->|Vorbis| D[Use ogg.prx]
    B -->|Opus| E[Load or reuse opus.prx]
    E -->|Ogg| F[libopusfile reads pages and decodes]
    E -->|Matroska or WebM| G[Skip other tracks and decode packets with libopus]
    F --> H[Fill next stereo buffer]
    G --> H
    H --> I[PSP plays 48,000 stereo pairs per second]
```

1. [Identify the file](playback-review.md#audio_format) and [probe its header](playback-review.md#audio_probe).
   Read [Ogg stream names](vorbis-playback.md#audio_ogg) or [Matroska track entries](matroska.md#music_track).
   Browse can now [publish a badge](005-file-worker.md#read_badges) and
   [choose its normal or selected artwork](003-now-playing.md#song_badges).
2. For Now Playing, [read the song details](003-now-playing.md#track_info_load).
   With Ogg, look for [OpusTags](vorbis-playback.md#ogg_details) and the
   [last audio page](vorbis-playback.md#ogg_length). The last position
   includes the encoder's lead-in. Subtract 312 pairs from 48,312 and the
   displayed duration is one second. An incomplete tag leaves the fallback title.
3. [Open the decoder](playback-review.md#decoder_open) and
   [load the selected module](playback-review.md#load_software). Follow
   [module startup](#module_start) to [the command handler](#opus_command).
   Ogg uses [libopusfile](https://opus-codec.org/docs/opusfile_api-0.12/group__stream__decoding.html).
   For Matroska, [read packets](matroska.md#matroska_packet) in order.
   A picture can be skipped by length. No video frame needs to fit in RAM.

## What happens to a bookmark?

Try 00:27. The first audible pair is 27 × 48,000 = 1,296,000 pairs
from the start. A file with 312 startup pairs must skip 1,296,312 raw
pairs. The Ogg library already accounts for those 312. For Matroska,
the reader skips earlier packets by length and decodes at least the
last 80 ms of history when available. This lets the decoder reconstruct
the sound before the first pair you hear. A long recording may take
longer to resume because the reader still visits earlier packet headers.

See [Ogg Opus timing](https://www.rfc-editor.org/rfc/rfc7845.html#section-4)
and [seeking](https://www.rfc-editor.org/rfc/rfc7845.html#section-4.6),
[Matroska codec mappings](https://www.matroska.org/technical/codec_specs.html)
and [CodecDelay and DiscardPadding](https://www.matroska.org/technical/elements.html).
The initial scope is a single mono or stereo Opus stream with standard
channel order, version 1 and mapping family zero. No chained Ogg files,
surround mapping, video playback or movie timeline synchronization.
The Matroska reader handles positive end padding within the last packet.
A movie's displayed duration can include video beyond the song.

## Checks

Run `bash scripts/ppsspp-test.sh --opus` after building, with opus-tools
available. The [test setup](003-playback-tests.md#opus) encodes a 44.1 kHz
WAV with opusenc, then copies those packets into Matroska. Both copies must
show 44.1k and still reserve a 48 kHz channel. The regular
EBOOT must show the two distinct labels on .ogg rows, load no decoder
while browsing, switch Opus → Vorbis → Opus, use both output buffers
and play a 440 Hz tone at the right speed. Pause before inspecting memory
so the next write cannot replace part of the buffer during the read.
A truncated file must produce no audio and the following MP3 must play.

**PC bookmark check.** For all five listening files the host decoder
produced exactly 1,296,000 fewer pairs when opened at 00:27 than at
zero. The remaining audio aligned with uninterrupted decoding. The
sample values can differ slightly as decoder history rebuilds. A saved
position beyond each song failed. This check used the source of the
reader with host libraries and address and undefined behavior sanitizers.

**Automated build and emulator.** The clean standalone package and both builds passed. PPSSPP passed the Opus test with the buffer paused for inspection, plus all four Vorbis runs. The earlier live read counted nine crossings on one 44.1 kHz Vorbis buffer instead of the expected ten or eleven.

### Direct 44.1 kHz source check

Choose **06 - Kotonoha 44100.opus**. Here 44100 in the filename
describes the FLAC supplied to the encoder. Both tabs should show
**44.1k**. The [badge reader](#audio_badge_rate) uses the input rate
saved by the encoder. Timing still uses 48,000 pairs per second.
Using 44,100 for timing here would stretch the displayed duration from
04:42 to 05:07. The filename plays no part in either calculation. See the [Opus input rate field](https://www.rfc-editor.org/rfc/rfc7845.html#section-5.1).

The first five test files went through a 48 kHz conversion before
encoding. A separate emulator test used a tone with a manually set input
rate field. Neither checked a 44.1 kHz file fed directly to the encoder.
For this sixth track, use the local test collection and Xiph's opus-tools.

```sh
mkdir -p tmp/opus
source_file='tests/fixtures/formats/FLAC 44100/11 - Kotonoha.flac'
ffprobe -v error -show_entries stream=sample_rate,channels,duration "$source_file"
opusenc --bitrate 128 "$source_file" tmp/opus/kotonoha.opus
opusinfo tmp/opus/kotonoha.opus
```

**File check.** The stereo source lasts 282.172 seconds at 44,100 Hz.
opusenc 0.2 recorded that rate without a header edit. opusinfo reported
44,100 Hz and 4m:42.172s. In this file, bytes 12 through 15 of OpusHead
are `44 AC 00 00` in hexadecimal. The low byte comes first, so the value
is 68 + 172 × 256 = 44,100. The [reader](vorbis-playback.md#audio_ogg)
uses the 48,000 Hz playback clock for timing.

**Emulator check.** The standalone EBOOT in PPSSPP showed the title,
artist, album, artwork, chip and 44.1k OPUS badges. It reached Finished at
04:42. The audio log contained 13,226 full blocks and 833 pairs in the
last block. That gives 13,226 × 1,024 + 833 = 13,544,257 stereo pairs.
Divide by 48,000 to get 282.172 seconds, matching the source.
The check masked the moving progress strip during playback and verified the final time separately.

**PSP-3000 direct encode.** The file read back from the Memory Stick
matched the local file byte for byte. The listener heard Kotonoha and
caught the old 48k badge. That version used the output clock for the
label. The listener approved the corrected badges on the PSP-3000
after comparing Kotonoha and Shinkai. The corrected standalone build
was checked in PPSSPP.

**Missing rate check.** A separate emulator run zeroed the source field
of a test tone and recalculated the Ogg page checksum. The Ogg, MKV and
WebM files still played. Both screens kept OPUS and the chip and left
the rate space empty. Classic has drawings for 44.1 and 48 kHz only.
Other recorded rates also leave that space empty.

**PSP-3000 listening check.** The listener reported good sound with the
five-song Opus folder in the regular PSPLink player. The standalone
Game menu launch and restoring an Opus bookmark on hardware still need
a separate test.

## Functions

### [`audio_badge_rate`](../src/audio/audio_format.c#L39)

Compare Kotonoha with Shinkai. Both songs play at 48,000 pairs per second.
Kotonoha's OpusHead says 44,100, so both tabs choose 44.1k. Shinkai's
says 48,000, so it gets 48k. If the encoder wrote zero, the file hasn't
told us its source rate. Return zero and leave only the rate blank.
A Vorbis file has a single rate for both jobs.

<details>
<summary>Read the full function</summary>

```c
unsigned int audio_badge_rate(AudioHeader header) {
    /* Falling back to 48k for an unknown Opus source would invent a label. */
    return header.codec == AUDIO_OPUS ? header.opus_input_rate : header.rate;
}
```

</details>

### [`opus_setup`](../src/audio/matroska.c#L312)

Move the same one-channel Opus packets into Matroska. Byte 9 in the
private OpusHead still indicates one channel. Save that flag before
the local array disappears. An invalid mapping returns an empty header.

Try a CodecDelay of 6,500,000 nanoseconds. Multiplying by 48 and dividing by a million gives 312 pairs to omit. OpusHead can describe those same pairs. Use one value to avoid losing the first 6.5 ms twice. A six-channel track fails here before it can get a stereo badge.
For a valid track, keep bytes 12 through 15 separately. They describe
the input to the encoder even when no playback cursor was requested.

<details>
<summary>Read the full function</summary>

```c
static AudioHeader opus_setup(FILE *file, MkvRange data, uint64_t delay, MatroskaStream *stream) {
    unsigned char head[19]; /* Mapping family zero needs no channel table. */
    /* Check the full signature, version and mono/stereo layout before
     * using offsets in a header supplied by a music file. */
    if (data.end - data.next != sizeof(head) || fseek(file, data.next, SEEK_SET) ||
        fread(head, 1, sizeof(head), file) != sizeof(head) || memcmp(head, "OpusHead", 8) ||
        head[8] != 1 || (head[9] != 1 && head[9] != 2) || head[18]) return (AudioHeader){0};
    /* Bound the conversion by the largest lead-in OpusHead can describe.
     * 65,535 pairs at 48 kHz last 1,365,312,500 ns. Adding half the
     * divisor rounds the conversion back to the nearest pair. */
    if (delay > 1365312500) return (AudioHeader){0};
    /* Browse needs the rate and channel count. The decoder also needs the
     * signed gain and delay before it submits the first output buffer. */
    if (stream) {
        stream->skip = delay ? (delay * 48 + 500000) / 1000000 : head[10] | (head[11] << 8);
        stream->gain = (int16_t)(head[16] | (head[17] << 8));
    }
    /* OpusHead keeps the low byte first even inside Matroska. Read all
     * four bytes so a large rate cannot look like 44,100 after truncation.
     * The unsigned cast keeps the highest bit safe during the shift. */
    unsigned int input = head[12] | head[13] << 8 | head[14] << 16 | (uint32_t)head[15] << 24;
    /* As in Ogg, byte 9 counts the recorded channels. The same
     * mono Opus song keeps its label when moved into WebM. */
    return (AudioHeader){48000, 0, AUDIO_OPUS, input, head[9] == 1};
}
```

</details>

### [`opus_close_song`](../src/modules/codecs/opus.c#L61)

Imagine a failed Matroska open. The file belongs to the movie record, but the decoder may still be missing. Free only the pieces that exist. Clearing the pointer makes another Close harmless and lets the next song open.

<details>
<summary>Read the full function</summary>

```c
static void opus_close_song(void) {
    /* libopusfile owns both the Ogg decoder and its opened file. */
    if (ogg) op_free(ogg);
    ogg = NULL;
    /* An Ogg song never allocates the Matroska packet area. */
    if (!movie) return;
    /* Header rejection happens before a decoder exists. */
    if (movie->decoder) opus_decoder_destroy(movie->decoder);
    fclose(movie->file);
    free(movie);
    movie = NULL;
}
```

</details>

### [`opus_open_song`](../src/modules/codecs/opus.c#L85)

Try a bookmark at 00:05 in an Ogg song. Ask the library for pair 240,000. A file with only 200,000 audible pairs cannot satisfy that request. The command handler closes it without starting the clock at the wrong time. For Matroska the first read does the skipping.

<details>
<summary>Read the full function</summary>

```c
static int opus_open_song(const char *path, unsigned int second) {
    FILE *file = fopen(path, "rb");
    /* A removed song owns no resources and cannot start the speaker. */
    if (!file) return -1;
    uint64_t target = (uint64_t)second * OPUS_RATE;
    /* Matroska stores complete packets. The cursor survives until Close. */
    if (matroska_candidate(file)) {
        movie = calloc(1, sizeof(*movie));
        /* No owner exists to close the file if allocation failed. */
        if (!movie) {
            fclose(file);
            return -1;
        }
        movie->file = file;
        AudioHeader music = matroska_header(file, NULL, &movie->stream);
        /* A file replaced since Browse may now hold a different codec. */
        if (music.codec != AUDIO_OPUS || music.rate != OPUS_RATE) return -1;
        int error;
        movie->decoder = opus_decoder_create(OPUS_RATE, 2, &error);
        /* Both mono and stereo input use the same stereo speaker banks.
         * A failed decoder cannot accept the track's gain setting. */
        if (!movie->decoder || error != OPUS_OK ||
            opus_decoder_ctl(movie->decoder, OPUS_SET_GAIN(movie->stream.gain)) != OPUS_OK) return -1;
        movie->skip = target + movie->stream.skip;
        return OPUS_RATE;
    }
    /* libopusfile opens and keeps its own seekable file. Release the
     * short-lived probe first. Chained recordings need another clock. */
    fclose(file);
    ogg = op_open_file(path, NULL);
    /* Do not accept a non-Opus file or seek to an empty remainder. */
    if (!ogg || op_link_count(ogg) != 1 || op_pcm_total(ogg, 0) <= (int64_t)target) return -1;
    const OpusHead *head = op_head(ogg, 0);
    /* Support simple mono/stereo routing only, as in the badge probe. */
    if (!head || head->mapping_family || head->channel_count > 2) return -1;
    /* A fresh open is already at zero. A failed seek must never restart
     * a song at zero under a clock that says something else. */
    if (target && op_pcm_seek(ogg, target) < 0) return -1;
    return OPUS_RATE;
}
```

</details>

### [`opus_next_packet`](../src/modules/codecs/opus.c#L136)

Take a 960-pair packet with 312 startup pairs to drop. The unread range becomes [312, 960), leaving 648 pairs for the first speaker buffer. At a bookmark far from the start we can count earlier packets without decoding them. A truncated packet produces an error so a damaged album cannot race to the next song.

<details>
<summary>Read the full function</summary>

```c
static int opus_next_packet(void) {
    /* One pass consumes a packet. Stop at audible music, a broken
     * packet, or the end of the chosen audio stream. */
    for (;;) {
        int bytes = matroska_packet(movie->file, &movie->stream, movie->packet);
        /* Ending before a bookmark is a failed seek, never a request
         * to continue with the following song. */
        if (bytes <= 0) return movie->skip ? -1 : bytes;
        int pairs = opus_packet_get_nb_samples(movie->packet, bytes, OPUS_RATE);
        /* Refuse impossible lengths before indexing the sample array. */
        if (pairs <= 0 || pairs > PACKET_PAIRS) return -1;
        /* Padding belongs only to the last packet in a grouped block. */
        unsigned int trim = movie->stream.index == movie->stream.count ? movie->stream.trim : 0;
        /* A field longer than this packet cannot be applied safely. */
        if (trim > (unsigned int)pairs) return -1;
        int audible = pairs - (int)trim;
        /* Keep 3,840 pairs of history immediately before a bookmark.
         * Earlier packets affect only the remaining distance. */
        if (movie->skip >= (uint64_t)audible + OPUS_RATE * 80 / 1000) {
            movie->skip -= audible;
            continue;
        }
        /* Zero requests ordinary decoding, without packet loss recovery.
         * A short decode would make the next bookmark inaccurate. */
        if (opus_decode(movie->decoder, movie->packet, bytes, movie->decoded,
                        PACKET_PAIRS, 0) != pairs) return -1;
        /* A whole packet may be startup or seek history. Keep decoding
         * until at least one sample belongs in the speaker buffer. */
        if (movie->skip >= (uint64_t)audible) {
            movie->skip -= audible;
            continue;
        }
        movie->next = (int)movie->skip;
        movie->count = audible;
        movie->skip = 0;
        return 1;
    }
}
```

</details>

### [`opus_read_song`](../src/modules/codecs/opus.c#L185)

Start with a full 960-pair packet after the lead-in. To fill a 1,024-pair bank take 64 more from the next packet. A second 960-pair packet now has 896 pairs left. Copy those first on the next call. Dropping them would cut a piece from every block of music.

<details>
<summary>Read the full function</summary>

```c
static int opus_read_song(int16_t *output) {
    int filled = 0;
    /* Each successful pass consumes samples and shrinks the empty tail. */
    while (filled < CODEC_PAIRS) {
        int room = CODEC_PAIRS - filled;
        /* Ogg owns its leftover samples and converts mono to stereo. */
        if (ogg) {
            int got = op_read_stereo(ogg, output + 2 * filled, 2 * room);
            /* A hole is a playback error. Only zero means a clean end. */
            if (got <= 0) return got < 0 ? -1 : filled;
            filled += got;
        } else {
            /* Refill only when even the last pair was already copied. */
            if (movie->next == movie->count) {
                int result = opus_next_packet();
                /* Preserve a partial final bank but never mask damage. */
                if (result <= 0) return result < 0 ? -1 : filled;
            }
            int take = movie->count - movie->next;
            /* Leave the unused part of a long packet for the next bank. */
            if (take > room) take = room;
            memcpy(output + 2 * filled, movie->decoded + 2 * movie->next,
                   2 * take * sizeof(*output));
            movie->next += take;
            filled += take;
        }
    }
    return filled;
}
```

</details>

### [`opus_command`](../src/modules/codecs/opus.c#L227)

Read the Open and Close paths together. The worker calls into separately loaded code, so save the player's global pointer before using this module's data and restore it on every path. A failed Open calls Close here, leaving the next attempt a clean start.

<details>
<summary>Read the full function</summary>

```c
static int opus_command(CodecCommand command, const char *path,
                        unsigned int second, int16_t *output) {
    void *previous;
    __asm__ volatile("move %0, $gp\n\tla $gp, _gp" : "=r"(previous) : : "memory");
    int result = -1; /* Reject a second Open or Read before Open. */
    /* A paused song still owns its decoder. Close it before replacing it. */
    if (command == CODEC_OPEN && !ogg && !movie) {
        result = opus_open_song(path, second);
        /* Release partial startup state even if the caller retries. */
        if (result < 0) opus_close_song();
    } else if (command == CODEC_READ && (ogg || movie)) {
        /* A live reader can safely fill the borrowed buffer. */
        result = opus_read_song(output);
    } else if (command == CODEC_CLOSE) {
        /* A second Close after a rejected file is harmless. */
        opus_close_song();
        result = 0;
    }
    __asm__ volatile("move $gp, %0" : : "r"(previous) : "memory");
    return result;
}
```

</details>

### [`module_start`](../src/modules/codecs/opus.c#L259)

The player offers a place to write a function address. Check that both sides agree on the size and version of that message before creating the private C runtime. A bad message leaves the address untouched.

<details>
<summary>Read the full function</summary>

```c
int module_start(SceSize args, void *argp) {
    CodecLink *link = argp;
    /* A wrong size or version means we cannot trust the destination. */
    if (args != sizeof(*link) || !link || link->version != CODEC_VERSION || !link->entry) return 1;
    char *argv[] = {"opus.prx", NULL}; /* The SDK expects a program name. */
    __libcglue_init(1, argv);
    *link->entry = opus_command;
    return 0;
}
```

</details>

### [`module_stop`](../src/modules/codecs/opus.c#L279)

Pause keeps an open song so × can continue from the same pair. Refuse to stop then. Once the worker has closed the file the runtime can give the heap back to the PSP.

<details>
<summary>Read the full function</summary>

```c
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* Refuse an early stop so the worker can still close the file. */
    if (ogg || movie) return 1;
    __libcglue_deinit();
    return 0;
}
```

</details>
