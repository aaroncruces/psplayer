# MP3, FLAC and WAV playback

Start with [Now Playing](003-now-playing.md) to trace a button press or
[the queue](002-folder-playback.md) to trace a file selection. Both enter
the player through `mp3_play`. Expand one function at a time below.

When you press Cross, main asks the PSP to run the music code separately.
That separate sequence of instructions is the audio thread. It can wait
for the speakers to finish a piece of sound while main keeps reading the
buttons. When you pause, the audio thread sleeps with its place in the
song saved.

## One output path

Follow [the six comparisons](007-formats.md) from an extension to the
output channel. For FLAC, try tracing where pair 4,097 goes when a
4,608-pair frame is larger than an output block. Numbering from one,
it becomes the first pair of the next block.

```mermaid
flowchart LR
    Open[decoder_open] --> Type{audio_format}
    Type -->|MP3| Native[sceMp3]
    Type -->|FLAC| Unpack[libFLAC on CPU]
    Type -->|WAV| Direct[Read PCM from data]
    Unpack --> Mix[pcm_read]
    Direct --> Mix
    Native --> Read[decoder_read]
    Mix --> Read
    Read --> Submit[audio_output_write]
    Submit --> Close[Drain before decoder_close]
```

## Why an MP3 can stop without finishing

A decoder can say it has no more sound while most of the song is still
on the Memory Stick. The old worker treated even three blocks followed by
that answer as a successful end. Three blocks × 1,152 pairs ÷ 44,100
pairs per second gives about 78 milliseconds. The clock still shows
00:00 and the queue immediately tries the next song.

The file worker owns browsing. It cannot close a stream the audio worker
may still be reading. Open another album during a song and the player
keeps the current sound. Selecting a new track asks the old worker to
stop, then waits for its cleanup before starting the new worker.

```mermaid
flowchart TD
    End[MP3 decoder reports an end] --> Bytes{Last byte accepted?}
    Bytes -->|Yes| Normal[Drain and finish if sound was submitted]
    Bytes -->|No| Cleanup[Drain channel and close track]
    Cleanup --> Ready{Ordinary first attempt under one second?}
    Ready -->|No| Stay[Report failure and keep current row]
    Ready -->|Yes| Cancel{Stop or new selection?}
    Cancel -->|Yes| Retire[Retire the old worker]
    Cancel -->|No| Retry[Reopen this file once]
```

The guard checks delivered bytes. It cannot detect every damaged stream
when all the bytes fit in the initial buffer. A firmware call that never
returns also cannot reach cleanup. See the [PSP and injected-failure
checks](003-playback-tests.md#early-mp3-ends).

## Native MP3 audio

```mermaid
flowchart LR
    song["MP3 file"] -->|"refill"| ring["16 KiB compressed input"]
    ring --> codec["PSP MP3 decoder"]
    codec --> pcm["9 KiB decoded audio capacity"]
    pcm -->|"one block at a time"| channel["PSP stereo output"]
    channel -->|"frames submitted"| time["Elapsed seconds"]
```

In [decoder_open](#decoder_open) follow the two arrays in the setup
record. A full decoded block holds 1,152 left and right pairs. In
[decoder_read](#decoder_read) follow the address of that block to
[audio_output_write](#audio_output_write). The player counts each
pair once after successful submission. At 44,100 pairs per second,
one full block represents about 26 milliseconds of music.

Take a song recorded at 44,100 stereo frames per second. Each frame is a
left and right sample taken at the same instant. Each sample uses two
bytes, so a block of 1,152 frames occupies 4,608 bytes and lasts about
26 milliseconds.

[decoder_read](#decoder_read) asks the PSP to turn compressed MP3 bytes
into those samples. It returns a frame count and gives
[output_track](#output_track) the address of the first sample.
[audio_output_write](#audio_output_write) gives the same address to the
PSP sound system. Only the address changes hands. The 4,608 bytes stay
where the decoder wrote them.

The [PSPSDK MP3 interface](https://pspdev.github.io/pspsdk/pspmp3_8h.html)
exposes the firmware streaming decoder. On PSP, [sceMp3](https://www.ppsspp.org/docs/development/ppsspp-internals/mp3/)
uses the audio codec service backed by the [Media Engine](https://www.ppsspp.org/docs/development/ppsspp-internals/media-engine/).
PPSSPP emulates these calls. If the firmware cannot initialize a track,
the player reports the existing playback error. There is no software
decoder bundled in the app.

The decoder sets aside 16 KiB for incoming MP3 data. It reuses that
space from the beginning as the song plays. It also reserves 9 KiB for
decoded samples, enough for two of the blocks above. Both arrays start
at addresses divisible by 64. Only the current sound thread uses them.

## Starting a track

The PSP lets two threads share a set of on/off signals called an
[event flag](https://pspdev.github.io/pspsdk/pspthreadman_8h.html).
Each signal gets its own bit, so several can be on together.

| Signal | Who sets it | What it means |
| --- | --- | --- |
| RUN (1) | Main | Play another block. Pause turns this off. |
| STOP (2) | Main | Leave the playback loop, even while paused. |
| STARTED (4) | Audio | The PSP has accepted the first block. |
| FINISHED (8) | Audio | The song ended normally and the decoder has closed. |
| FAILED (16) | Audio | Playback failed or was interrupted. |

If the listener skips from A to B and then to C while A is still
closing, main keeps just C's name. It knows it asked A to stop, so it
does not mistake A's final message for a reason to advance again.
A final Stop cancels the waiting start while keeping the selection for
replay.

For the emulator's side of this exchange, follow how PPSSPP
[keeps some signals while clearing others](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceKernelEventFlag.cpp)
and [copies the filename when the thread starts](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceKernelThread.cpp).

### [`mp3_play`](../src/audio/mp3_player.c#L444)

A path like demo/track.mp3 depends on which directory we start from. A new
PSP thread does not inherit that directory. Resolve the name here while main
still knows it. If another song is closing, leave the full name for
mp3_update() to start later.

<details>
<summary>Read the full function</summary>

```c
void mp3_play(const char *file, unsigned int second) {
    mp3_stop();
    /* Keep the offset paired with the newest path while an earlier
     * song closes. The decoder accepts less than one day of samples. */
    requested_second = second < 86400 ? second : 0;
    /* Invalid requests also supersede the old track. Leave Error visible
     * and reserve space for the trailing zero on every successful copy. */
    state = PLAYBACK_ERROR;
    /* Check for NULL first. The length must leave room for the terminating
     * zero or the worker could read past the path. */
    if (!file || strlen(file) >= sizeof(path)) return;
    /* The new thread has no working directory. A device path already
     * includes its prefix, while a relative name needs the folder where
     * main started. */
    if (strchr(file, ':')) {
        strcpy(path, file);
    } else {
        /* Relative names need the directory prefix from this thread. Build it
         * in the same buffer that the kernel later copies.
         * An unknown working directory makes a relative filename
         * ambiguous. Keep the failed request from reaching the worker. */
        if (!getcwd(path, sizeof(path))) return;
        /* Count the letters in the folder we just found. We may need a
         * slash before the filename, and we always need a final zero. */
        size_t used = strlen(path);
        /* Leave space for a separator and the final zero. Check used
         * before looking at the preceding character. */
        if (!used || used + 1 + strlen(file) >= sizeof(path)) return;
        /* Add exactly one separator. Increment used only when we actually
         * stored a slash. */
        if (path[used - 1] != '/') path[used++] = '/';
        strcpy(path + used, file);
    }
    /* A retiring worker still owns the codec. Leave the replacement in
     * Loading for mp3_update, otherwise start immediately. */
    if (retiring) state = PLAYBACK_LOADING;
    /* No previous owner remains. Hand the path to the kernel immediately. */
    else start_worker();
}
```

</details>

### [`start_worker`](../src/audio/mp3_player.c#L303)

First we need a way to exchange signals with the new thread. Then we ask the
PSP for a thread and finally tell it to start. These are three separate
operations that can fail. For instance, if creating the thread fails, we
still have to give back the place we made for its signals.

<details>
<summary>Read the full function</summary>

```c
static void start_worker(void) {
    /* Start with Error so that any early return tells the screen setup
     * failed. Create fresh signals with just RUN set. WAITMULTIPLE lets
     * the audio thread wait for permission while main checks for a reply. */
    state = PLAYBACK_ERROR;
    events = sceKernelCreateEventFlag("psplayer_audio", PSP_EVENT_WAITMULTIPLE,
                                      AUDIO_RUN, NULL);
    /* Without a shared event object the main thread could never stop the thread.
     * Abort before creating it. */
    if (events < 0) return;

    /* 0x18 is 24 written in hexadecimal. The PSP gives this thread
     * priority over the main thread at 32 because delays can leave a gap
     * in the sound. The 32 KiB is private working space for function
     * calls and the copy of the path. */
    worker = sceKernelCreateThread("psplayer_audio", audio_thread, 0x18,
                                    32 * 1024, PSP_THREAD_ATTR_USER, NULL);
    /* Thread creation failed after allocating the event. Delete that lone
     * resource and keep the error state. */
    if (worker < 0) {
        sceKernelDeleteEventFlag(events);
        return;
    }
    /* Seed the new worker only after the previous one has retired. */
    atomic_store_explicit(&seconds, requested_second, memory_order_relaxed);
    /* strlen counts letters up to the final zero. Add one so the PSP
     * copies that zero too and the new thread knows where the path ends.
     * A failed start still leaves a thread ID for us to release. */
    if (sceKernelStartThread(worker, strlen(path) + 1, path) < 0) {
        /* A never-started thread is dormant and still owns an ID. */
        collect_worker();
        return;
    }
    /* Only the main thread sets state. Even a fast completion waits in the flag. */
    state = PLAYBACK_LOADING;
}
```

</details>

### [`recover_position`](../src/audio/mp3_player.c#L185)

If a mid-song open fails, open from the beginning once and silently count decoded samples. At 00:25 and 44.1 kHz the first audible packet follows 1,102,500 sample pairs, rounded up to a block boundary. Stop is checked every block. A failed retry leaves the bookmark available.

<details>
<summary>Read the full function</summary>

```c
static int recover_position(const char *file, unsigned int second) {
    /* Passing zero bypasses the packet search and its warm-up completely.
     * Keep the real target separate for counting the discarded samples. */
    unsigned int beginning = 0;
    int rate = decoder_open(file, &beginning, wait_for_playback);
    /* A failed ordinary open already released its resources. */
    if (rate <= 0) return -1;

    /* At 48 kHz even 86,399 seconds fits in an unsigned 32-bit count.
     * Each read removes a block from the distance left to travel. */
    unsigned int left = second * rate;
    while (left) {
        /* Stop, Next and exit must all release the decoder promptly.
         * No pointer to the discarded samples outlives this turn. */
        int16_t *discard;
        int count = wait_for_playback() ? decoder_read(&discard) : -1;
        /* A cancellation, decoder error or early end cannot be counted
         * as a successful resume. Give back the stream before returning. */
        if (count <= 0) {
            decoder_close();
            return -1;
        }
        /* The target usually falls inside a block. Clamp to zero so
         * subtracting 1,152 from 36 cannot wrap to a huge unsigned value. */
        left = (unsigned int)count >= left ? 0 : left - count;
    }
    /* The next decoded block is the first one the speakers should hear. */
    return rate;
}
```

</details>

### [`audio_thread`](../src/audio/mp3_player.c#L228)

A normal start has at most two attempts inside one worker. After a failed seek the existing bookmark recovery is the only fallback. Queue notification happens once, after the final result.

The PSP starts here with a copy of the filename. If you press Next while
this song is still opening, the new filename cannot overwrite the copy we
are using. On the way out we close the song before telling main that it may
start another one.

<details>
<summary>Read the full function</summary>

```c
static int audio_thread(SceSize args, void *argp) {
    /* Default to failure. If Stop arrived before this thread even
     * started, we can skip opening the file and let main discard the
     * result. */
    int result = -1;
    /* A missing argument means there is no valid filename to open. */
    if (args) {
        /* Main seeds the clock before starting this worker. The next
         * worker cannot change it until this one releases the decoder. */
        unsigned int second = atomic_load_explicit(&seconds, memory_order_relaxed);
        /* An ordinary start gets one retry. A bookmark already has
         * its own recovery path, so never stack another restart on it.
         * Check Stop before each attempt, including after cleanup. */
        int attempts = second ? 1 : 2;
        /* Each pass consumes an attempt. Stop cancels any remaining one. */
        for (int i = 0; i < attempts && wait_for_playback(); ++i) {
            int rate = decoder_open(argp, &second, wait_for_playback);
            /* An unsuccessful seek closed everything. Reopen at the
             * beginning and quietly decode up to the saved time. */
            if (rate < 0 && second && wait_for_playback()) {
                rate = recover_position(argp, second);
            }
            /* Only a successful open owns a stream. Drain output and
             * close the old file, handle and pool before starting over. */
            if (rate > 0) {
                result = output_track(rate, second);
                decoder_close();
            } else {
                /* Setup already cleaned up. Preserve its reason for failing. */
                result = rate;
            }
            /* A normal end, cancellation or permanent error is final.
             * Two early failures also end the loop with a nonzero result,
             * so main stays on the same row instead of skipping the album. */
            if (result != DECODER_RETRY) break;
        }
    }
    /* Signal only after releasing the stream. Main discards this event
     * if it has already asked for Stop or selected a replacement. */
    sceKernelSetEventFlag(events, result == 0 ? AUDIO_FINISHED : AUDIO_FAILED);
    /* This zero reports that the thread itself ended. The event bits above
     * carry the separate playback outcome. */
    return 0;
}
```

</details>

## Reading an MP3

### [`audio_format`](../src/audio/audio_format.c#L25)

Try Live.02.FLAC. Starting at the final dot keeps the earlier period in the title and chooses the FLAC reader regardless of letter case.

<details>
<summary>Read the full function</summary>

```c
AudioFormat audio_format(const char *path) {
    const char *dot = strrchr(path, '.');
    /* Without an extension none of our three readers has a claim. */
    if (!dot) return AUDIO_UNKNOWN;
    /* A zero comparison means the entire suffix matched, including its end. */
    if (!strcasecmp(dot, ".mp3")) return AUDIO_MP3;
    /* A FLAC needs decompression on the CPU. */
    if (!strcasecmp(dot, ".flac")) return AUDIO_FLAC;
    /* WAV still needs a check that its contents are plain stereo samples. */
    if (!strcasecmp(dot, ".wav")) return AUDIO_WAV;
    /* Leave pictures and other files out of the queue. */
    return AUDIO_UNKNOWN;
}
```

</details>

### [`audio_little_word`](../src/audio/audio_format.c#L48)

The first byte contributes units, the next multiples of 256. Reading bytes individually also works at addresses where a PSP word load would be misaligned.

<details>
<summary>Read the full function</summary>

```c
unsigned int audio_little_word(const unsigned char *p) {
    return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}
```

</details>

### [`wave_header`](../src/audio/audio_format.c#L62)

Follow the LIST after fmt. Its size and a possible extra pad byte move the cursor to data. Only data contributes to the duration.

<details>
<summary>Read the full function</summary>

```c
static AudioHeader wave_header(FILE *file) {
    /* Reuse the scratch bytes for the file signature, then each section.
     * [0,12) RIFF header | [12,20) section name + size | payload | pad */
    unsigned char b[16];
    AudioHeader empty = {0};
    /* The RIFF size includes the four letters WAVE. Check before subtracting. */
    if (fread(b, 1, 12, file) != 12 || memcmp(b, "RIFF", 4) ||
        memcmp(b + 8, "WAVE", 4) || audio_little_word(b + 4) < 4) return empty;
    unsigned int left = audio_little_word(b + 4) - 4, rate = 0;
    /* Each section consumes at least eight bytes. Limit even an album
     * full of empty sections to 128 reads of section headers per song. */
    for (int i = 0; i < 128 && left >= 8; ++i) {
        /* A short header cannot tell us where the next section starts. */
        if (fread(b, 1, 8, file) != 8) return empty;
        unsigned int size = audio_little_word(b + 4);
        left -= 8;
        /* Odd payloads have a pad byte. Check room before rounding up. */
        if (size > left || (size == left && (size & 1))) return empty;
        unsigned int skip = size + (size & 1);
        left -= skip;
        /* data must follow a valid fmt. Four bytes make one stereo pair. */
        if (!memcmp(b, "data", 4)) {
            /* A fraction of a pair means we cannot play the section as given. */
            if (!rate || !size || size % 4) return empty;
            /* Stop before the payload. Trailing tags never count as samples. */
            return (AudioHeader){rate, size / 4};
        }
        /* The first 16 format bytes describe how to interpret each pair. */
        if (!memcmp(b, "fmt ", 4)) {
            /* 01 00 is integer PCM, 02 00 is stereo. Check the pair size
             * and 16 bits per channel before accepting the file's speed. */
            if (size < 16 || fread(b, 1, 16, file) != 16 ||
                audio_little_word(b) != 0x00020001 || audio_little_word(b + 12) != 0x00100004) return empty;
            rate = audio_little_word(b + 4);
            /* Stay within the two rates this playback path supports. */
            if (rate != 44100 && rate != 48000) return empty;
            skip -= 16;
        }
        /* A PSP seek takes a signed offset. Reject huge skips and stop
         * on a failed seek instead of treating labels as the next header. */
        if (skip > INT32_MAX || (skip && fseek(file, skip, SEEK_CUR))) return empty;
    }
    /* Running out of sections without finding sound leaves the badge blank. */
    return empty;
}
```

</details>

### [`audio_probe`](../src/audio/audio_format.c#L119)

A folder needs a speed badge before playback. Inspect a single header on the file thread, leaving a missing or damaged rate blank.

<details>
<summary>Read the full function</summary>

```c
AudioHeader audio_probe(FILE *file, AudioFormat format) {
    /* WAV has a variable number of sections before its audio. */
    if (format == AUDIO_WAV) return wave_header(file);
    unsigned char h[26];
    AudioHeader empty = {0};
    /* FLAC packs speed and sample count into a shared eight-byte field. */
    if (format == AUDIO_FLAC) {
        /* Check the first block type and mandatory 34-byte payload size. */
        if (fread(h, 1, 26, file) != 26 || memcmp(h, "fLaC", 4) ||
            (h[4] & 127) || h[5] || h[6] || h[7] != 34) return empty;
        /* Bytes [18,26) hold 20 rate bits, 8 channel/depth bits and
         * 36 count bits. Start with four count bits then append four bytes. */
        unsigned int rate = h[18] << 12 | h[19] << 4 | h[20] >> 4;
        unsigned long long count = h[21] & 15;
        /* Each byte contributes eight more bits, ending just before the MD5. */
        for (int i = 22; i < 26; ++i) count = count << 8 | h[i];
        return (AudioHeader){rate, count};
    }
    /* Ten bytes are enough for the optional MP3 tag header. */
    if (format != AUDIO_MP3 || fread(h, 1, 10, file) != 10) return empty;
    /* An untagged file already has the first audio header in h. */
    if (!memcmp(h, "ID3", 3)) {
        unsigned int skip = 0;
        /* Append seven bits per size byte, from byte six through nine. */
        for (int i = 6; i < 10; ++i) {
            /* ID3 reserves the high bit. A set bit makes the offset unsafe. */
            if (h[i] & 128) return empty;
            skip = skip << 7 | h[i];
        }
        /* ID3v2.4 can add a ten-byte footer after the stated payload. */
        if (h[3] == 4 && (h[5] & 16)) skip += 10;
        /* A failed jump or missing packet leaves no reliable rate. */
        if (fseek(file, skip, SEEK_CUR) || fread(h, 1, 4, file) != 4) return empty;
    }
    /* Require MPEG-1 Layer III. The last bit only signals a checksum. */
    if (h[0] != 255 || (h[1] & 254) != 250) return empty;
    /* Bits 3 and 2 select the rate. Index three is reserved. */
    static const unsigned int rates[] = {44100, 48000, 32000, 0};
    return (AudioHeader){rates[(h[2] >> 2) & 3], 0};
}
```

</details>

### [`flac_header`](../src/audio/pcm_reader.c#L46)

Check the depth and channel count before accepting any sound. A 24-bit file would overflow our 16-bit samples, so the rate stays zero and setup fails.

<details>
<summary>Read the full function</summary>

```c
static void flac_header(const FLAC__StreamDecoder *decoder, const FLAC__StreamMetadata *block,
                        void *context) {
    (void)decoder;
    (void)context;
    /* Other tags, including pictures, cannot change the playback format. */
    if (block->type != FLAC__METADATA_TYPE_STREAMINFO) return;
    const FLAC__StreamMetadata_StreamInfo *info = &block->data.stream_info;
    /* Leaving rate at zero makes pcm_open reject unsupported recordings. */
    if (info->channels != 2 || info->bits_per_sample != 16 ||
        info->max_blocksize > MAX_PAIRS) return;
    rate = info->sample_rate;
    remaining = info->total_samples;
    known_length = remaining != 0;
}
```

</details>

### [`flac_frame`](../src/audio/pcm_reader.c#L73)

libFLAC gives us a left array and a right array. Pair three becomes elements six and seven in the one array the PSP expects.

<details>
<summary>Read the full function</summary>

```c
static FLAC__StreamDecoderWriteStatus flac_frame(const FLAC__StreamDecoder *decoder,
        const FLAC__Frame *frame, const FLAC__int32 * const channels[], void *context) {
    (void)decoder;
    (void)context;
    const FLAC__FrameHeader *h = &frame->header;
    /* Check each actual frame too. A bad file could contradict its header. */
    if (h->channels != 2 || h->bits_per_sample != 16 || h->sample_rate != rate ||
        !h->blocksize || h->blocksize > MAX_PAIRS) return FLAC__STREAM_DECODER_WRITE_STATUS_ABORT;
    /* Advance one pair at a time and stop before the first missing sample. */
    for (unsigned int i = 0; i < h->blocksize; ++i) {
        decoded[2 * i] = channels[0][i];
        decoded[2 * i + 1] = channels[1][i];
    }
    first = 0;
    ready = h->blocksize;
    return FLAC__STREAM_DECODER_WRITE_STATUS_CONTINUE;
}
```

</details>

### [`flac_error`](../src/audio/pcm_reader.c#L101)

A damaged frame can be followed by another good one. Remember the damage so the worker can distinguish an error from normal completion.

<details>
<summary>Read the full function</summary>

```c
static void flac_error(const FLAC__StreamDecoder *decoder, FLAC__StreamDecoderErrorStatus error,
                       void *context) {
    (void)decoder;
    (void)error;
    (void)context;
    failed = 1;
}
```

</details>

### [`pcm_close`](../src/audio/pcm_reader.c#L115)

Drain the audio channel first. The decoder owns a FLAC file, while WAV opens a separate stream that this function must close directly.

<details>
<summary>Read the full function</summary>

```c
void pcm_close(void) {
    /* The WAV open may have failed before a file was acquired. */
    if (wave) fclose(wave);
    /* Deleting the decoder also finishes an initialized FLAC stream. */
    if (flac) FLAC__stream_decoder_delete(flac);
    free(decoded);
    decoded = NULL;
    flac = NULL;
    wave = NULL;
}
```

</details>

### [`pcm_open`](../src/audio/pcm_reader.c#L138)

At 48 kHz a five-second bookmark skips 240,000 pairs. WAV moves 960,000 bytes past the start of data. FLAC asks the decoder for pair 240,000.

<details>
<summary>Read the full function</summary>

```c
int pcm_open(const char *path, AudioFormat format, unsigned int second) {
    first = ready = rate = 0;
    failed = known_length = 0;
    remaining = 0;
    /* A WAV needs only an ordinary file and a count of its sample pairs. */
    if (format == AUDIO_WAV) {
        wave = fopen(path, "rb");
        /* With no handle there is nothing to clean up. */
        if (!wave) return -1;
        AudioHeader header = audio_probe(wave, format);
        rate = header.rate;
        remaining = header.frames;
        known_length = 1;
    } else {
        /* Keep the larger scratch buffer off the worker's 32 KiB stack. */
        decoded = malloc(MAX_PAIRS * 2 * sizeof(*decoded));
        flac = FLAC__stream_decoder_new();
        /* Stop at the first failed step. Successful metadata processing
         * calls flac_header before we use rate or remaining. */
        if (!decoded || !flac || FLAC__stream_decoder_init_file(flac, path, flac_frame,
            flac_header, flac_error, NULL) != FLAC__STREAM_DECODER_INIT_STATUS_OK ||
            !FLAC__stream_decoder_process_until_end_of_metadata(flac) || failed) goto error;
    }
    uint64_t skip = (uint64_t)second * rate;
    /* Reject a missing header, unsupported speed or bookmark past the end. */
    if ((rate != 44100 && rate != 48000) || (known_length && skip >= remaining)) goto error;
    /* At time zero both files already point at the first sound. */
    if (skip) {
        /* Four bytes per pair must fit a signed PSP file offset. */
        if (wave) {
            /* A failed seek must never start a bookmarked song at zero. */
            if (skip > INT32_MAX / 4 || fseek(wave, (long)(skip * 4), SEEK_CUR)) goto error;
        } else {
            /* libFLAC finds the compressed frame and discards the unwanted prefix. */
            if (!FLAC__stream_decoder_seek_absolute(flac, skip) || failed) goto error;
        }
        /* Unknown totals use the decoder's end marker instead of subtraction. */
        if (known_length) remaining -= skip;
    }
    return rate;

error:
    /* The caller can now retry without leaking the file or the scratch buffer. */
    pcm_close();
    return -1;
}
```

</details>

### [`pcm_read`](../src/audio/pcm_reader.c#L195)

A 4,608-pair frame yields four full submissions with 512 pairs left. Combine the tail with the next frame to avoid changing the PSP channel length every few calls.

<details>
<summary>Read the full function</summary>

```c
int pcm_read(int16_t **samples) {
    *samples = NULL;
    /* Stop at the end of the sound, even if WAV tags follow the samples. */
    if (known_length && !remaining) return 0;
    unsigned int want = known_length && remaining < OUTPUT_PAIRS ? remaining : OUTPUT_PAIRS;
    int16_t *out = output[bank];
    unsigned int count = 0;
    /* Little-endian WAV already matches the PSP's left/right memory layout. */
    if (wave) {
        count = fread(out, 4, want, wave);
        /* A missing pair before the declared end is a truncated file. */
        if (count != want) return -1;
    } else {
        /* Each pass copies more pairs or asks for the next frame. End of
         * stream stops even a recording with no total in its header. */
        while (count < want) {
            /* Leave any tail from the previous frame in place until used. */
            if (first == ready) {
                /* End before a promised pair means a damaged recording. */
                if (FLAC__stream_decoder_get_state(flac) == FLAC__STREAM_DECODER_END_OF_STREAM) {
                    /* An unknown total can still have a final partial block. */
                    if (known_length) return -1;
                    break;
                }
                /* A successful callback supplies new pairs. Recheck end on
                 * the next pass because the final read may supply none. */
                if (!FLAC__stream_decoder_process_single(flac) || failed) return -1;
                continue;
            }
            unsigned int take = ready - first;
            /* Keep the unused tail for the next submission. */
            if (take > want - count) take = want - count;
            memcpy(out + count * 2, decoded + first * 2, take * 4);
            first += take;
            count += take;
        }
    }
    /* An unknown-length FLAC can run out exactly on a block boundary. */
    if (!count) return 0;
    /* Count real pairs before adding any silence at the very end. */
    if (known_length) remaining -= count;
    /* The PSP SRC channel needs at least 17 pairs. Zero-fill just the
     * missing tail so a tiny last block cannot replay stale samples. */
    if (count < 17) {
        memset(out + count * 2, 0, (17 - count) * 4);
        count = 17;
    }
    bank ^= 1; /* Toggle between 0 and 1, leaving this block untouched. */
    *samples = out;
    return count;
}
```

</details>

### [`decoder_open`](../src/audio/decoder.c#L300)

Each new MP3 starts with no verified final byte. Only failures returned by sceMp3InitResource and sceMp3Init request a fresh native start. A bad path or invalid file header fails directly.

Two things have to agree. The decoder needs to know which bytes of the file
hold music and where it may put the sound it produces. We give it both
pieces of information in config, then read some compressed bytes so it can
recognize the recording's sample rate.

A failure anywhere after the file opens jumps to failed at the bottom. That
label gives every error the same way to clean up. The stage field keeps
track of exactly what needs undoing.

<details>
<summary>Read the full function</summary>

```c
int decoder_open(const char *path, unsigned int *second, DecoderRunning running) {
    /* Protect a live stream from replacement. A failed file open owns
     * nothing, so neither early return should invoke cleanup. */
    if (!path || stage != CLOSED) return -1;
    AudioFormat format = audio_format(path);
    /* WAV already contains samples. FLAC uses the CPU to reconstruct them.
     * Both bypass all PSP MP3 module and packet setup below. */
    if (format == AUDIO_WAV || format == AUDIO_FLAC) {
        int speed = pcm_open(path, format, *second);
        /* A failed reader has already cleaned up. Keep CLOSED for retry. */
        if (speed > 0) stage = PCM_OPEN;
        return speed;
    }
    stream_fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    /* No file was acquired. Returning here avoids passing an invalid
     * descriptor to the header reader. */
    if (stream_fd < 0) return -1;
    stage = FILE_OPEN;
    /* A failed file read is not a reason to reload firmware. Only the
     * native initialization failures below ask for another attempt. */
    int failure = -1;

    /* start counts the bytes before the audio. Seeking zero bytes from
     * SEEK_END puts us just past the last byte of the file and tells us
     * that position. refill() will move back to the right place to begin
     * reading. */
    int start = stream_start(stream_fd);
    int end = sceIoLseek32(stream_fd, 0, SEEK_END);
    /* No audio can follow an invalid or empty interval. The failure label
     * closes the descriptor already held. */
    if (start < 0 || end <= start) goto failed;
    /* The previous track may have ended normally. Its final read says
     * nothing about the new file, even when both paths are identical. */
    stream_end = end;
    input_complete = 0;

    /* The input buffer is still ours until we reserve the PSP handle.
     * A normal Play skips all extra reads. Stop goes through cleanup. */
    if (*second) {
        int offset = resume_start(start, end, *second, running);
        /* A cancelled request should never open the decoder. */
        if (offset < 0) goto failed;
        /* An unfamiliar header means ordinary playback from zero. */
        if (offset == start) *second = 0;
        start = offset;
    }

    /* Load the underlying audio codec first, then its MP3 streaming
     * interface. Each stage advances only after a successful SDK call. */
    if (sceUtilityLoadModule(PSP_MODULE_AV_AVCODEC) < 0) goto failed;
    stage = CODEC_LOADED;
    /* The MP3 module needs the lower level codec module. Keep the earlier
     * stage if this second load fails. */
    if (sceUtilityLoadModule(PSP_MODULE_AV_MP3) < 0) goto failed;
    stage = MP3_LOADED;
    /* The PSP needs a shared area of memory for its MP3 service. A
     * failure here leaves the two services loaded, so jump down to close
     * them. */
    if (sceMp3InitResource() < 0) {
        /* We own both modules but no pool. Release them before retrying. */
        failure = DECODER_RETRY;
        goto failed;
    }
    stage = POOL_READY;

    /* Each name following a dot selects a field in the PSP's setup
     * record. The first two values are byte positions in the file.
     * The remaining pairs give the PSP addresses and capacities in RAM.
     *
     *   MP3 file     [optional ID3 tag][compressed stream ... )
     *                                  start                 end
     *                                    ↓ refill as requested
     *   input        [16 KiB of compressed bytes, reused in a ring]
     *                                    ↓ PSP decoder
     *   pcm          [4,608 bytes of sound][4,608 bytes of sound]
     *
     * The last line shows capacity for two full stereo blocks. A read
     * can return fewer frames. Always use the actual result. sizeof
     * gives the full capacity here because input and pcm are arrays. */
    SceMp3InitArg config = {
        .mp3StreamStart = start, .mp3StreamEnd = end,
        .mp3Buf = input, .mp3BufSize = sizeof(input),
        .pcmBuf = pcm, .pcmBufSize = sizeof(pcm)
    };
    stream_handle = sceMp3ReserveMp3Handle(&config);
    /* A negative identifier cannot be passed to the decoding calls.
     * Cleanup still owns the pool and the modules. */
    if (stream_handle < 0) goto failed;
    stage = HANDLE_RESERVED;

    /* The PSP reads the first part of the MP3 to learn how it was
     * recorded. If we could not supply even one byte, close immediately
     * without handing empty memory to sceMp3Init(). */
    if (refill(stream_fd, stream_handle) <= 0) goto failed;
    /* Here the PSP had real input but could not start. Discard this
     * handle and its pool before the worker considers reopening. */
    if (sceMp3Init(stream_handle) < 0) {
        failure = DECODER_RETRY;
        goto failed;
    }
    /* The player divides the submitted frame count by this rate. Leave
     * repeat disabled so the folder queue decides what plays next. */
    int rate = sceMp3GetSamplingRate(stream_handle);
    /* A usable rate is required to time playback. Disable automatic codec
     * looping so the folder queue sees the end of this song. */
    if (rate <= 0 || sceMp3SetLoopNum(stream_handle, 0) < 0) goto failed;
    /* On resume, let the decoder see the preceding packets without
     * delivering them to the speakers. Each successful read consumes
     * one packet. Stop or a broken stream releases all resources. */
    if (*second) {
        /* Ten packets match the lead-in chosen by resume_start(). */
        for (int packet = 0; packet < WARMUP_PACKETS; ++packet) {
            int16_t *discard;
            /* Never count a rejected or missing packet as real audio. */
            if (!running() || decoder_read(&discard) <= 0) goto failed;
        }
    }
    /* The worker can now interpret frame counts as seconds using this rate
     * in hertz. */
    return rate;

failed:
    /* Every goto failed above lands here. Even a partly opened song has
     * to release what it has already acquired. */
    decoder_close();
    /* Preserve the reason for closing so the worker can distinguish
     * a native startup error from a missing file or cancellation. */
    return failure;
}
```

</details>

### [`stream_start`](../src/audio/decoder.c#L82)

Many MP3s begin with an ID3 tag, a section containing information such as
the title. The first ten bytes tell us how much to skip. For example, a tag
with 128 bytes of content and no footer occupies 138 bytes in all. We can go
straight there without reading every character or picture in the tag.

<details>
<summary>Read the full function</summary>

```c
static int stream_start(int fd) {
    /* For tagged files, the first ten bytes hold the ID3 signature,
     * version, flags and size. A short read leaves the header incomplete. */
    unsigned char tag[10];
    /* A short read cannot distinguish a valid header from a truncated
     * file. Reject it before indexing tag. */
    if (sceIoRead(fd, tag, sizeof(tag)) != sizeof(tag)) return -1;
    /* memcmp returns zero when all three letters match. If the file does
     * not start with ID3, tell the decoder to start at byte zero.
     * refill() will move the file back there before reading. */
    if (memcmp(tag, "ID3", 3) != 0) return 0;
    /* ID3 uses only seven bits in each of its four size bytes. Start at
     * zero. Every time we append a byte we make room for seven more bits.
     * This is like reading digits from left to right, except the base is
     * 128. */
    int size = 0;
    /* Bytes 6 through 9 contribute seven bits each. After four iterations
     * the accumulated length excludes the ten header bytes. */
    for (int i = 6; i < 10; ++i) {
        /* The high bit must be clear in every group. A set bit would make
         * our seek destination unreliable. */
        if (tag[i] & 0x80) return -1;
        /* Shifting left seven places multiplies the old value by 128. The
         * vertical bar inserts the next seven bits. For the last two
         * groups 1 and 0 the answer is 1 times 128 plus 0. */
        size = (size << 7) | tag[i];
    }
    /* Add the ten header bytes that the stored length leaves out. In
     * version 4 the 0x10 bit announces ten more bytes at the end. The
     * question mark chooses between adding ten and adding zero. */
    return size + 10 + (tag[3] == 4 && (tag[5] & 0x10) ? 10 : 0);
}
```

</details>

### [`resume_start`](../src/audio/decoder.c#L142)

At 44,100 Hz the 300-second mark falls in packet 11,484. Walk packet lengths, keeping the byte position of packet 11,474. The decoder reads those ten earlier packets silently. This extra read happens only when resuming a saved time. An unknown header or shorter file resets the start to zero.

<details>
<summary>Read the full function</summary>

```c
static int resume_start(int start, int end, unsigned int seconds, DecoderRunning running) {
    /* Header indices select kilobits per second and samples per second.
     * Zero marks a reserved value or a packet of unspecified size. */
    static const int rates[] = {44100, 48000, 32000, 0};
    static const int kbps[] = {0, 32, 40, 48, 56, 64, 80, 96,
                               112, 128, 160, 192, 224, 256, 320, 0};
    /* offset is an absolute file position. base is the first byte of
     * input and count says how many bytes in it are safe to inspect. */
    int offset = start, base = start, count = 0, rate = 0;
    /* Keep the earlier byte position until the target itself proves
     * to be a complete packet. A shortened song can end between them. */
    int lead_in = start;
    unsigned int packets = 0;
    /* Advance one complete packet each turn. A bad header or a file
     * ending before the saved time falls back to ordinary playback. */
    while (end - offset >= 4) {
        /* A header can cross a batch boundary. Read again starting at
         * that exact header so all four bytes are together in memory. */
        if (offset - base + 4 > count) {
            /* Check Stop once per batch, including before the first read. */
            if (!running()) return -1;
            base = offset;
            /* A failed seek or short header gives no trustworthy offset. */
            if (sceIoLseek32(stream_fd, base, SEEK_SET) != base) return start;
            count = sceIoRead(stream_fd, input, sizeof(input));
            /* Fewer than four bytes cannot supply a complete header. */
            if (count < 4) return start;
        }
        /* FF FA or FF FB identifies MPEG-1 Layer III. The lowest bit
         * indicates a checksum and does not change the packet length. */
        const unsigned char *header = input + (offset - base);
        /* Other packet formats still get their normal decoder path. */
        if (header[0] != 0xff || (header[1] & 0xfe) != 0xfa) return start;
        /* Byte two is bbbb rr p x. Read four bitrate bits, two rate
         * bits and one extra padding byte flag. A rate change would
         * invalidate our conversion between packets and seconds. */
        int bitrate = kbps[header[2] >> 4];
        int hz = rates[(header[2] >> 2) & 3];
        /* Stop counting at an unknown bitrate or inconsistent speed. */
        if (!bitrate || !hz || (rate && rate != hz)) return start;
        rate = hz;
        /* 1,152 pairs × 1,000 bits per kilobit / 8 bits per byte.
         * For 192 kbps at 44.1 kHz that is 626 bytes plus padding. */
        int bytes = 144000 * bitrate / rate + ((header[2] >> 1) & 1);
        /* Never give the PSP a partial packet or step beyond EOF. */
        if (bytes > end - offset) return start;
        /* Keep ten packets of history. Only accept that earlier position
         * once we have checked the first audible packet as well. */
        unsigned int target = seconds * rate / 1152;
        /* Save this position once, ten packets before the target. */
        if (packets + WARMUP_PACKETS == target) lead_in = offset;
        /* The caller can now start safely at the saved lead-in. */
        if (packets == target) return lead_in;
        offset += bytes;
        ++packets;
    }
    /* A shorter replacement cannot resume at the old position. */
    return start;
}
```

</details>

### [`refill`](../src/audio/decoder.c#L215)

On the PSP, the final Kaizin read began at byte 2,353,064 and supplied 6,687 bytes. Their sum equals the file size, 2,359,751. Set the flag only after the firmware accepts those bytes.

The decoder reuses a small area of memory as it plays. It tells us where the
free part begins, how much will fit and where to start reading the file.
Suppose it offers 4,096 bytes but there are only 200 left in the file. We
tell it we supplied 200. Reporting 4,096 would let it play stale bytes from
an earlier read.

<details>
<summary>Read the full function</summary>

```c
static int refill(int fd, int handle) {
    /* These three variables are answers from the PSP. The & signs below
     * give it the addresses where it can write the start of free space,
     * the number of bytes available and the position to read in the file. */
    SceUChar8 *buffer;
    SceInt32 capacity, offset;
    /* A failed query leaves the three output parameters unusable. Do not
     * read through an uninitialized buffer pointer. */
    if (sceMp3GetInfoToAddStreamData(handle, &buffer, &capacity, &offset) < 0) return -1;
    /* The decoder already has a full supply. Returning zero here saves a
     * file read. */
    if (capacity == 0) return 0;
    /* SEEK_SET counts bytes from the start of the file. Reject a negative
     * size, a negative position or a failed move before attempting to
     * fill the memory the PSP gave us. */
    if (capacity < 0 || offset < 0 || sceIoLseek32(fd, offset, SEEK_SET) < 0) return -1;
    /* A short read is legal. Pass zero at EOF or a negative I/O error back
     * to the caller without announcing any bytes to the decoder. */
    int count = sceIoRead(fd, buffer, capacity);
    /* Zero means no more bytes and a negative value reports failure.
     * Neither case gives the decoder new input. */
    if (count <= 0) return count;
    /* Reading the file changes the bytes in memory. A separate call tells
     * the PSP how many of those bytes are ready. If that call fails, we
     * cannot safely ask it to use the new data. */
    if (sceMp3NotifyAddStreamData(handle, count) < 0) return -1;
    /* Count only a read the firmware accepted. For Kaizin the final
     * 6,687 bytes start at 2,353,064 and end at 2,359,751. Subtraction
     * avoids overflowing a signed offset on a very large recording. */
    if (offset <= stream_end && count == stream_end - offset) input_complete = 1;
    /* Return how many bytes we actually gave the decoder. The caller can
     * use this count to check that we supplied audio. */
    return count;
}
```

</details>

### [`decoder_read`](../src/audio/decoder.c#L447)

Both MP3 end values need that final-byte flag. Without it the caller receives DECODER_RETRY. WAV and FLAC count their own samples separately.

This function has two answers. Its return value tells us how many stereo
frames we got. The argument samples lets us put the address of the sound in
the caller's variable. That is what the two stars in int16_t **samples are
for.

For example, 4,608 bytes of decoded audio contain 1,152 frames. Each frame
has two 16-bit values, four bytes total. We divide the size by four and send
the address back without copying any audio.

<details>
<summary>Read the full function</summary>

```c
int decoder_read(int16_t **samples) {
    /* An unsuccessful read must never expose the previous block. */
    *samples = NULL;
    /* The worker counts identical stereo pairs regardless of file format. */
    if (stage == PCM_OPEN) return pcm_read(samples);
    /* A closed or partially initialized stream has no usable handle. */
    if (stage != HANDLE_RESERVED) return -1;

    /* The firmware decides when free ring space needs more file data.
     * Zero bytes at the end still allow it to decode buffered frames. */
    int needed = sceMp3CheckStreamDataNeeded(stream_handle);
    /* Ask for file data only when the codec requests it. A failed query or
     * failed refill stops the worker from decoding stale input. */
    if (needed < 0 || (needed && refill(stream_fd, stream_handle) < 0)) return -1;

    /* Let the PSP write the sound address into a temporary pointer. Only
     * copy it to the caller after we know the returned byte count makes
     * sense. */
    SceShort16 *block = NULL;
    int bytes = sceMp3Decode(stream_handle, &block);
    /* A decoder that stops after the first 7,456 bytes of a 2 MiB
     * song has not proved the track is over. Never turn that into Next.
     * A genuine end can arrive several packets after the final refill. */
    if (bytes == 0 || (unsigned int)bytes == MP3_END_OF_STREAM) {
        return input_complete ? 0 : DECODER_RETRY;
    }

    /* sizeof(*block) is the size of one sample, two bytes. Multiplying by
     * two allows one sample per side. The % below gives the remainder
     * after division. A remainder means the final left/right pair is
     * incomplete. */
    const int frame_bytes = 2 * sizeof(*block);
    /* A missing pointer or a fraction of a stereo frame cannot be
     * submitted safely. */
    if (bytes < 0 || !block || bytes % frame_bytes != 0) return -1;
    *samples = block;
    /* Only whole frames reach the output API. For stereo each one spans
     * two 16-bit samples. */
    return bytes / frame_bytes;
}
```

</details>

### [`decoder_close`](../src/audio/decoder.c#L258)

For example, we might open a file and discover it contains only a title and
no sound. Then the file is the only thing to close. A fully playing song
also has decoder memory and PSP services to release. The stage variable
tells us how far we got in both cases.

<details>
<summary>Read the full function</summary>

```c
void decoder_close(void) {
    /* Only WAV and FLAC own a PCM reader. Its negative stage skips all
     * MP3 tests below and reaches the shared reset to CLOSED. */
    if (stage == PCM_OPEN) pcm_close();
    /* These are separate if statements. A song that reached
     * HANDLE_RESERVED needs all the cleanup steps below. An else-if chain
     * would run just the first one and leave the rest in use. */
    if (stage >= HANDLE_RESERVED) sceMp3ReleaseMp3Handle(stream_handle);
    /* Free the shared pool after releasing its last handle. */
    if (stage >= POOL_READY) sceMp3TermResource();
    /* MP3 must stay loaded until the pool's cleanup code has run. */
    if (stage >= MP3_LOADED) sceUtilityUnloadModule(PSP_MODULE_AV_MP3);
    /* Release the lower-level codec only after its MP3 user is gone. */
    if (stage >= CODEC_LOADED) sceUtilityUnloadModule(PSP_MODULE_AV_AVCODEC);
    /* An invalid header can leave just the file open. Close it even
     * when none of the firmware setup steps succeeded. */
    if (stage >= FILE_OPEN) sceIoClose(stream_fd);
    /* A second close must never act on a stale file or codec handle. */
    stage = CLOSED;
}
```

</details>

## Playing a block

### [`wait_for_playback`](../src/audio/mp3_player.c#L72)

Think about pressing Stop on a paused song. The thread is asleep, so
checking a variable inside its playing loop would be too late. The PSP can
wake it for either of two signals. RUN means continue the song. STOP means
leave the loop, even if RUN is also set.

<details>
<summary>Read the full function</summary>

```c
static int wait_for_playback(void) {
    /* bits receives the signals that are on when we wake. During play RUN
     * stays on, so usually this function has no waiting to do. During
     * Pause both bits are off and the PSP lets other threads use the
     * processor. */
    u32 bits;
    /* Combining the bits with a vertical bar tells the PSP which signals
     * interest us. WAITOR means either one will do. The final NULL means
     * no time limit. If the wait itself fails, stop playing. */
    if (sceKernelWaitEventFlag(events, AUDIO_RUN | AUDIO_STOP, PSP_EVENT_WAITOR,
                               &bits, NULL) < 0) return 0;
    /* The & picks out just STOP. The ! turns zero into 1 and any other
     * value into 0. That is why a simultaneous RUN and STOP still ends
     * the loop. */
    return !(bits & AUDIO_STOP);
}
```

</details>

### [`output_track`](../src/audio/mp3_player.c#L111)

The first three blocks at 44.1 kHz account for 3,456 pairs. That is below 44,100, so an early end can request cleanup and one retry. After a full second the worker reports failure instead of jumping back to the beginning.

A stereo frame is a pair of numbers, one for the left speaker and one for
the right, at one instant. At 44,100 frames per second it takes 44,100 pairs
to make one second of sound. We send many pairs together as a block to
reduce the number of calls to the PSP.

One trip through the loop gets the next block, checks again for Pause or
Stop and gives that block to the audio output. Only then do we count it
toward the clock. The output call waits when the PSP is busy, so we
naturally follow the pace of the music.

<details>
<summary>Read the full function</summary>

```c
static int output_track(int rate, unsigned int second) {
    /* We know the song's speed but learn how many frames the PSP must
     * accept per call only after decoding the first block. reserved
     * starts at zero. frames totals the blocks we have sent. Keep result
     * at -1 until we know we reached the end of real audio. */
    AudioOutput output = {.rate = rate, .reserved = 0};
    unsigned int frames = 0;
    int result = -1;
    /* Each successful turn sends one more block. Pause waits here without
     * spinning. Stop gives us zero and ends the loop. A break below also
     * lands at audio_output_close(), so even a broken song gives the
     * output channel back. */
    while (wait_for_playback()) {
        /* samples will point at the first value in the decoder's memory.
         * Passing &samples lets decoder_read() fill in that address. Its
         * return value, count, says how many left/right pairs are
         * available there. */
        int16_t *samples;
        int count = decoder_read(&samples);
        /* Zero means end of file and a negative value means an error.
         * Neither gives us samples to play. */
        if (count <= 0) {
            /* Only end of file after real output counts as Finished. A
             * file that never yielded a frame keeps the initial error
             * result. */
            if (count == 0 && frames) result = 0;
            /* Restarting a song minutes later would lose the listener's
             * place. Permit a single replay only before the first clock
             * tick. The normal output cleanup still runs below. */
            if (count == DECODER_RETRY && frames < (unsigned int)rate) result = DECODER_RETRY;
            /* Leave the loop through channel cleanup regardless of which
             * end condition occurred. */
            break;
        }
        /* Reading a slow file takes time. The listener might have pressed
         * Pause since the top of the loop. In that case wait here with
         * this exact block ready. Stop leaves without sending it. */
        if (!wait_for_playback()) break;
        /* A rejected block did not play. Leave before counting its frames
         * and before telling the main thread that playback started. */
        if (audio_output_write(&output, samples, count) < 0) break;

        /* Remember whether the total was zero before adding this block.
         * Divide the new total by frames per second. Both numbers are
         * integers, so the fractional second drops away. We share only
         * this number, so memory_order_relaxed is enough. Seeing it never
         * grants access to the sample buffer. */
        int first = frames == 0;
        frames += count;
        atomic_store_explicit(&seconds, second + frames / rate, memory_order_relaxed);
        /* Only the first successful submission moves Loading to Playing.
         * Later submissions update the clock alone. */
        if (first) sceKernelSetEventFlag(events, AUDIO_STARTED);
    }
    /* A release failure overrides even a clean end of stream. */
    if (audio_output_close(&output) < 0) return -1;
    /* Preserve the distinction between a natural finish and a failed or
     * interrupted stream for audio_thread(). */
    return result;
}
```

</details>

### [`audio_output_write`](../src/audio/audio_output.c#L69)

The PSP asks us to choose a block length when we request a channel. If we
chose 1,152 frames but the last block has only 576, sending it under the old
agreement could make the PSP read past the music. We release the old channel
and request the right length first.

<details>
<summary>Read the full function</summary>

```c
int audio_output_write(AudioOutput *output, int16_t *samples, int frames) {
    /* The PSP expects the number of frames we originally requested. A changed
     * block length needs a fresh channel. The usual path reuses it. */
    if (frames != output->reserved) {
        /* Close is harmless on the first block. A failed release must
         * prevent another reservation on the same hardware channel. */
        if (audio_output_close(output) < 0) return -1;
        /* The 2 requests stereo. A failed request leaves reserved at
         * zero. Only save the block length after the PSP has agreed to
         * accept it. */
        if (sceAudioSRCChReserve(frames, output->rate, 2) < 0) return -1;
        output->reserved = frames;
    }
    /* The call waits for room when earlier sound is still playing.
     * PSP_AUDIO_VOLUME_MAX passes the samples at full strength. The volume buttons
     * still control how loud that sounds to the listener. */
    if (sceAudioSRCOutputBlocking(PSP_AUDIO_VOLUME_MAX, samples) < 0) return -1;
    /* The block was accepted. The caller can now add its frames to the
     * elapsed time. */
    return 0;
}
```

</details>

### [`audio_output_close`](../src/audio/audio_output.c#L32)

A successful write means the PSP accepted the sound. The listener may still
be hearing it. Give it a short head start, then check whether the channel is
free. If the PSP is busy, sleep between attempts so we do not spend that
time repeatedly asking the same question.

<details>
<summary>Read the full function</summary>

```c
int audio_output_close(AudioOutput *output) {
    /* An empty stream or a failed reservation has nothing to release.
     * Consume this reservation once, even if every release attempt fails. */
    if (!output->reserved) return 0;
    output->reserved = 0;
    /* At 44,100 frames per second, a typical block of 1,152 frames lasts
     * about 26 milliseconds. Allow 35 milliseconds before asking to
     * release it. The PSP delay call uses microseconds, so we write
     * 35000. */
    sceKernelDelayThread(35000);
    /* Start at attempt zero. Indices 0 through 42 give 43 attempts in
     * all. Even if each one needs a 5 ms delay, we spend about 35 + 43
     * times 5 = 250 ms waiting. The first success returns immediately. */
    for (int retry = 0; retry < 43; ++retry) {
        /* Success ends the wait immediately. Only a negative SDK result
         * reaches the delay below. */
        if (sceAudioSRCChRelease() >= 0) return 0;
        /* Wait 5 ms between attempts so a busy channel can make progress. */
        sceKernelDelayThread(5000);
    }
    /* The caller must treat an unreleased channel as a playback failure. */
    return -1;
}
```

</details>

## Controls and status

### [`mp3_update`](../src/audio/mp3_player.c#L351)

Imagine pressing Next twice while A is playing. A is still closing, B was
requested first, and C is now the saved choice. When A reports that it
ended, we ignore its outcome and start C. Treating that same message as a
normal end would skip another song.

The function checks once and returns immediately when there is nothing to
do. Main calls it again on the next turn, even while browsing albums.

<details>
<summary>Read the full function</summary>

```c
void mp3_update(void) {
    /* No worker means no kernel query. The result bits remain readable
     * even if the first block and completion arrived in the same frame. */
    if (worker < 0) return;
    u32 bits;
    /* Poll without waiting. A negative result supplies no new state, so
     * let the main thread continue processing input. */
    if (sceKernelPollEventFlag(events, AUDIO_STARTED | AUDIO_FINISHED | AUDIO_FAILED,
                               PSP_EVENT_WAITOR, &bits) < 0) return;
    /* We got a reply, but neither Finished nor Failed is set. That leaves
     * Started. A song that started and ended before we checked would have
     * both bits set, and must go through the end handling below. */
    if (!(bits & (AUDIO_FINISHED | AUDIO_FAILED))) {
        /* STARTED remains set. Apply it only once and never to a new
         * selection, a paused track or an explicit Stop. */
        if (!retiring && state == PLAYBACK_LOADING) state = PLAYBACK_PLAYING;
        /* The worker is still playing or paused. Leave the collection code
         * for a terminal event. */
        return;
    }

    /* Save the answer to "did we ask this song to stop?" before
     * collect_worker resets retiring. We need it to distinguish a Skip
     * from a song reaching the end on its own. */
    int cancelled = retiring;
    /* A completion bit can precede actual thread termination. Retry on the
     * next frame until the old resources are free. */
    if (!collect_worker()) return;
    /* The old result belongs to a cancelled request. Never publish it as a
     * natural finish. */
    if (cancelled) {
        /* A replacement left Loading behind. Plain Stop left Idle instead,
         * so in that case no new thread starts. */
        if (state == PLAYBACK_LOADING) start_worker();
        return;
    }
    /* Automatic advance requires an uncancelled natural end. */
    state = bits & AUDIO_FINISHED ? PLAYBACK_FINISHED : PLAYBACK_ERROR;
}
```

</details>

### [`collect_worker`](../src/audio/mp3_player.c#L283)

There is a small gap between sending the final message and actually
returning from audio_thread(). If the PSP still sees a live thread, leave
its message storage intact and try again on the next trip through main().
This avoids making the buttons wait.

<details>
<summary>Read the full function</summary>

```c
static int collect_worker(void) {
    /* A still-running thread can use its event. Keep it alive and retry
     * collection on a later poll. */
    if (sceKernelDeleteThread(worker) < 0) return 0;
    sceKernelDeleteEventFlag(events);
    worker = -1;
    retiring = 0;
    /* The decoder slot is now free. A pending Play may start its own
     * worker. */
    return 1;
}
```

</details>

### [`mp3_toggle_pause`](../src/audio/mp3_player.c#L492)

The decoder has already found our place in the song. To pause we let the
sound thread go to sleep at its next check. To resume we wake the same
thread, which still has its samples and its place in the file. No second
file open or search is needed.

<details>
<summary>Read the full function</summary>

```c
void mp3_toggle_pause(void) {
    /* This PSP call takes the bits to keep. Flipping RUN with ~ makes a
     * number with every bit set except RUN. Passing it clears only
     * permission to play, preserving any other message. */
    if (state == PLAYBACK_PLAYING) {
        /* Update the screen only if the PSP really changed that
         * permission. */
        if (sceKernelClearEventFlag(events, ~AUDIO_RUN) >= 0) state = PLAYBACK_PAUSED;
    } else if (state == PLAYBACK_PAUSED) {
        /* A paused worker is waiting for a bit. Restoring RUN wakes it at its
         * current block. */
        if (sceKernelSetEventFlag(events, AUDIO_RUN) >= 0) state = PLAYBACK_PLAYING;
    }
}
```

</details>

### [`mp3_stop`](../src/audio/mp3_player.c#L399)

There are two moments to distinguish. Right now the screen can show Ready. A
little later the sound thread finishes the samples already sent to the PSP
and frees its resources. Mark it as retiring so mp3_update() knows to ignore
its final song result.

<details>
<summary>Read the full function</summary>

```c
void mp3_stop(void) {
    /* If a thread exists and has not already been asked to stop, set STOP
     * once. It wakes a paused thread too. The assignment after this block
     * also cancels a replacement that was waiting to play. */
    if (worker >= 0 && !retiring) {
        retiring = 1;
        sceKernelSetEventFlag(events, AUDIO_STOP);
    }
    state = PLAYBACK_IDLE;
}
```

</details>

### [`mp3_shutdown`](../src/audio/mp3_player.c#L418)

Ordinarily mp3_update() checks again later. Once main leaves its loop there
is no later turn. Ask for Stop and wait up to half a second, even if the
listener had paused. If the PSP is still busy, leave its live resources
alone as the program exits.

<details>
<summary>Read the full function</summary>

```c
void mp3_shutdown(void) {
    mp3_stop();
    /* Only after leaving the input loop, allow 500 ms for a final block
     * and the output drain (up to 250 ms). A stalled firmware call must
     * never make SELECT wait forever. Leave live resources to process exit
     * on timeout rather than deleting an event a worker could still use. */
    SceUInt timeout = 500000;
    /* Only wait if a thread exists. A successful wait means it can no
     * longer touch its signals, so it is safe to give them back to the
     * PSP. */
    if (worker >= 0 && sceKernelWaitThreadEnd(worker, &timeout) >= 0) {
        collect_worker();
    }
}
```

</details>

### [`mp3_state`](../src/audio/mp3_player.c#L516)

The audio thread sends messages. Only mp3_update() and the main thread's
playback commands change this variable. That means the label cannot change
halfway through drawing a screen just because a new audio message arrived.

<details>
<summary>Read the full function</summary>

```c
PlaybackState mp3_state(void) {
    /* A worker event cannot change the main thread halfway through a frame. */
    return state;
}
```

</details>

### [`mp3_seconds`](../src/audio/mp3_player.c#L530)

At 44,100 frames per second, 88,199 frames count as one whole second. The
next frame brings the total to two. During a song change the counter may
still belong to the old thread, so show the requested starting second.

<details>
<summary>Read the full function</summary>

```c
unsigned int mp3_seconds(void) {
    /* During startup show the requested time instead of briefly
     * displaying zero or the outgoing song's final clock. */
    if (state == PLAYBACK_LOADING) return requested_second;
    /* Hide the old counter during a change of song. A paused or finished
     * song still has a useful final time, so let those states read it. */
    if (retiring || state == PLAYBACK_IDLE || state == PLAYBACK_ERROR) return 0;
    /* The result belongs to the current displayable track. No pointer into
     * the worker is returned. */
    return atomic_load_explicit(&seconds, memory_order_relaxed);
}
```

</details>

### [`mp3_name`](../src/audio/mp3_player.c#L551)

For ms0:/MUSIC/Piano/First.mp3 the last slash sits right before First.mp3.
Adding one moves from the slash to F. Returning that position lets the
screen read the name without making a second string.

<details>
<summary>Read the full function</summary>

```c
const char *mp3_name(void) {
    /* Both paths point inside the main thread's array. Skip only a real
     * separator. */
    const char *slash = strrchr(path, '/');
    /* With a separator, advance past it. A bare filename already starts at
     * the correct byte. */
    return slash ? slash + 1 : path;
}
```

</details>

## Browsing music

The [folder review](002-folder-playback.md#function-review) follows each
browser function and explains why its cursor can outlive a screen change.

## Controls and display

The [Now Playing review](003-now-playing.md#startup-and-input) follows the
main loop, input dispatch and screen selection.

## Drawing text

The [libGU walkthrough](functions/framebuffer.md) covers setup, glyph
preparation, sprite submission, buffer presentation and shutdown. The
[font example](functions/framebuffer.md#framebuffer_text) follows a line
of text from byte codes to atlas coordinates.

## Leaving the app

### [`psp_setup_callbacks`](../src/lib/init_subsystems/psp_callbacks.c#L93)

Asking the PSP to create a thread gives us a number. Starting the thread is
a second step. Only a valid number can be started. This function returns the
creation result, so it cannot tell main whether the later registration
succeeded.

<details>
<summary>Read the full function</summary>

```c
int psp_setup_callbacks(void) {
	/* thid identifies the thread that will run callback_thread(). The
	 * numbers beginning with 0x are hexadecimal. Here 0x11 means priority 17
	 * and 0xFA0 reserves 4,000 bytes of working space for this thread. */
	int thid = sceKernelCreateThread("update_thread", callback_thread, 0x11, 0xFA0, 0, 0);

	/* Start the callback thread only when creation succeeded. */
	if (thid >= 0) {
		sceKernelStartThread(thid, 0, 0);
	}

	/* Return the thread id so callers can detect thread creation errors. */
	return thid;
}
```

</details>

### [`callback_thread`](../src/lib/init_subsystems/psp_callbacks.c#L63)

We register the function we want the system to call, then let this thread
sleep. The CB at the end of sceKernelSleepThreadCB matters. This type of
sleep still lets the PSP run the callback. An ordinary loop looking for an
exit would keep the processor busy while nothing was happening.

<details>
<summary>Read the full function</summary>

```c
static int callback_thread(SceSize args, void *argp) {
	/* Mark unused thread startup arguments intentionally ignored. */
	(void)args;
	(void)argp;

	/* cbid is the number the PSP gives to our exit function. Register that
	 * number so the PSP knows which function to call when the listener
	 * chooses to exit from the system menu. */
	int cbid = sceKernelCreateCallback("Exit Callback", exit_callback, NULL);
	sceKernelRegisterExitCallback(cbid);

	/* Sleep in callback-aware mode so the callback thread stays alive. */
	sceKernelSleepThreadCB();

	/* The callback-aware sleep can return. End the thread with status zero
	 * if it does. */
	return 0;
}
```

</details>

### [`exit_callback`](../src/lib/init_subsystems/psp_callbacks.c#L38)

The PSP may call us while the main loop is still drawing or while audio is
being sent to the speakers. Set the flag and return immediately. Main will
see the flag before it starts another turn and can close the player at a
safe point.

<details>
<summary>Read the full function</summary>

```c
static int exit_callback(int arg1, int arg2, void *common) {
	/* Mark unused SDK callback arguments intentionally ignored. */
	(void)arg1;
	(void)arg2;
	(void)common;

	/* Leave resource cleanup to main. Returning zero completes this
	 * notification without exiting from inside the callback. */
	exit_requested = 1;
	return 0;
}
```

</details>

### [`psp_exit_requested`](../src/lib/init_subsystems/psp_callbacks.c#L117)

Reading the flag leaves it alone. If the request arrives just after one
check, the next trip around the main loop will still see it. That is all
main needs to decide whether to begin another frame.

<details>
<summary>Read the full function</summary>

```c
int psp_exit_requested(void) {
	/* A nonzero result ends the loop at the next condition check. */
	return exit_requested;
}
```

</details>

## Verification

The [test record](003-playback-tests.md) separates the stereo demo, the
folder test and the [PSP-3000 listening check](003-playback-tests.md#psp-3000-listening-check).
