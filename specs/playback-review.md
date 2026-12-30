# MP3, AAC, ATRAC, FLAC, WMA and WAV playback

Start with [Now Playing](003-now-playing.md) to trace a button press or
[the queue](002-folder-playback.md) to trace a file selection. Both enter
the player through `mp3_play`. Expand one function at a time below.

When you press Cross, main asks the PSP to run the music code separately.
That separate sequence of instructions is the audio thread. It can wait
for the speakers to finish a piece of sound while main keeps reading the
buttons. When you pause, the audio thread sleeps with its place in the
song saved.

## One output path

For standalone .aac, [adts_rate](#adts_rate) checks the header and
[adts_packet](#adts_packet) supplies the raw packet. The two AAC layouts
share the same on-demand AAC module.

For [AAC in M4A or music-only MP4](aac-playback.md#music-only-mp4), the [header reader](aac-playback.md#m4a_header)
checks the track before [open_aac](#open_aac) reserves the decoder.
Follow [read_aac](#read_aac) through a silent first packet and into
the ordinary WAV and FLAC output banks.

For [the shared FFmpeg module](ffmpeg-08.md), follow the file type
from [decoder_open](#decoder_open) to [load_software](#load_software).
AC-3 and ALAC both resolve to ffmpeg.prx. Close discards the old file
before Open builds the new decoder. Switching to native MP3 or to a
dedicated reader unloads FFmpeg.

For [WMA v2](wma-playback.md), follow [audio_wma](#audio_wma) from the
folder scan into [open_wma](#open_wma). A scan skips the text and needs
no decoder. Choosing a song opens a module that lends the player one
block at a time. The module stays alive until the last sound drains.

For [original ATRAC1](minidisc.md), a 424-byte stereo packet produces
512 pairs. The worker reuses the same packet interface as the later
generations and skips both Sony firmware reservations.

For [ATRAC3 and ATRAC3plus](atrac-playback.md), compare the first two
packets of a plus recording. The PSP can consume the first without
producing a sample. [pcm_read](#pcm_read) asks for the next packet before
reporting back to the queue.

Follow [the format comparisons](007-formats.md) from an extension to the
output channel. For FLAC, try tracing where pair 4,097 goes when a
4,608-pair frame is larger than an output block. Numbering from one,
it becomes the first pair of the next block.

```mermaid
flowchart LR
    Open[decoder_open] --> Type{audio_format}
    Type -->|MP3| Native[sceMp3]
    Type -->|FLAC| Load[Load or reuse codecs/flac.prx]
    Load --> Unpack[libFLAC on CPU]
    Type -->|WAV| Direct[Read PCM from data]
    Unpack --> Mix[pcm_read]
    Direct --> Mix
    Type -->|ATRAC1| MD[Load at1.prx and synthesize on CPU]
    MD --> Mix
    Type -->|ATRAC3 or plus| Sony[Load at3.prx and borrow a full row]
    Sony --> Mix
    Type -->|AAC-LC or HE v1| Aac[Load aac.prx and fill next bank]
    Type -->|HE v2, LD or ELD| Stereo[Load he2.prx and fill next bank]
    Stereo --> Mix
    Aac --> Mix
    Type -->|WMA| Wma[Sony ASF reader and Media Engine]
    Wma --> Mix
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

In [mp3_open](#mp3_open) follow the two arrays in the setup
record. A full decoded block holds 1,152 left and right pairs. In
[decoder_read](#decoder_read) follow the address of that block to
[audio_output_write](#audio_output_write). The player counts each
pair once after successful submission. At 44,100 pairs per second,
one full block represents about 26 milliseconds of music.

Take a song recorded at 44,100 stereo frames per second. Each frame is a
left and right sample taken at the same instant. Each sample uses two
bytes, so a block of 1,152 frames occupies 4,608 bytes and lasts about
26 milliseconds.

[mp3_read](#mp3_read) asks the PSP to turn compressed MP3 bytes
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
MP3 decoder bundled in the app.

The on-demand MP3 module sets aside 16 KiB for incoming MP3 data. It reuses that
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

### [`mp3_play`](../src/audio/mp3_player.c#L555)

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

### [`start_worker`](../src/audio/mp3_player.c#L358)

A PSP audio thread can run before the function that starts it returns.
Imagine pressing POWER in that gap. We now publish the event number and
protect every format before starting the thread. Even WAV needs a
speaker channel. If startup fails, main begins the final 500 ms itself.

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
    /* A WAV still needs a PSP speaker channel. Start protection before
     * creating the worker for any format, including a resume after wake. */
    psp_status_guard(0, GUARD_OPEN);
    events = sceKernelCreateEventFlag("psplayer_audio", PSP_EVENT_WAITMULTIPLE,
                                      AUDIO_RUN, NULL);
    /* Without a shared event object the main thread could never stop the thread.
     * Abort before creating it. */
    if (events < 0) {
        /* No worker will announce readiness. Give this failed attempt
         * the same half second of grace as a successful start. */
        psp_status_guard(0, GUARD_READY);
        return;
    }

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
        /* Main must also end protection when thread creation fails. */
        psp_status_guard(0, GUARD_READY);
        return;
    }
    /* Seed the new worker only after the previous one has retired. */
    atomic_store(&release_failed, 0);
    atomic_store_explicit(&seconds, requested_second, memory_order_relaxed);
    /* Even if firmware insists on sleep, a callback that interrupts
     * thread startup can already set SLEEP on this song's event. */
    atomic_store(&sleep_target, events);
    /* strlen counts letters up to the final zero. Add one so the PSP
     * copies that zero too and the new thread knows where the path ends.
     * A failed start still leaves a thread ID for us to release. */
    if (sceKernelStartThread(worker, strlen(path) + 1, path) < 0) {
        /* No worker can signal failure or release the guard. Supply
         * both here so a callback borrowing the event can finish before
         * mp3_update retries collection on the next frame. */
        psp_status_guard(0, GUARD_READY);
        sceKernelSetEventFlag(events, AUDIO_FAILED);
        collect_worker();
        return;
    }
    /* Only the main thread sets state. Even a fast completion waits in the flag. */
    state = PLAYBACK_LOADING;
}
```

</details>

### [`recover_position`](../src/audio/mp3_player.c#L220)

If a mid-song open fails, open from the beginning once and silently count decoded samples. At 00:25 and 44.1 kHz the first audible packet follows 1,102,500 sample pairs, rounded up to a block boundary. Stop is checked every block. A failed retry leaves the track selected. A release failure also prevents the player from asking the PSP to sleep.

<details>
<summary>Read the full function</summary>

```c
static int recover_position(const char *file, unsigned int second) {
    /* Passing zero bypasses the packet search and its warm-up completely.
     * Keep the real target separate for counting the discarded samples. */
    int rate = decoder_open(file, 0, wait_for_playback);
    /* A failed ordinary open already released its resources. */
    if (rate <= 0) return rate;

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
            /* Preserve an unload error even on the slow seek path. */
            return decoder_close() ? -1 : DECODER_RELEASE_ERROR;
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

### [`audio_thread`](../src/audio/mp3_player.c#L262)

One song can fail before it makes any sound. The worker then ends
startup protection itself. It reports a failed release to main, even
when that release was part of cleaning up an incomplete open.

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
        /* A new selection starts at zero and gets one retry. A saved
         * wake position instead needs a seek request, which has
         * its own recovery path, so never stack another restart on it.
         * Check Stop before each attempt, including after cleanup. */
        int attempts = second ? 1 : 2;
        /* Each pass consumes an attempt. Stop cancels any remaining one. */
        for (int i = 0; i < attempts && wait_for_playback(); ++i) {
            int rate = decoder_open(argp, second, wait_for_playback);
            /* An unsuccessful seek closed everything. Reopen at the
             * beginning and quietly decode up to the saved time. */
            if (rate < 0 && rate != DECODER_RELEASE_ERROR && second && wait_for_playback()) {
                rate = recover_position(argp, second);
            }
            /* Only a successful open owns a stream. Drain output and
             * close the old file, handle and pool before starting over. */
            if (rate > 0) {
                result = output_track(rate, second);
                /* The same worker that opened the song closes it on every
                 * exit, including a power notice during Pause. No screen
                 * update or wake signal is needed to release the decoder. */
                /* Even a clean last block cannot confirm a firmware unload.
                 * Keep this error until main checks the complete shutdown. */
                if (!decoder_close()) result = DECODER_RELEASE_ERROR;
            } else {
                /* Setup already cleaned up. Preserve its reason for failing. */
                result = rate;
            }
            /* Setup can fail after acquiring just one module. Respect
             * a cleanup failure there as well as after real playback. */
            if (result == DECODER_RELEASE_ERROR) atomic_store(&release_failed, 1);
            /* A normal end, cancellation or permanent error is final.
             * Two early failures also end the loop with a nonzero result,
             * so main stays on the same row instead of skipping the album. */
            if (result != DECODER_RETRY) break;
        }
    }
    /* An invalid file may never have delivered a first block. Clear
     * startup protection before reporting failure to the next song. */
    if (result < 0) psp_status_guard(0, GUARD_READY);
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

### [`audio_format`](../src/audio/audio_format.c#L78)

Try Live.02.MP4. Starting at the final dot keeps the earlier period in
the title. The uppercase ending chooses the same reader as .m4a.
This lets Browse show the name immediately. Only the [track description](aac-playback.md#m4a_header)
can tell us whether it deserves an AAC badge.

<details>
<summary>Read the full function</summary>

```c
AudioFormat audio_format(const char *path) {
    const char *dot = strrchr(path, '.');
    /* Without an extension none of our readers has a claim. */
    if (!dot) return AUDIO_UNKNOWN;
    /* A zero comparison means the entire suffix matched, including its end. */
    if (!strcasecmp(dot, ".mp3")) return AUDIO_MP3;
    /* Only music extensions with a compiled reader can request the
     * fallback. Keep native and dedicated formats on their own paths.
     * Each loop step compares one suffix, ending after the final row. */
    static const struct { const char *suffix; AudioFormat type; } extra[] = {
        {".ac3", AUDIO_AC3}, {".eac3", AUDIO_EAC3}, {".ec3", AUDIO_EAC3},
        {".dts", AUDIO_DTS}, {".tta", AUDIO_TTA}, {".wv", AUDIO_WV},
        {".mpc", AUDIO_MPC}, {".ape", AUDIO_APE}, {".mp1", AUDIO_MP1},
        {".mp2", AUDIO_MP2}, {".mlp", AUDIO_MLP}, {".thd", AUDIO_TRUEHD},
        {".truehd", AUDIO_TRUEHD}
    };
    /* A full suffix match gives Browse a candidate without loading a library. */
    for (unsigned int i = 0; i < sizeof(extra) / sizeof(extra[0]); ++i) {
        /* Return the matching row. FFmpeg checks the stream itself on Play. */
        if (!strcasecmp(dot, extra[i].suffix)) return extra[i].type;
    }
    /* A FLAC needs decompression on the CPU. */
    if (!strcasecmp(dot, ".flac")) return AUDIO_FLAC;
    /* The suffix admits a possible recording. For example, both Opus
     * and Vorbis use .ogg. Trust only a track header for the actual
     * codec so a video without supported sound never gets a badge. */
    if (!strcasecmp(dot, ".ogg") || !strcasecmp(dot, ".oga") ||
        !strcasecmp(dot, ".ogv") || !strcasecmp(dot, ".ogx") ||
        !strcasecmp(dot, ".opus") || !strcasecmp(dot, ".mka") ||
        !strcasecmp(dot, ".mkv") || !strcasecmp(dot, ".webm")) return AUDIO_CONTAINER;
    /* WAV still needs a check that its contents are integer PCM samples. */
    if (!strcasecmp(dot, ".wav")) return AUDIO_WAV;
    /* Only the header can confirm the WMA version inside the file. */
    if (!strcasecmp(dot, ".wma") || !strcasecmp(dot, ".asf")) return AUDIO_WMA;
    /* Both names can wrap the same AAC song. The M4A reader checks
     * for one sound track containing LC or a supported HE profile. */
    if (!strcasecmp(dot, ".m4a") || !strcasecmp(dot, ".mp4")) return AUDIO_AAC;
    /* Standalone AAC stores packet lengths inside each ADTS header. */
    if (!strcasecmp(dot, ".aac")) return AUDIO_ADTS;
    /* MiniDisc sound units use an AEA header and a CPU decoder. */
    if (!strcasecmp(dot, ".aea")) return AUDIO_AT1;
    /* Both containers can carry either generation. The suffix gets a
     * row in Browse. Only the header can add the plus sign. */
    if (!strcasecmp(dot, ".oma") || !strcasecmp(dot, ".aa3") ||
        !strcasecmp(dot, ".at3")) return AUDIO_AT3;
    /* List known audio extensions even without a decoder. Checking
     * the entire suffix keeps notes.aiff.txt out. The worker can publish
     * these rows immediately without loading an extra library. */
    static const char *const unavailable[] = {
        ".aif", ".aiff", ".aifc", ".caf", ".au", ".amr", ".pcm", ".dsf", ".dff",
        ".m4b", ".adif", ".adts", ".latm", ".loas", ".wave", ".3gp"
    };
    /* Each pass checks one complete extension, stopping at the first match. */
    for (unsigned int i = 0; i < sizeof(unavailable) / sizeof(unavailable[0]); ++i) {
        /* The item stays visible but must never fall through to the MP3 decoder. */
        if (!strcasecmp(dot, unavailable[i])) return AUDIO_UNSUPPORTED;
    }
    /* Leave pictures and other files out of the queue. */
    return AUDIO_UNKNOWN;
}
```

</details>

### [`audio_little_word`](../src/audio/audio_format.c#L148)

The first byte contributes units, the next multiples of 256. Reading bytes individually also works at addresses where a PSP word load would be misaligned.

<details>
<summary>Read the full function</summary>

```c
unsigned int audio_little_word(const unsigned char *p) {
    return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}
```

</details>

### [`wave_frame_bytes`](../src/audio/audio_format.c#L322)

Read the recording description before trusting an extension like .wav.
Two speakers × three bytes means the next stereo instant starts six
bytes later. If the header says four, there is no reliable place to
start the second pair. Reject the track before requesting sound.

<details>
<summary>Read the full function</summary>

```c
static unsigned int wave_frame_bytes(const unsigned char *b, unsigned int size) {
    unsigned int tag = little_short(b);          /* 1 for PCM, 0xfffe for an extension. */
    unsigned int channels = little_short(b + 2); /* Samples at one instant. */
    unsigned int bits = little_short(b + 14);    /* Stored bits per channel. */
    /* Neither reader can downmix surround to the PSP speakers. */
    if (channels != 1 && channels != 2) return 0;
    /* The extended format puts a 16-byte identifier after the speaker mask.
     * Float and compressed formats can have the same apparent frame size. */
    if (tag == 0xfffe) {
        /* The first two bytes at 24 give the sample type. All fourteen
         * following bytes must match the standard WAV subtype family. */
        static const unsigned char suffix[14] = {
            0, 0, 0, 0, 0x10, 0, 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71
        };
        /* The two-byte length at 16 excludes itself. Require all 22
         * extension bytes and full precision in each sample slot. */
        if (size < 40 || little_short(b + 16) < 22 || little_short(b + 16) > size - 18 ||
            little_short(b + 18) != bits || memcmp(b + 26, suffix, sizeof(suffix))) return 0;
        tag = little_short(b + 24);
        unsigned int mask = audio_little_word(b + 20);
        /* Zero leaves speakers unspecified. Otherwise accept front center
         * for mono (bit 2) or front left and right for stereo (bits 0 and 1). */
        if (mask && mask != (channels == 1 ? 4u : 3u)) return 0;
    }
    /* Tag 1 stores integers. Tag 3 uses floating point. Reject 32-bit
     * integers and 64-bit floats even when the alignment looks plausible. */
    if (tag == 1) {
        /* The shared reader handles unsigned bytes. The direct reader
         * handles the two signed widths without loading a module. */
        if (bits != 8 && bits != 16 && bits != 24) return 0;
    } else if (tag != 3 || bits != 32) {
        /* No other combination has a verified conversion to speaker PCM. */
        return 0;
    }
    unsigned int bytes = channels * (bits / 8);
    /* The block alignment is the distance between consecutive frames.
     * A mismatch would move the start of every sample after the first. */
    return little_short(b + 12) == bytes ? bytes : 0;
}
```

</details>

### [`audio_wave`](../src/audio/audio_format.c#L375)

A frame occupying four bytes could mean two signed 16-bit samples
or one float. Keep the channel count from the format section before
the next section overwrites it. A float also selects the shared module.

Try a 24-bit mono WAV containing a list of song credits and 15 bytes of music.
Skip the credits and their padding. Divide 15 by three to get five frames.
The next pad byte has no sound. If the music length is 14, the fifth frame
is incomplete and the caller gets a zero rate.

<details>
<summary>Read the full function</summary>

```c
AudioHeader audio_wave(FILE *file, unsigned int *frame_bytes) {
    /* Reuse the scratch bytes for the file signature and each section.
     * [0,12) RIFF header | [12,20) section name + size | payload | pad
     * fmt payload [0,16) common fields | [16,40) optional extension */
    unsigned char b[40];
    AudioHeader empty = {0};
    /* The RIFF size includes the four letters WAVE. Check before subtracting. */
    if (fread(b, 1, 12, file) != 12 || memcmp(b, "RIFF", 4) ||
        memcmp(b + 8, "WAVE", 4) || audio_little_word(b + 4) < 4) return empty;
    unsigned int left = audio_little_word(b + 4) - 4;
    unsigned int rate = 0, width = 0; /* No usable format until fmt succeeds. */
    /* The next section overwrites b. Remember the speaker count and
     * which reader understands these samples until we reach data. */
    int mono = 0;
    AudioFormat codec = AUDIO_UNKNOWN; /* Zero keeps the direct WAV path. */
    /* Consume at least eight bytes per pass. A limit of 128 headers
     * bounds the work of scanning a file full of empty sections. */
    for (int i = 0; i < 128 && left >= 8; ++i) {
        /* A short header cannot tell us where the next section starts. */
        if (fread(b, 1, 8, file) != 8) return empty;
        unsigned int size = audio_little_word(b + 4);
        left -= 8;
        /* Odd payloads have a pad byte. Check room before rounding up. */
        if (size > left || (size == left && (size & 1))) return empty;
        unsigned int skip = size + (size & 1);
        left -= skip;
        /* Stop at the music. Tags after data do not extend the clock. */
        if (!memcmp(b, "data", 4)) {
            /* Require fmt first, then a nonempty number of whole frames. */
            if (!width || !size || size % width) return empty;
            /* Only the audio worker needs the byte stride for seeking. */
            if (frame_bytes) *frame_bytes = width;
            /* A 960,000-byte mono recording at 8 bits has 960,000 frames.
             * At 48 kHz that gives both tabs a twenty-second duration. */
            return (AudioHeader){rate, size / width, .codec = codec, .mono = mono};
        }
        /* Read the fields once and skip any remaining extension bytes. */
        if (!memcmp(b, "fmt ", 4)) {
            unsigned int take = size < sizeof(b) ? size : sizeof(b);
            /* A second format or incomplete description is ambiguous. */
            if (width || take < 16 || fread(b, 1, take, file) != take) return empty;
            rate = audio_little_word(b + 4);
            width = wave_frame_bytes(b, size);
            /* A known incompatible layout stays visible as Unsupported.
             * Never give FFmpeg a bad header or a clock outside our range. */
            if (!width || (rate != 44100 && rate != 48000))
                return (AudioHeader){.codec = AUDIO_UNSUPPORTED};
            mono = little_short(b + 2) == 1;
            unsigned int bits = little_short(b + 14);
            /* The validated type distinguishes 32-bit float from the
             * rejected 32-bit integer layout. Neither fallback needs
             * to load a module while the user is just browsing. */
            if (bits == 8 || bits == 32) codec = AUDIO_WAV_FFMPEG;
            skip -= take;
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

### [`little_short`](../src/audio/audio_format.c#L304)

In WAV, the pair 18 00 means 24 bits per sample. The byte pair 61 01 in hexadecimal names WMA Standard v2. Reading only 61 would discard the high byte and select the wrong codec.

<details>
<summary>Read the full function</summary>

```c
static unsigned int little_short(const unsigned char *p) {
    /* Each byte is unsigned, so shifting the high byte cannot change its sign. */
    return p[0] | p[1] << 8;
}
```

</details>

### [`asf_text`](../src/audio/audio_format.c#L450)

Count two bytes per letter. Fourteen bytes can hold Kaizin plus its final zero. For a 200-byte title, skip the last ten bytes so the artist begins at the right position.

<details>
<summary>Read the full function</summary>

```c
static int asf_text(FILE *file, unsigned int length, char *out) {
    unsigned char data[190]; /* Two bytes for each of 95 visible letters. */
    unsigned int take = length < sizeof(data) ? length : sizeof(data);
    /* Reject partial character pairs and stop on a truncated field. */
    if ((length & 1) || fread(data, 1, take, file) != take) return 0;
    unsigned int used = 0;
    /* Each pair adds one display character until a zero or the byte limit. */
    for (unsigned int i = 0; i < take; i += 2) {
        unsigned int ch = little_short(data + i);
        /* Some encoders include a terminator in the length. */
        if (!ch) break;
        out[used++] = ch >= 32 && ch < 127 ? (char)ch : '?';
    }
    out[used] = 0;
    /* Long strings can have bytes left after the part that fits on screen. */
    return take == length || !fseek(file, length - take, SEEK_CUR);
}
```

</details>

### [`asf_credits`](../src/audio/audio_format.c#L482)

Two encoders can name the same year WM/Year or date. Match either spelling only when the value is text, so a binary picture can still be skipped in one seek.

Compare the fixed title with the named WM/AlbumTitle field. Each named entry must fit inside its parent object before we can trust the next name.

<details>
<summary>Read the full function</summary>

```c
static int asf_credits(FILE *file, unsigned int left, int named, AudioTags *tags) {
    unsigned char h[10]; /* Five 16-bit lengths precede the ordinary title. */
    /* The first two lengths describe title and author, in that order. */
    if (!named) {
        /* A short table cannot tell us where the author begins. */
        if (left < 10 || fread(h, 1, 10, file) != 10) return 0;
        unsigned int title = little_short(h), author = little_short(h + 2);
        /* Bound both strings before moving the file cursor. */
        return title + author <= left - 10 && asf_text(file, title, tags->title) &&
               asf_text(file, author, tags->artist);
    }
    /* The named object begins with the number of key/value records. */
    if (left < 2 || fread(h, 1, 2, file) != 2) return 0;
    unsigned int count = little_short(h);
    left -= 2;
    /* Cap the work for a corrupt list. Normal albums have a few keys. */
    if (count > 256) return 0;
    /* Read one name and value per pass. Each consumes six header bytes
     * plus its two declared lengths. Stop after the last record. */
    for (unsigned int i = 0; i < count; ++i) {
        char key[96]; /* Only the name lives here. Pictures can stay on disk. */
        /* Two name-length bytes and four value-header bytes must fit. */
        if (left < 6 || fread(h, 1, 2, file) != 2) return 0;
        unsigned int name = little_short(h);
        /* Reject a name extending into the next object. */
        if (name > left - 6 || !asf_text(file, name, key) || fread(h, 1, 4, file) != 4) return 0;
        left -= 6 + name;
        unsigned int size = little_short(h + 2);
        /* A value can never borrow bytes from the following object. */
        if (size > left) return 0;
        left -= size;
        char *field = NULL;
        /* Only type zero is text. Use album artist only as a fallback. */
        if (little_short(h) == 0) {
            /* Match known keys without guessing what a binary field means. */
            if (!strcasecmp(key, "WM/AlbumTitle")) field = tags->album;
            /* Use a named title when the fixed section was missing or shorter. */
            else if (!strcasecmp(key, "Title")) field = tags->title;
            /* Prefer a track performer over the album-wide credit. */
            else if (!strcasecmp(key, "Author")) field = tags->artist;
            /* Inspection keeps both credits. Playback needs just a fallback. */
            else if (!strcasecmp(key, "WM/AlbumArtist"))
                field = tags->credits ? tags->credits->album_artist : !tags->artist[0] ? tags->artist : NULL;
            /* These optional text descriptors use the same bounded UTF-16 reader. */
            else if (tags->credits) {
                /* Pick one destination, leaving unrecognized names for the skip below. */
                if (!strcasecmp(key, "WM/Composer")) field = tags->credits->composer;
                /* Keep genre text as written, including multiple styles. */
                else if (!strcasecmp(key, "WM/Genre")) field = tags->credits->genre;
                /* Preserve a date even when only the year is available. */
                else if (!strcasecmp(key, "WM/Year") || !strcasecmp(key, "date")) field = tags->credits->date;
                /* Text numbers can include a total such as 4/12. */
                else if (!strcasecmp(key, "WM/TrackNumber")) field = tags->credits->track;
                /* PartOfSet names the disc within a box set. */
                else if (!strcasecmp(key, "WM/PartOfSet")) field = tags->credits->disc;
                /* Description is the free-form note beside the song. */
                else if (!strcasecmp(key, "Description")) field = tags->credits->comment;
            }
        }
        /* Reading or skipping must leave the next name aligned. */
        if (field) {
            /* Invalid UTF-16 prevents trusting the remaining fields. */
            if (!asf_text(file, size, field)) return 0;
        } else {
            /* Ignore unrelated credits and embedded images in one jump. */
            if (size && fseek(file, size, SEEK_CUR)) return 0;
        }
    }
    /* The outer reader jumps to the next object's absolute position. */
    return 1;
}
```

</details>

### [`audio_wma`](../src/audio/audio_format.c#L568)

Compare hexadecimal identifiers 0161 and 0162. The first keeps WMA
v2 on the PSP. The second identifies WMA Pro and requests FFmpeg
when the channel count and rate pass inspection.

Follow stream 1 from byte 54 of the stream properties to the rate at byte 58. A second stream or an encrypted stream fails before the audio worker loads a module. The folder scan passes NULL for tags.

<details>
<summary>Read the full function</summary>

```c
AudioHeader audio_wma(FILE *file, AudioTags *tags) {
    AudioFormat fallback = AUDIO_UNKNOWN; /* Zero preserves the native WMA v2 route. */
    unsigned int mono = 0; /* Only the stream description establishes channels. */
    /* ASF stores 16-byte identifiers in the following on-disk order.
     * The length after each identifier includes its own 24-byte header.
     * [0,16) identifier | [16,24) object bytes | [24,end) payload */
    static const unsigned char header[] = "\x30\x26\xb2\x75\x8e\x66\xcf\x11\xa6\xd9\x00\xaa\x00\x62\xce\x6c";
    static const unsigned char properties[] = "\xa1\xdc\xab\x8c\x47\xa9\xcf\x11\x8e\xe4\x00\xc0\x0c\x20\x53\x65";
    static const unsigned char stream[] = "\x91\x07\xdc\xb7\xb7\xa9\xcf\x11\x8e\xe6\x00\xc0\x0c\x20\x53\x65";
    static const unsigned char audio[] = "\x40\x9e\x69\xf8\x4d\x5b\xcf\x11\xa8\xfd\x00\x80\x5f\x5c\x44\x2b";
    static const unsigned char basic[] = "\x33\x26\xb2\x75\x8e\x66\xcf\x11\xa6\xd9\x00\xaa\x00\x62\xce\x6c";
    static const unsigned char extra[] = "\x40\xa4\xd0\xd2\x07\xe3\xd2\x11\x97\xf0\x00\xa0\xc9\x5e\xa8\x50";
    unsigned char h[80]; /* Largest fixed prefix inspected below. */
    AudioHeader empty = {0};
    /* Never carry text over from the previous song. */
    if (tags) *tags = (AudioTags){.credits = tags->credits};
    /* Reject a different container or a header longer than a 32-bit seek. */
    if (fread(h, 1, 30, file) != 30 || memcmp(h, header, 16) || audio_little_word(h + 20)) return empty;
    unsigned int end = audio_little_word(h + 16), count = audio_little_word(h + 24);
    /* Bound both file offsets and the work a folder scan can do per file. */
    if (end > INT32_MAX || end < 30 || count > 128) return empty;
    unsigned int next = 30, rate = 0;
    uint64_t ms = 0; /* Audible milliseconds after removing preroll. */
    /* Each pass advances next by the entire object, including unused data.
     * Stop at the advertised count. Every jump stays inside the header. */
    for (unsigned int i = 0; i < count; ++i) {
        /* A missing length or a high word would invalidate the next offset. */
        if (end - next < 24 || fseek(file, next, SEEK_SET) ||
            fread(h, 1, 24, file) != 24 || audio_little_word(h + 20)) return empty;
        unsigned int size = audio_little_word(h + 16);
        /* Zero-sized objects must never keep us in place. */
        if (size < 24 || size > end - next) return empty;
        next += size;
        size -= 24;
        /* Play duration is in 100 ns ticks. Preroll is already milliseconds. */
        if (!memcmp(h, properties, 16)) {
            /* The 64-bit duration starts at byte 40 of this payload. */
            if (size < 80 || fread(h, 1, 80, file) != 80 || audio_little_word(h + 60)) return empty;
            uint64_t ticks = audio_little_word(h + 40) | (uint64_t)audio_little_word(h + 44) << 32;
            unsigned int delay = audio_little_word(h + 56);
            /* Limit playback to the player's signed millisecond seek range. */
            if (ticks / 10000 <= delay || ticks / 10000 - delay > INT32_MAX) return empty;
            ms = ticks / 10000 - delay;
        } else if (!memcmp(h, stream, 16)) {
            /* Stream 1 must be unencrypted audio with a WAVEFORMATEX
             * description at byte 54. Refuse multiple streams and video. */
            if (rate || size < 72 || fread(h, 1, 72, file) != 72 || memcmp(h, audio, 16) ||
                little_short(h + 48) != 1 || audio_little_word(h + 40) < 18 ||
                audio_little_word(h + 40) > size - 54) return empty;
            unsigned int type = little_short(h + 54), channels = little_short(h + 56);
            /* WMA v2 is still a firmware job. Only accept the stereo
             * block sizes and sample precision that its buffers can hold. */
            if (type == 0x161) {
                /* Malformed v2 data must never be retried with another decoder. */
                if (channels != 2 || !little_short(h + 66) || little_short(h + 66) > 8192 ||
                    little_short(h + 68) != 16) return empty;
            } else {
                /* WAVE identifiers 160 and 162 (hex) mean v1 and Pro.
                 * Voice is 0x0a. Lossless (163) has no decoder here. */
                if (!channels || channels > 2 || (type != 0x160 && type != 0x162 && type != 10)) return empty;
                fallback = type == 0x160 ? AUDIO_WMA1 : type == 0x162 ? AUDIO_WMAPRO : AUDIO_WMAVOICE;
                mono = channels == 1;
            }
            rate = audio_little_word(h + 58);
            /* Other rates cannot use our tested speaker configuration. */
            if (rate != 44100 && rate != 48000) return empty;
        } else if (tags && (!memcmp(h, basic, 16) || !memcmp(h, extra, 16))) {
            /* Browse skips text. The selected song reads only its own tags. */
            if (!asf_credits(file, size, !memcmp(h, extra, 16), tags)) return empty;
        }
    }
    /* A missing duration or audio stream leaves no trustworthy stopping point. */
    if (!rate || !ms) return empty;
    /* Convert time back to pairs so the other readers share the same units. */
    return (AudioHeader){rate, (ms * rate + 500) / 1000, fallback, 0, mono};
}
```

</details>

### [`adts_rate`](../src/audio/audio_format.c#L667)

A half-rate LC header is provisional. Only [a verified SBR opening](implicit-he.md)
lets audio_probe double the clock. Later headers must still report that low rate.
Read the top two bits of byte 2 first. Binary 00 selects Main, 01 selects LC,
10 rejects SSR and 11 selects LTP only for MPEG-4. A rejected header gives
the caller zero, so it must ignore both output pointers.
Read the last bit of byte 2 and the top two bits of byte 3 together.
For Yuseiboushi they form 001, so the decoder gets a mono packet.
Changing those bits to 110 would request six channels and stop the
reader. The channel count never changes the header size. A 417-byte
frame leaves 410 bytes of music, or 408 with a checksum.

<details>
<summary>Read the full function</summary>

```c
static unsigned int adts_rate(const unsigned char *h, unsigned int *size, AudioFormat *profile) {
    /* Require twelve sync bits, layer zero and one raw block. Two
     * blocks would advance the playback clock by twice our estimate. */
    if (h[0] != 255 || (h[1] & 0xf6) != 0xf0 || (h[6] & 3)) return 0;
    unsigned int type = h[2] >> 6; /* ADTS stores the object type minus one. */
    /* SSR needs a separate synthesis check. Type 3 is reserved when
     * byte one's bit 3 indicates MPEG-2. Only MPEG-4 uses 3 for LTP. */
    if (type == 2 || (type == 3 && (h[1] & 8))) return 0;
    /* Join the last bit of byte 2 with the first two of byte 3.
     * For mono, 0 followed by 01 makes 1. Stereo uses 0 then 10. */
    unsigned int channels = ((h[2] & 1) << 2) | (h[3] >> 6);
    unsigned int speed = (h[2] >> 2) & 15; /* Index 4 is 44.1 kHz, 3 is 48 kHz. */
    /* Zero would require a separate channel description. More than
     * two channels would require mixing before speaker output. */
    int half = type == 1 && (speed == 6 || speed == 7);
    /* Only LC can hide an HE extension. Do not promote a low-rate Main
     * or LTP recording just because its clock can be doubled. */
    if ((channels != 1 && channels != 2) || (!half && speed != 3 && speed != 4)) return 0;
    unsigned int total = ((h[3] & 3) << 11) | (h[4] << 3) | (h[5] >> 5);
    unsigned int header = h[1] & 1 ? 7 : 9; /* Optional two-byte CRC follows. */
    /* Reject zero audio and oversized frames before writing to the module. */
    if (total <= header || total - header > AAC_PACKET_BYTES) return 0;
    *size = total - header;
    /* Only LC stays on the PSP hardware path. Main and LTP use the
     * same raw blocks as the existing FAAD2 adapter for M4A songs. */
    *profile = type == 0 ? AUDIO_AAC_MAIN : type == 3 ? AUDIO_AAC_LTP : AUDIO_ADTS;
    /* Pass half rates only to the first packet check or to compare
     * with a previously verified HE stream during playback. */
    if (half) return speed == 7 ? 22050 : 24000;
    /* The caller can reserve the channel without guessing from bitrate. */
    return speed == 4 ? 44100 : 48000;
}
```

</details>

### [`adts_packet`](../src/audio/audio_format.c#L712)

On row 111 compare the 24 kHz mono core with the expected 48 kHz stereo result. Both describe the same song. Compare a complete packet followed by no bytes with one followed by three header bytes. Only the former can advance to the next song. Any change in rate, profile or number of channels stops playback, even when skipping a packet to reach a bookmark.

<details>
<summary>Read the full function</summary>

```c
int adts_packet(FILE *file, const AudioHeader *expected, unsigned char *packet) {
    unsigned char h[7], crc[2]; /* Only the fixed seven bytes are mandatory. */
    size_t got = fread(h, 1, sizeof(h), file);
    /* Ending exactly between frames is the only normal end of an ADTS song. */
    if (!got && feof(file) && !ferror(file)) return 0;
    unsigned int size;
    AudioFormat profile; /* Valid only after the header gives a positive rate. */
    /* The ADTS fields describe the stored LC core. For example,
     * Biri-Biri is 24 kHz mono here and 48 kHz stereo at the speakers. */
    int he = expected->codec == AUDIO_HE1 || expected->codec == AUDIO_HE2;
    unsigned int core = he ? expected->rate / 2 : expected->rate;
    int mono = expected->mono || expected->codec == AUDIO_HE2;
    /* Even a skipped packet must agree with the open decoder. Test the
     * length first so a truncated header cannot expose unread bytes. */
    if (got != sizeof(h) || !core ||
        adts_rate(h, &size, &profile) != core || profile != (he ? AUDIO_ADTS : expected->codec) ||
        ((h[3] >> 6) == 1) != mono) return -1;
    /* When protection is present, skip the checksum. It is not sound. */
    if (!(h[1] & 1) && fread(crc, 1, 2, file) != 2) return -1;
    unsigned char discard[AAC_PACKET_BYTES]; /* Temporary on the worker stack. */
    /* Read exactly the advertised bytes. A short read invalidates the song. */
    if (fread(packet ? packet : discard, 1, size, file) != size) return -1;
    /* The decoder can inspect the whole window. Clear the unused end only
     * when a decoder will receive this packet. Skipped data stays private. */
    if (packet) memset(packet + size, 0, AAC_PACKET_BYTES - size);
    /* A positive count advances the caller by one packet, 2,048 pairs for HE or 1,024 otherwise. */
    return size;
}
```

</details>

### [`audio_atrac`](../src/audio/audio_format.c#L172)

Try 192 bytes in each generation. ATRAC3 reports LP4. A plus recording keeps AT3+ because the header identifies the generation before the size is interpreted.

For MiniDisc, one channel means one 212-byte sound unit. Keep
MONO with the duration. The other ATRAC readers admit stereo only.

In a 44.1 kHz OMA, 20 30 gives 48 groups of eight bytes, or 384. Now try 28 FF in a plus file. Add one group before multiplying, giving 2,048 bytes. A file ending one byte early cannot supply a whole packet.

<details>
<summary>Read the full function</summary>

```c
AudioHeader audio_atrac(FILE *file, AtracLayout *layout) {
    AudioHeader empty = {0}; /* A missing rate keeps the decoder unloaded. */
    unsigned char h[96]; /* Reuse the EA3 header space for RIFF and AEA. */
    unsigned int bytes = 0, size = 0; /* Bytes per packet and total sound bytes. */
    int plus = 0; /* The two generations have different output lengths. */
    /* Bound all later jumps by the physical file, including a final packet
     * missing because the Memory Stick copy was interrupted. */
    if (fseek(file, 0, SEEK_END)) return empty;
    long end = ftell(file);
    /* A negative length also catches an offset outside the PSP seek range. */
    if (end < 12 || end > INT32_MAX || fseek(file, 0, SEEK_SET) ||
        fread(h, 1, 12, file) != 12) return empty;
    /* An AEA header begins with its own size in little-endian order.
     * Byte 264 gives the number of ears. Some writers put an estimated
     * unit count beside it, so use the complete packets on disk instead. */
    if (audio_little_word(h) == 2048) {
        /* A missing channel byte or a header without sound cannot play. */
        if (end <= 2048 || fseek(file, 264, SEEK_SET)) return empty;
        int channels = fgetc(file);
        /* Stereo contains two successive sound units. For mono the
         * decoder will duplicate each sample into the other speaker. */
        if (channels != 1 && channels != 2) return empty;
        bytes = 212 * channels;
        size = end - 2048;
        /* Refuse a half-written unit before publishing a playable rate. */
        if (size % bytes || fseek(file, 2048, SEEK_SET)) return empty;
        *layout = (AtracLayout){AUDIO_AT1, bytes, 512, size / bytes};
        /* A mono packet still lasts 512 pairs. Each AEA sound unit
         * belongs to one channel. A single
         * 212-byte unit per packet earns the MONO label. */
        return (AudioHeader){44100, (uint64_t)layout->packets * 512, .mono = channels == 1};
    }
    /* A .at3 normally wraps its packets in a WAVE file. */
    if (!memcmp(h, "RIFF", 4) && !memcmp(h + 8, "WAVE", 4)) {
        unsigned int left = audio_little_word(h + 4); /* Includes WAVE. */
        /* The four letters were just consumed. Reject a borrowed length
         * from another file before subtracting them from the unsigned size. */
        if (left < 4 || left > (unsigned long)end - 8) return empty;
        left -= 4;
        /* Consume a section header and its padded payload on each pass.
         * Stop at music or when even a header no longer fits. */
        while (left >= 8) {
            /* No partial label can give us a trustworthy next offset. */
            if (fread(h, 1, 8, file) != 8) return empty;
            unsigned int n = audio_little_word(h + 4);
            left -= 8;
            /* Check the section before rounding odd lengths to even. */
            if (n > left) return empty;
            /* Keep the cursor at packet zero. A missing fmt fails below. */
            if (!memcmp(h, "data", 4)) {
                size = n;
                break;
            }
            unsigned int padded = n + (n & 1); /* An odd label has a spare byte. */
            unsigned int read = 0; /* Unknown labels are skipped in full. */
            /* The extended WAVE tag also appears on ordinary PCM. Its
             * 16-byte identifier must specifically name ATRAC3plus. */
            if (!memcmp(h, "fmt ", 4)) {
                static const unsigned char guid[16] = {
                    0xbf,0xaa,0x23,0xe9,0x58,0xcb,0x71,0x44,
                    0xa1,0x19,0xff,0xfa,0x01,0xe4,0xce,0x62
                };
                read = n < 40 ? n : 40;
                /* Reject duplicate formats, mono and any other clock rate. */
                if (bytes || read < 16 || fread(h, 1, read, file) != read ||
                    h[2] != 2 || h[3] || audio_little_word(h + 4) != 44100) return empty;
                plus = read == 40 && h[0] == 0xfe && h[1] == 0xff && !memcmp(h + 24, guid, 16);
                /* Little-endian 70 02 is the older ATRAC3 tag. */
                if (!plus && (h[0] != 0x70 || h[1] != 2)) return empty;
                bytes = h[12] | h[13] << 8;
                /* A zero size would allow division by zero at the end. */
                if (!bytes) return empty;
            }
            /* Skip only the bytes still unread, including any pad byte. */
            if (padded > left || fseek(file, padded - read, SEEK_CUR)) return empty;
            left -= padded;
        }
    } else {
        /* OMA credits store four groups of seven bits, largest group first.
         * An absent tag means the audio header starts at byte zero. */
        unsigned int offset = 0;
        /* Some writers use the ordinary ID3 spelling for the same layout. */
        if (!memcmp(h, "ea3", 3) || !memcmp(h, "ID3", 3)) {
            /* An eighth bit is illegal in the length and could move us
             * past the beginning of a perfectly good audio header. */
            if ((h[6] | h[7] | h[8] | h[9]) & 128) return empty;
            offset = 10 + (h[6] << 21 | h[7] << 14 | h[8] << 7 | h[9]);
            /* Version four may put another ten bytes after the credits. */
            if (h[3] == 4 && (h[5] & 16)) offset += 10;
        }
        /* FF FF marks unprotected audio. Refuse encrypted data and
         * unfamiliar versions before interpreting the codec fields. */
        if (offset + sizeof(h) > (unsigned long)end || fseek(file, offset, SEEK_SET) ||
            fread(h, 1, sizeof(h), file) != sizeof(h) || memcmp(h, "EA3", 3) ||
            h[4] || h[5] != 96 || h[6] != 255 || h[7] != 255 ||
            h[32] > 1 || h[34] >> 5 != 1) return empty;
        plus = h[32];
        /* Bits 2 through 4 describe the channel layout on plus recordings. */
        if (plus && ((h[34] >> 2) & 7) != 2) return empty;
        bytes = (((h[34] & 3) << 8 | h[35]) + plus) * 8;
        size = end - offset - sizeof(h);
    }
    /* Limit the PSP input row to 2 KiB. ATRAC3 has three standard
     * packet lengths. A short tail or empty track is never playable. */
    if ((plus ? bytes < 8 || bytes > 2048 || bytes % 8 :
                bytes != 192 && bytes != 304 && bytes != 384) ||
        !size || size % bytes) return empty;
    unsigned int pairs = plus ? 2048 : 1024; /* Stereo instants per packet. */
    /* Both wrappers now give us a verified packet length. Check the
     * generation first because a plus packet can also be 192 bytes.
     * A shorter ATRAC3 packet changes the bitrate, never the clock. */
    AudioFormat variant = AUDIO_AT3PLUS;
    if (!plus) {
        /* The size check above leaves only three choices. A packet
         * matching neither LP4 nor 105 must be the 384-byte LP2. */
        variant = bytes == 192 ? AUDIO_AT3_LP4 :
                  bytes == 304 ? AUDIO_AT3_105 : AUDIO_AT3_LP2;
    }
    *layout = (AtracLayout){variant, bytes, pairs, size / bytes};
    /* Count in 64 bits so a long recording cannot wrap to a short time. */
    return (AudioHeader){44100, (uint64_t)layout->packets * pairs};
}
```

</details>

### [`audio_probe`](../src/audio/audio_format.c#L845)

A 192 kb/s AC-3 packet at 48 kHz holds 768 bytes. A 767-byte
file fails before FFmpeg can conceal a missing byte. Without this
check the queue can skip a damaged song as if it finished normally.

The two high bits in byte 3 have different meanings. Binary 11
means mono in MP3. In supported ADTS files binary 01 means mono.
FLAC instead stores one less than the channel count. In all three
cases return a single flag for the screens to use.

An Ogg file begins with a page header. Look for packet type 1 and the word vorbis before reading its speed. A file starting with OpusHead inside that page gets [OPUS](opus-playback.md). The [Ogg reader](vorbis-playback.md#audio_ogg) skips video headers while looking for that packet. For Matroska and WebM, follow the [audio track](matroska.md#music_track)
instead. Leave a missing or damaged rate blank.

For a WAV row, pass a null pointer to [audio_wave](#audio_wave).
Browse only needs the rate and length. Playback opens its own file and
asks for the frame width as well, so a bookmark uses the right distance.

For FLAC, follow [one real recording](007-formats.md#flac-recordings).
The low bit of byte 20 holds the high bit of the stored depth. Combine
it with the top four bits of byte 21, then add one. That distinguishes
24-bit audio from 16-bit audio without touching the sample count.

<details>
<summary>Read the full function</summary>

```c
AudioHeader audio_probe(FILE *file, AudioFormat format) {
    /* A caller interested in duration alone can discard the layout. */
    if (format == AUDIO_AT1 || format == AUDIO_AT3 || format == AUDIO_AT3PLUS) {
        AtracLayout layout;
        return audio_atrac(file, &layout);
    }
    /* Browse skips ASF credits and never loads the WMA module. */
    if (format == AUDIO_WMA) return audio_wma(file, NULL);
    /* Browse needs a rate without opening the decoder or reading tags. */
    if (format == AUDIO_AAC) return m4a_header(file, NULL, NULL, NULL);
    /* WAV has a variable number of sections before its audio. */
    if (format == AUDIO_WAV) return audio_wave(file, NULL);
    unsigned char h[42]; /* Four signature bytes, four block bytes and all 34 STREAMINFO bytes. */
    AudioHeader empty = {0};
    /* Known raw streams can show a rate without borrowing FFmpeg's heap.
     * Parse familiar headers here. Other layouts leave
     * unverified fields empty and go through the shared reader on Play. */
    if (audio_uses_ffmpeg(format)) {
        /* These fixed prefixes cover the rates in the comparison album. */
        if (fread(h, 1, 32, file) != 32) return empty;
        /* WavPack stores total pairs at byte 12 and a rate index in
         * flag bits 23..26. All ones means an unknown total length. */
        if (format == AUDIO_WV && !memcmp(h, "wvpk", 4)) {
            unsigned int flags = audio_little_word(h + 24), index = (flags >> 23) & 15;
            unsigned int pairs = audio_little_word(h + 12);
            return (AudioHeader){index == 9 ? 44100 : index == 10 ? 48000 : 0,
                                 pairs == UINT32_MAX ? 0 : pairs, .mono = !!(flags & 4)};
        }
        /* TTA stores channels at byte six, then bit depth, Hz and sample count. */
        if (format == AUDIO_TTA && !memcmp(h, "TTA1", 4))
            return (AudioHeader){audio_little_word(h + 10), audio_little_word(h + 14),
                                 .mono = little_short(h + 6) == 1};
        /* For MPEG-1 Layer II the high four bits in byte two choose
         * kilobits per second. The next two choose the sample clock. */
        if (format == AUDIO_MP2 && h[0] == 255 && (h[1] & 254) == 252) {
            static const unsigned short kbps[] = {0,32,48,56,64,80,96,112,128,160,192,224,256,320,384,0};
            unsigned int index = (h[2] >> 2) & 3, speed = kbps[h[2] >> 4];
            /* Free format and other clocks need a more detailed parser. */
            if (!speed || index > 1 || fseek(file, 0, SEEK_END)) return empty;
            long size = ftell(file);
            unsigned int hz = index ? 48000 : 44100;
            /* Eight bits per byte divided by 1,000 gives a factor of 1/125. */
            if (size <= 0) return empty;
            return (AudioHeader){hz, (uint64_t)size * hz / (125 * speed), .mono = (h[3] >> 6) == 3};
        }
        /* AC-3 frame size codes come in pairs. At 48k each frame of
         * 1,536 pairs lasts 32 ms. For example 192 kb/s means 768 bytes.
         * At 44.1k the padding bit adds one 16-bit word to some frames. */
        if (format != AUDIO_AC3 || h[0] != 11 || h[1] != 119 || h[5] >> 3 > 8 ||
            (h[4] >> 6) > 1 || (h[4] & 63) > 37 || fseek(file, 0, SEEK_END)) return empty;
        static const unsigned short rates[] = {32,40,48,56,64,80,96,112,128,160,
                                                192,224,256,320,384,448,512,576,640};
        unsigned int speed = rates[(h[4] & 63) >> 1];
        unsigned int hz = h[4] & 64 ? 44100 : 48000;
        unsigned int bytes = hz == 48000 ? 4 * speed : 2 * (320 * speed / 147 + (h[4] & 1));
        long size = ftell(file);
        /* The old decoder can conceal missing data. Reject a short first
         * frame and incomplete fixed-length tracks before it can do so. */
        if (size < (long)bytes || (hz == 48000 && size % bytes)) return empty;
        return (AudioHeader){hz, (uint64_t)size * hz / (125 * speed), .mono = (h[6] >> 5) == 1};
    }
    /* Browse stops as soon as we know the rate. Only the chosen song
     * needs a second search for the page that contains its credits. */
    if (format == AUDIO_CONTAINER) {
        /* Read the actual container marker. A renamed file must go
         * through the same reader here and on the playback thread. */
        if (matroska_candidate(file)) return matroska_header(file, NULL, NULL);
        return audio_ogg(file, NULL);
    }
    /* FLAC packs speed and sample count into a shared eight-byte field. */
    if (format == AUDIO_FLAC) {
        /* A partial STREAMINFO cannot confirm a song. Bit 7 of the
         * block type marks the final metadata block, so ignore it. */
        if (fread(h, 1, sizeof(h), file) != sizeof(h) || memcmp(h, "fLaC", 4) ||
            (h[4] & 127) || h[5] || h[6] || h[7] != 34) return empty;
        /* Block sizes put the high byte first. 12 00 in hexadecimal
         * means 18 × 256 = 4,608 samples in each channel. */
        unsigned int minimum = h[8] << 8 | h[9];
        unsigned int maximum = h[10] << 8 | h[11];
        /* STREAMINFO packs the fields across byte boundaries.
         *
         * [18,20)    byte 20     byte 21     [22,26)
         * 16 R bits  RRRR CCCD   DDDD NNNN   32 N bits
         *
         * R is the rate. C and D store one less than the real channel
         * count and depth. For 24-bit stereo they contain 1 and 23.
         * N counts instants of sound, independent of channel count. */
        unsigned int rate = h[18] << 12 | h[19] << 4 | h[20] >> 4;
        unsigned int channels = ((h[20] >> 1) & 7) + 1;
        unsigned int bits = (((h[20] & 1) << 4) | (h[21] >> 4)) + 1;
        /* Use the same limits as the decoder even if playback has not
         * started. A 96 kHz track is still music. Keep the refusal
         * separate from the short read above so the listener can tell. */
        if (!flac_format_supported(rate, channels, bits, minimum, maximum))
            return (AudioHeader){.codec = AUDIO_UNSUPPORTED};
        /* Start with the four high bits of the 36-bit sample count. */
        unsigned long long count = h[21] & 15;
        /* Each byte contributes eight more bits, ending just before the MD5. */
        for (int i = 22; i < 26; ++i) count = count << 8 | h[i];
        /* A mono FLAC will fill both speaker slots from one sample.
         * Remember the original layout before that duplication. */
        return (AudioHeader){rate, count, .mono = channels == 1};
    }
    /* Both MP3 and ADTS can begin with a ten-byte ID3 header. */
    if ((format != AUDIO_MP3 && format != AUDIO_ADTS) || fread(h, 1, 10, file) != 10) return empty;
    unsigned int first = 0; /* Absolute byte offset of the first audio header. */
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
        first = 10 + skip;
        size_t need = format == AUDIO_ADTS ? 7 : 4;
        /* A failed jump or missing packet leaves no reliable rate. */
        if (fseek(file, first, SEEK_SET) || fread(h, 1, need, file) != need) return empty;
    }
    /* The audio worker will recheck the header and consume the whole
     * packet. Leave the cursor at its first byte even for untagged AAC. */
    if (format == AUDIO_ADTS) {
        unsigned int size;
        AudioFormat profile; /* The filename describes the wrapper only. */
        unsigned int rate = adts_rate(h, &size, &profile);
        /* No valid header means neither output parameter can be used. */
        if (!rate) return empty;
        unsigned int mono = (h[3] >> 6) == 1; /* Layout before stereo reconstruction. */
        /* Ordinary LC needs no second read. Half-rate LC requires
         * evidence in the compressed packet after the optional checksum. */
        if (rate == 22050 || rate == 24000) {
            long start = first + ((h[1] & 1) ? 7 : 9);
            /* A failed seek or read must leave this file eligible for retry. */
            if (fseek(file, start, SEEK_SET)) return empty;
            profile = aac_implicit(file, size, rate * 2, mono);
            /* A short read cannot establish a permanent format limitation. */
            if (profile == AUDIO_UNKNOWN) return empty;
            /* An unverified extension must never double a plain LC clock. */
            if (profile == AUDIO_UNSUPPORTED) return (AudioHeader){.codec = profile};
            rate *= 2;
            /* The single compressed channel in v2 becomes two different ears. */
            if (profile == AUDIO_HE2) mono = 0;
        }
        /* Restore the very first header so the decoder gets its settings. */
        if (fseek(file, first, SEEK_SET)) return empty;
        /* No duration table here. Keep the clock and verified output layout. */
        return (AudioHeader){rate, 0, .codec = profile, .mono = mono};
    }
    /* A Layer III frame starts with eleven one bits. Version bits
     * 10 or 00 identify MPEG-2 or 2.5. Our MP3 reader expects MPEG-1.
     * Ignore the checksum bit and reject reserved rate and bitrate
     * fields as evidence, since ordinary tag padding is not a song. */
    if (h[0] == 255 && ((h[1] & 254) == 0xf2 || (h[1] & 254) == 0xe2) &&
        (h[2] & 12) != 12 && (h[2] >> 4) != 15)
        return (AudioHeader){.codec = AUDIO_UNSUPPORTED};
    /* Require MPEG-1 Layer III. The last bit only signals a checksum. */
    if (h[0] != 255 || (h[1] & 254) != 250) return empty;
    /* Bits 3 and 2 select the rate. Index three is reserved. */
    static const unsigned int rates[] = {44100, 48000, 32000, 0};
    unsigned int rate = rates[(h[2] >> 2) & 3];
    /* In MP3 the top two bits of byte 3 give the channel mode.
     * Only binary 11 is mono. Joint stereo still carries two ears.
     * A reserved speed leaves every header-derived badge blank. */
    if (!rate) return empty;
    return (AudioHeader){rate, 0, .mono = (h[3] >> 6) == 3};
}
```

</details>

### [`flac_format_supported`](../src/audio/flac_format.c#L26)

Try a 24-bit mono recording at 48,000 Hz with 4,096 samples per block.
Every condition holds. Change the block size to 8,192 and the last test
fails. Browse shows Unsupported and playback rejects the file
before any samples reach the speakers. Both workers use this check with
numbers they read independently, so pressing × early gives the same answer.

<details>
<summary>Read the full function</summary>

```c
int flac_format_supported(unsigned int rate, unsigned int channels, unsigned int bits,
                          unsigned int minimum, unsigned int maximum) {
    /* Every line must hold. The last comparison protects the fixed
     * frame buffer even if the file advertises a much larger block. */
    return (rate == 44100 || rate == 48000) &&
           (channels == 1 || channels == 2) &&
           (bits == 16 || bits == 24) &&
           minimum >= 16 && minimum <= maximum && maximum <= FLAC_MAX_PAIRS;
}
```

</details>

### [`flac_header`](../src/modules/codecs/flac.c#L58)

For Aisai, libFLAC reports one channel, 24 bits per sample and
48,000 samples per second. Remember all three before a seek can
deliver a frame. If the maximum block size is too large, leave the
rate at zero so Open fails before any sample can be copied.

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
    /* Cross can arrive before the badge scan. Check the file ourselves.
     * Leaving rate at zero makes flac_open reject an unsupported song. */
    if (!flac_format_supported(info->sample_rate, info->channels, info->bits_per_sample,
                               info->min_blocksize, info->max_blocksize)) return;
    rate = info->sample_rate;
    channel_count = info->channels;
    depth = info->bits_per_sample;
    /* FLAC counts samples per channel. A mono sample also makes one
     * stereo pair, so duplicating it does not change the song length. */
    remaining = info->total_samples;
    known_length = remaining != 0;
}
```

</details>

### [`flac_frame`](../src/modules/codecs/flac.c#L92)

Take the 24-bit test value 0x200080. Keeping the low two bytes would
give 0x0080, only 128. Shift eight places to the right first and the
result is 0x2000, or 8,192. A negative sample keeps its sign. For mono,
both pointers read the same array and slots six and seven receive the
same value. A later frame claiming a different number of channels fails
before the code takes either address.

<details>
<summary>Read the full function</summary>

```c
static FLAC__StreamDecoderWriteStatus flac_frame(const FLAC__StreamDecoder *decoder,
        const FLAC__Frame *frame, const FLAC__int32 * const channels[], void *context) {
    (void)decoder;
    (void)context;
    const FLAC__FrameHeader *h = &frame->header;
    /* Reject a changed layout before taking a channel address. A short
     * frame after seeking or at the end is safe if it fits our buffer. */
    if (!rate || h->channels != channel_count || h->bits_per_sample != depth ||
        h->sample_rate != rate || !h->blocksize || h->blocksize > FLAC_MAX_PAIRS)
        return FLAC__STREAM_DECODER_WRITE_STATUS_ABORT;
    /* Mono has only array 0, so both pointers read it. For stereo the
     * last array is 1. Neither pointer survives this callback.
     *
     * mono    [A B C]         -> [A A B B C C]
     * stereo  [A B C] [a b c] -> [A a B b C c]
     */
    const FLAC__int32 *left = channels[0];
    const FLAC__int32 *right = channels[channel_count - 1];
    /* PSP GCC preserves the sign on a signed right shift. Dropping
     * eight bits maps -8,388,608 to -32,768 and 8,388,607 to 32,767.
     * A shift of zero preserves every bit of 16-bit input. */
    unsigned int shift = depth - 16;
    /* Each instant fills two slots, up to the last sample of this frame.
     * Pair 3 occupies slots 6 and 7, even when the source is mono. */
    for (unsigned int i = 0; i < h->blocksize; ++i) {
        decoded[2 * i] = (int16_t)(left[i] >> shift);
        decoded[2 * i + 1] = (int16_t)(right[i] >> shift);
    }
    /* Give flac_read the whole converted range, starting at pair zero. */
    first = 0;
    ready = h->blocksize;
    return FLAC__STREAM_DECODER_WRITE_STATUS_CONTINUE;
}
```

</details>

### [`flac_open`](../src/modules/codecs/flac.c#L155)

Five seconds at 48 kHz means skip 240,000 pairs. Reset the frame cursor before asking libFLAC to seek. Resetting it afterwards could lose the samples returned during that seek.

<details>
<summary>Read the full function</summary>

```c
static int flac_open(const char *path, unsigned int second) {
    /* A second FLAC reuses the module. Until its own header succeeds
     * it must have no samples, channel pointers or settings to reuse. */
    first = ready = rate = channel_count = depth = 0;
    failed = known_length = 0;
    remaining = 0;
    flac = FLAC__stream_decoder_new();
    /* Stop at the first failure. A successful metadata read calls
     * flac_header and supplies the rate used to interpret the bookmark. */
    if (!flac || FLAC__stream_decoder_init_file(flac, path, flac_frame,
            flac_header, flac_error, NULL) != FLAC__STREAM_DECODER_INIT_STATUS_OK ||
        !FLAC__stream_decoder_process_until_end_of_metadata(flac) || failed) return -1;
    /* Widen before multiplying so a long recording cannot wrap to zero. */
    uint64_t skip = (uint64_t)second * rate;
    /* The shared format check publishes a nonzero rate only on success.
     * A bookmark at or beyond the end also leaves nothing playable. */
    if (!rate || (known_length && skip >= remaining)) return -1;
    /* At zero we are already at the start. An unsuccessful seek must
     * reach the player's normal bookmark recovery instead of restarting. */
    if (skip && (!FLAC__stream_decoder_seek_absolute(flac, skip) || failed)) return -1;
    /* Unknown totals cannot be decremented. Read until the real end. */
    if (known_length) remaining -= skip;
    return rate;
}
```

</details>

### [`flac_read`](../src/modules/codecs/flac.c#L190)

A 4,608-pair frame gives four full blocks and a tail of 512 pairs. Keep that tail until the worker asks for another block. A missing promised frame reports damage.

<details>
<summary>Read the full function</summary>

```c
static int flac_read(int16_t *out) {
    /* Only the last block of a recording with a known length can need
     * fewer pairs. With none remaining the loop makes no further calls. */
    unsigned int want = known_length && remaining < CODEC_PAIRS ? remaining : CODEC_PAIRS;
    unsigned int count = 0;
    /* Each turn consumes available pairs or requests another frame.
     * Stop when the block is full or the library reports an end. */
    while (count < want) {
        /* Ask for a new frame only after using every pair from the last. */
        if (first == ready) {
            /* An early end with a known total means a truncated file.
             * For an unknown total return the final partial block. */
            if (FLAC__stream_decoder_get_state(flac) == FLAC__STREAM_DECODER_END_OF_STREAM) {
                /* With pairs still owed, do not advance to the next track. */
                if (known_length) return -1;
                /* Without a promised total, play the last pairs already copied. */
                break;
            }
            /* Damage must not sound like a normal end and skip to Next. */
            if (!FLAC__stream_decoder_process_single(flac) || failed) return -1;
            /* Recheck the end marker even if the library supplied no pairs. */
            continue;
        }
        unsigned int take = ready - first;
        /* Stop at the output boundary, retaining any tail for next time. */
        if (take > want - count) take = want - count;
        memcpy(out + count * 2, decoded + first * 2, take * 4);
        first += take;
        count += take;
    }
    /* Count real samples before the player pads a very short final block. */
    if (known_length) remaining -= count;
    return count;
}
```

</details>

### [`flac_command`](../src/modules/codecs/flac.c#L240)

The player and library each have their own global data. Save the player’s data register, switch to the library for one call, then restore the original even on a failed file open.

<details>
<summary>Read the full function</summary>

```c
static int flac_command(CodecCommand command, const char *path,
                        unsigned int second, int16_t *output) {
    void *previous;
    __asm__ volatile("move %0, $gp\n\tla $gp, _gp" : "=r"(previous) : : "memory");
    int result = -1; /* Unknown commands and reads without a file fail. */
    /* The caller closes even a partially opened stream on failure. */
    if (command == CODEC_OPEN && !flac) {
        result = flac_open(path, second);
    } else if (command == CODEC_READ && flac) {
        /* Only a live decoder has any samples to lend. */
        result = flac_read(output);
    } else if (command == CODEC_CLOSE) {
        /* Deletion also closes the file. An allocation failure leaves
         * no decoder, so a second Close is safe. */
        if (flac) FLAC__stream_decoder_delete(flac);
        flac = NULL;
        result = 0;
    }
    /* Return to the player's data before giving control back to it. */
    __asm__ volatile("move $gp, %0" : : "r"(previous) : "memory");
    return result;
}
```

</details>

### [`module_start`](../src/modules/codecs/flac.c#L274)

The PSP starts a user module with a copy of two fields. Check the version before writing through the supplied pointer. Only a compatible player gets a callable function and a C runtime.

<details>
<summary>Read the full function</summary>

```c
int module_start(SceSize args, void *argp) {
    CodecLink *link = argp;
    /* Check size before reading the version or following any pointer. */
    if (args != sizeof(*link) || !link || link->version != CODEC_VERSION || !link->entry) return 1;
    /* The C runtime expects a program name. Every song uses an absolute
     * path so the module never relies on its startup directory. */
    char *argv[] = {"flac.prx", NULL};
    __libcglue_init(1, argv);
    *link->entry = flac_command;
    return 0;
}
```

</details>

### [`module_stop`](../src/modules/codecs/flac.c#L296)

The worker must close the file first. Once no decoder remains, the runtime can give back the private heap. A busy module refuses the stop.

<details>
<summary>Read the full function</summary>

```c
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* A busy decoder still needs its heap. Leave the module resident. */
    if (flac) return 1;
    __libcglue_deinit();
    return 0;
}
```

</details>

### [`flac_error`](../src/modules/codecs/flac.c#L136)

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

### [`pcm_init`](../src/audio/pcm_reader.c#L92)

Save the game folder on main. A Memory Stick song may be outside that folder. Only the game’s own codecs directory supplies executable code. A failed directory lookup leaves WAV playable. MP3 needs the adapter in the application folder.

<details>
<summary>Read the full function</summary>

```c
void pcm_init(void) {
    /* Leave room for a separator and the final zero even for a long path. */
    const char suffix[] = "codecs/aac_main.prx";
    if (!getcwd(module_path, sizeof(module_path) - sizeof(suffix))) {
        /* Without the app folder, external decoders cannot load. */
        module_path[0] = 0;
        return;
    }
    size_t length = strlen(module_path);
    /* Keep an empty result unusable and avoid reading before the buffer. */
    if (!length) return;
    /* The device root already includes the slash. Other folders may not. */
    if (module_path[length - 1] != '/') module_path[length++] = '/';
    memcpy(module_path + length, suffix, sizeof(suffix));
    /* Keep the installation folder fixed. Only the worker changes the
     * last twelve characters, choosing aac_main.prx or a shorter name. */
    module_name = module_path + length + sizeof("codecs/") - 1;
}
```

</details>

### [`pcm_release`](../src/audio/pcm_reader.c#L119)

Close the song before stopping the module. Stop releases the private C runtime. Unload releases the instructions. A failed unload retains the ID for a later attempt.

<details>
<summary>Read the full function</summary>

```c
int pcm_release(void) {
    /* A failed start or an earlier successful stop leaves only unload. */
    if (started) {
        int status = 0; /* The module can refuse a stop while still busy. */
        /* Keep the module and its entry together on a failed stop. */
        if (sceKernelStopModule(module_id, 0, NULL, &status, NULL) < 0 || status != 0) return 0;
        started = 0;
        entry = NULL;
        wma_read = NULL;
        aac = (AacDecoder){0};
        atrac = (AtracDecoder){0}; /* Neither code nor data survives unload. */
    }
    /* Only forget the ID after the PSP accepted the unload. */
    if (module_id >= 0 && sceKernelUnloadModule(module_id) >= 0) module_id = -1;
    /* Sony's MP3 service must outlive its caller, mp3.prx. If the
     * firmware refuses to release it, keep its base library too. */
    if (module_id < 0 && mp3_loaded) {
        /* A later cleanup can retry the same service without guessing. */
        if (sceUtilityUnloadModule(PSP_MODULE_AV_MP3) < 0) return 0;
        mp3_loaded = 0;
    }
    /* Return Sony's ATRAC service once our last import has gone. On
     * failure retain both libraries so the next cleanup can retry. */
    if (module_id < 0 && atrac_loaded) {
        /* Unloading the base library now would strand a live decoder. */
        if (sceUtilityUnloadModule(PSP_MODULE_AV_ATRAC3PLUS) < 0) return 0;
        atrac_loaded = 0;
    }
    /* A failed native load can own the library even with no PRX. Never
     * unload the library first while the module can still call it. */
    if (module_id < 0 && av_loaded && sceUtilityUnloadModule(PSP_MODULE_AV_AVCODEC) >= 0)
        av_loaded = 0;
    /* Sleep and track changes both need to know if anything is left. */
    return module_id < 0 && !mp3_loaded && !atrac_loaded && !av_loaded;
}
```

</details>

### [`pcm_load_mp3`](../src/audio/pcm_reader.c#L167)

A failed PRX load can still own two firmware services. Follow the failure branch into pcm_release. Both services must be returned before a retry is safe.

```c
int pcm_load_mp3(Mp3Decoder *decoder) {
    /* Only one module can own the shared slot. Do not replace a live
     * one or search the music folder for an executable. */
    if (!module_path[0] || module_id >= 0 || av_loaded) return -1;
    /* A failed first load did not allocate anything for us. */
    if (sceUtilityLoadModule(PSP_MODULE_AV_AVCODEC) < 0) return -1;
    av_loaded = 1;
    /* Keep the base library available for the streaming service. */
    if (sceUtilityLoadModule(PSP_MODULE_AV_MP3) < 0) goto failed;
    mp3_loaded = 1;
    strcpy(module_name, "mp3.prx"); /* Fits the space reserved by pcm_init. */
    module_id = package_load(module_path, sceKernelLoadModule);
    /* A missing or damaged PRX cannot receive a startup message. */
    if (module_id < 0) goto failed;
    Mp3Link link = {MP3_LINK_VERSION, decoder}; /* PSP copies this pair. */
    int status = -1; /* Require a successful reply from module_start. */
    int result = sceKernelStartModule(module_id, sizeof(link), &link, &status, NULL);
    started = result >= 0 && status == 0;
    /* A partial table could leave us with no way to close the file. */
    if (started && decoder->open && decoder->read && decoder->close) return 1;
failed:
    *decoder = (Mp3Decoder){0};
    /* Return any services already loaded, even on a rejected start. */
    return pcm_release() ? -1 : DECODER_RELEASE_ERROR;
}
```

### [`load_software`](../src/audio/pcm_reader.c#L206)

A second FLAC can reuse the FLAC entry. A Vorbis song needs a different function, so compare the fixed module name before deciding to reuse it. A missing module returns zero so the queue stays on the selected row.

<details>
<summary>Read the full function</summary>

```c
static int load_software(AudioFormat format) {
    /* All module names fit the ten characters reserved by pcm_init.
     * Always replace the old module before using a different decoder. */
    const char *name = format == AUDIO_OPUS ? "opus.prx" :
                       format == AUDIO_VORBIS ? "ogg.prx" : "flac.prx";
    /* One library handles the whole fallback group. A change of format
     * inside that group keeps the module but starts a fresh decoder. */
    if (audio_uses_ffmpeg(format)) name = "ffmpeg.prx";
    /* A second song using the same reader avoids another Memory Stick read. */
    if (entry && !strcmp(module_name, name)) return 1;
    /* Finish any pending cleanup before asking for another copy. */
    if (module_id >= 0) pcm_release();
    /* No safe file location or a module still waiting for disposal. */
    if (!module_path[0] || module_id >= 0) return 0;
    strcpy(module_name, name);
    module_id = package_load(module_path, sceKernelLoadModule);
    /* A missing or mismatched decoder leaves the selection in Error, never Finished. */
    if (module_id < 0) return 0;
    CodecLink link = { CODEC_VERSION, &entry };
    int status = 0; /* The module reports zero when it agrees to stay. */
    int result = sceKernelStartModule(module_id, sizeof(link), &link, &status, NULL);
    started = result >= 0 && status == 0;
    /* A stale or incomplete module cannot be used. Drop its address even
     * if it wrote one before reporting a startup error. */
    if (!started || !entry) {
        entry = NULL;
        pcm_release();
        return 0;
    }
    /* The worker now owns one resident module and can open the file. */
    return 1;
}
```

</details>

### [`prepare_wma`](../src/audio/pcm_reader.c#L249)

Try a missing helper beside the installed player. The file reader starts first, the second load fails and the worker returns the reader. Neither service can be chosen by a song tag.

<details>
<summary>Read the full function</summary>

```c
static int prepare_wma(void) {
    /* The existing debugger launch supplies both imports before main. */
    if (!strncmp(module_path, "host0:", 6)) return 1;
    /* Restrict privileged loading to local installations. A music folder
     * cannot supply a helper through a track name or tag. */
    if (strncmp(module_path, "ms0:/", 5) && strncmp(module_path, "ef0:/", 5)) return 0;
    /* The regular loader can open the user adapter. On the PSP-3000
     * it refused the firmware file itself with 0x80020148. Ask ARK
     * for that file only after the adapter has published its address. */
    strcpy(module_name, "wml.prx");
    /* A failed start can leave a loaded image behind. Release it before
     * returning the error so even a failed first song has a clean retry. */
    if (!psp_service_start(&loader_service, module_path, sceKernelLoadModule, &card_load) || !card_load) {
        card_load = NULL; /* A rejected startup cannot lend a callable address. */
        psp_service_release(&loader_service);
        return 0;
    }
    strcpy(module_name, "wmb.prx"); /* Fixed name beside the player. */
    /* If the reader is absent, skip the kernel request entirely. */
    if (psp_service_start(&asf_service, "flash0:/kd/libasfparser.prx", card_load, NULL) &&
        psp_service_start(&boot_service, module_path, card_load, NULL)) return 1;
    /* A partial launch cannot supply the two imports. Undo only our work. */
    psp_service_release(&boot_service);
    psp_service_release(&asf_service);
    card_load = NULL; /* Nothing may call the adapter once it stops. */
    psp_service_release(&loader_service);
    return 0;
}
```

</details>

### [`pcm_shutdown`](../src/audio/pcm_reader.c#L286)

Suppose the last song used WMA. A normal song change can reuse
the parser. Sleep and exit must release that parser and the service
that loaded it. A decoder still running can call both, so leave them
alive in that case and return zero. Main checks this result before
requesting sleep.

<details>
<summary>Read the full function</summary>

```c
int pcm_shutdown(void) {
    /* A stuck decoder can still call both services. Leave them intact. */
    if (!pcm_release()) return 0;
    psp_service_release(&boot_service);
    psp_service_release(&asf_service);
    card_load = NULL; /* Nothing may call the adapter once it stops. */
    psp_service_release(&loader_service);
    /* A negative ID means the service was unused or has been returned.
     * A refused unload must keep us from asking for immediate sleep. */
    return boot_service.id < 0 && asf_service.id < 0 && loader_service.id < 0;
}
```

</details>

### [`open_wma`](../src/audio/pcm_reader.c#L310)

Follow a selection from its card path to the module under the application folder. A missing ASF service stops setup before the audio library loads. The user can still select an MP3. See [the startup walkthrough](wma-startup.md) for the difference between PSPLink and the card.

<details>
<summary>Read the full function</summary>

```c
static int open_wma(const char *path, unsigned int second) {
    /* The temporary firmware helper and parser are verified on 6.61.
     * Never attempt a new load while a previous stop is still pending. */
    if (!module_path[0] || module_id >= 0 || av_loaded ||
        sceKernelDevkitVersion() != 0x06060110) return -1;
    FILE *file = fopen(path, "rb");
    /* Removing a file after Browse should leave its row in error. */
    if (!file) return -1;
    AudioHeader header = audio_wma(file, NULL);
    fclose(file);
    /* Reject an unsupported stream or a position beyond its last sample. */
    if (audio_uses_ffmpeg(header.codec) || !header.rate || second > INT32_MAX / 1000 ||
        (uint64_t)second * header.rate >= header.frames) return -1;
    /* Browsing, unsupported files and invalid bookmarks stop before
     * this point. Only an actual WMA open can start the two services. */
    if (!prepare_wma()) return -1;
    /* The user module imports Sony's audio functions. Keep the library
     * alive until after the decoder has returned its private memory. */
    if (sceUtilityLoadModule(PSP_MODULE_AV_AVCODEC) < 0) return -1;
    av_loaded = 1;
    strcpy(module_name, "wma.prx"); /* Fits the space reserved by pcm_init. */
    module_id = package_load(module_path, sceKernelLoadModule);
    /* A bad WMA module or absent ASF reader can prevent loading. The common
     * cleanup below still releases the base audio library. */
    if (module_id >= 0) {
        WmaLink link = { CODEC_VERSION, &wma_read, path, header.rate, second, header.frames };
        int status = -1;
        int result = sceKernelStartModule(module_id, sizeof(link), &link, &status, NULL);
        started = result >= 0 && status == 0;
        /* Only a live module may supply an address to call on the worker. */
        if (started && wma_read) return header.rate;
    }
    wma_read = NULL;
    pcm_release();
    /* The player displays Cannot play and leaves the selection in place. */
    return -1;
}
```

</details>

### [`open_atrac`](../src/audio/pcm_reader.c#L360)

Trace the first second of an LP2 recording. Packet 43 starts at 44,032 pairs. The small difference from 44,100 lets playback start on a packet boundary. On a failed module load, follow pcm_close through the two firmware releases.

<details>
<summary>Read the full function</summary>

```c
static int open_atrac(const char *path, unsigned int second) {
    /* Never replace a live callback or load code from the music folder. */
    if (!module_path[0] || module_id >= 0 || av_loaded) return -1;
    music = fopen(path, "rb");
    /* Nothing has been reserved if the song disappeared from the card. */
    if (!music) return -1;
    AudioHeader header = audio_atrac(music, &track);
    uint64_t position = (uint64_t)second * header.rate; /* Stereo pairs. */
    /* Reject bad input and stale positions before dividing by packet size. */
    if (!header.rate || position >= header.frames) goto failed;
    unsigned int skip = position / track.pairs;
    /* The reader bounded the entire payload to the range of a signed seek. */
    if (skip && fseek(music, skip * track.bytes, SEEK_CUR)) goto failed;
    track.packets -= skip;
    /* Original MiniDisc is a CPU codec and needs neither Sony service.
     * The packet layout determines which module owns the input row. */
    if (track.format == AUDIO_AT1) {
        strcpy(module_name, "at1.prx");
    } else {
        /* Each flag records one reservation for cleanup in reverse order. */
        if (sceUtilityLoadModule(PSP_MODULE_AV_AVCODEC) < 0) goto failed;
        av_loaded = 1;
        /* A failed second reservation still owes the first one back. */
        if (sceUtilityLoadModule(PSP_MODULE_AV_ATRAC3PLUS) < 0) goto failed;
        atrac_loaded = 1;
        strcpy(module_name, "at3.prx");
    }
    module_id = package_load(module_path, sceKernelLoadModule);
    /* A rejected module still requires closing the file and any services. */
    if (module_id < 0) goto failed;
    AtracLink link = {CODEC_VERSION, track.bytes, track.pairs, &atrac};
    int status = -1; /* A successful kernel call alone cannot promise sound. */
    int result = sceKernelStartModule(module_id, sizeof(link), &link, &status, NULL);
    started = result >= 0 && status == 0;
    /* Only a complete reply lets pcm_read fill and decode the next row. */
    if (started && atrac.packet && atrac.decode) return header.rate;
failed:
    /* Close the stream and return each successful reservation in reverse
     * order. A failed open keeps the current song selected for retry. */
    pcm_close();
    return -1;
}
```

</details>

### [`open_aac`](../src/audio/pcm_reader.c#L420)

HE bookmarks count 2,048 pairs per packet in both containers. At 48 kHz a ten-second jump skips 234 whole packets. Try row 105. The .aac suffix tells the reader where to find the packet lengths. The LTP code in the header selects FAAD2. The copied module path has room for aac_main.prx. The shorter ssr.prx name fits the same buffer, so Bouto loads only its own worker when its profile is type 3.

Try opening row 61 after row 60. The name aac_main.prx stays the same. The new link says LTP and a new decoder starts with empty prediction history. A failed module load closes both file handles through the common error path.

At ten seconds at 44.1 kHz the worker skips 430 LC sizes or 215 HE sizes
in M4A or MP4. The first cursor can now read the next packet size while the
second stays on the compressed music. If opening that second cursor
fails, the first closes before the decoder loads. Standalone ADTS uses
one cursor and walks the first 430 packets instead.

<details>
<summary>Read the full function</summary>

```c
static int open_aac(const char *path, AudioFormat format, unsigned int second) {
    /* A pending module stop must finish before its slots can be reused. */
    if (!module_path[0] || module_id >= 0 || av_loaded) return -1;
    music = fopen(path, "rb");
    /* Without compressed music there is no reason to load a module. */
    if (!music) return -1;
    AudioHeader header;
    /* Keep one startup message on the stack. An empty tail tells
     * the loader to send only the original fields to ordinary AAC.
     * ELD with SBR and xHE need the original file settings. */
    AacFileLink startup = {0};
    unsigned int warmup = 0; /* Only a mid-song xHE start needs earlier audio. */
    int short_frame = 0; /* Only low-delay M4A or MP4 can request 480 pairs. */
    AudioFormat profile = AUDIO_AAC; /* LC uses the hardware adapter. */
    /* Standalone files carry one size in front of each packet. */
    if (format == AUDIO_ADTS) {
        header = audio_probe(music, format);
        /* Only a verified header leaves us at the first packet. */
        if (!header.rate) goto failed;
        adts = header;
        /* The ADTS wrapper disappears before decoding. Give each
         * module the same profile it would receive from the MP4 reader. */
        if (header.codec != AUDIO_ADTS) profile = header.codec;
        /* At 48 kHz a ten-second HE bookmark skips 234 packets.
         * Using the LC size would skip 468 and nearly double the time. */
        unsigned int pairs = profile == AUDIO_HE1 || profile == AUDIO_HE2 ? AAC_HE_PAIRS : CODEC_PAIRS;
        unsigned int skip = (uint64_t)second * header.rate / pairs;
        /* Advance one whole packet per iteration. Stop before the packet
         * containing the saved second. A new song needs no extra reads. */
        for (unsigned int i = 0; i < skip; ++i) {
            /* A short or damaged stream cannot satisfy this bookmark. */
            if (adts_packet(music, &adts, NULL) <= 0) goto failed;
        }
    } else {
        /* M4A and MP4 store sizes elsewhere. This second cursor
         * can read a length without losing our place in the music. */
        lengths = fopen(path, "rb");
        /* A failed second open still owes the first handle a close. */
        if (!lengths) goto failed;
        header = m4a_header(lengths, NULL, &stream, &startup.file_config);
        profile = header.codec;
        unsigned int pairs = profile == AUDIO_HE1 || profile == AUDIO_HE2 ? AAC_HE_PAIRS : CODEC_PAIRS;
        short_frame = profile == AUDIO_AAC_LD_480 || profile == AUDIO_AAC_ELD_480 ||
                      profile == AUDIO_AAC_ELD_SBR_480;
        /* Ten seconds into row 96 means 441,000 pairs. Skip 918
         * complete packets of 480. Using 512 would skip only 861
         * and the listener would hear part of the previous second. */
        if (short_frame) pairs = AAC_LD_SHORT_PAIRS;
        /* Ordinary LD and ELD still take two packets per LC block. */
        else if (profile == AUDIO_AAC_LD || profile == AUDIO_AAC_ELD ||
                 profile == AUDIO_AAC_ELD_SBR) pairs = AAC_LD_PAIRS;
        uint64_t skip = (uint64_t)second * header.rate;
        /* Count complete packets at the full rate. A near-end bookmark
         * would overshoot by a factor of two using the LC divisor for HE. */
        if (!header.rate || skip >= header.frames ||
            !m4a_position(lengths, music, &stream, skip / pairs,
                          profile == AUDIO_XHE ? &warmup : NULL)) goto failed;
    }
    /* Our PSP rejected the first predicted band in both Main and LTP.
     * ER LTP changes the packet layout but needs the same prediction.
     * Load FAAD2 only for these songs and skip firmware AAC allocation. */
    if (profile == AUDIO_AAC_MAIN || profile == AUDIO_AAC_LTP ||
        profile == AUDIO_AAC_ER_LTP || profile == AUDIO_AAC_ER_LTP_VCB) {
        strcpy(module_name, "aac_main.prx");
    } else if (profile == AUDIO_AAC_SSR) {
        /* Firmware rejects the first gain change. Load the four-band
         * worker only for SSR and release it on the usual close path. */
        strcpy(module_name, "ssr.prx");
    } else if (short_frame || startup.file_config.size || profile == AUDIO_HE2 || profile == AUDIO_AAC_LD || profile == AUDIO_AAC_ELD) {
        /* The PSP centers v2 and rejected the first low-delay packet.
         * xHE also failed on hardware. All four profiles share one FDK module. */
        strcpy(module_name, "he2.prx");
    } else {
        /* LC, HE v1, ER LC and Scalable need the firmware before their modules can
         * resolve its imports. On failure close both file handles. */
        if (sceUtilityLoadModule(PSP_MODULE_AV_AVCODEC) < 0) goto failed;
        av_loaded = 1;
        /* Only ER LC and Scalable need packet translation. Load one adapter
         * for this track. Its tables disappear on the same close path as LC. */
        if (profile == AUDIO_AAC_ER_LC || profile == AUDIO_AAC_ER_VCB)
            strcpy(module_name, "er_lc.prx");
        /* Both base layers can use Sony AAC once the adapter moves
         * the shared window and each channel's sound into LC order. */
        else if (profile == AUDIO_AAC_SCL || profile == AUDIO_AAC_ER_SCL)
            strcpy(module_name, "scalable.prx");
        /* Ordinary AAC and HE still load the smaller original module. */
        else strcpy(module_name, "aac.prx");
    }
    module_id = package_load(module_path, sceKernelLoadModule);
    /* Missing or damaged AAC code leaves the selected song visible in error. */
    if (module_id < 0) goto failed;
    /* The v2 badge describes stereo output. The decoder still needs
     * the single channel stored in its core. For LC and v1 the file
     * and the displayed channel count agree. */
    unsigned int channels = (profile == AUDIO_HE2 || header.mono) ? 1u : 2u;
    startup.base = (AacLink){AAC_LINK_VERSION, header.rate, &aac, profile, channels};
    /* The PSP copies exactly this many bytes. Sending the extended
     * size to LC, for example, would make its module reject startup. */
    unsigned int length = startup.file_config.size ? sizeof(startup) : sizeof(startup.base);
    int status = -1; /* Require the input, output and decoder addresses. */
    int result = sceKernelStartModule(module_id, length, &startup, &status, NULL);
    started = result >= 0 && status == 0;
    /* The first silent decode already needs a valid input and output bank. */
    if (!started || !aac.packet || !aac.decode || !aac.banks) goto failed;
    /* A bookmark inside an xHE chunk depends on earlier audio. Feed
     * one packet per iteration into the idle first bank, without a
     * speaker submission. Stop immediately on damage or lost history. */
    for (unsigned int i = 0; i < warmup; ++i) {
        int bytes = m4a_packet(lengths, music, &stream, aac.packet);
        /* Never play from a different time after a failed warm-up. */
        if (bytes <= 0 || aac.decode(aac.banks[0], bytes) != CODEC_PAIRS) goto failed;
    }
    /* The next packet contains the requested second. */
    return header.rate;
failed:
    /* Both files and any partial module reservation belong to this open.
     * No speaker block has been submitted, so immediate close is safe. */
    pcm_close();
    return -1;
}
```

</details>

### [`read_aac`](../src/audio/pcm_reader.c#L551)

A silent warm-up result does not mean the track ended. Only advance the bank when the hardware has actually written a complete frame.

<details>
<summary>Read the full function</summary>

```c
static int read_aac(int16_t *out) {
    /* Each attempt consumes one packet. Eight silent packets in a row
     * indicate a bad stream. Return control instead of waiting forever. */
    for (int attempt = 0; attempt < 8; ++attempt) {
        /* Both readers supply one raw block. The module adds a fresh
         * seven-byte header only for the hardware HE v1 decoder. */
        int bytes = adts.rate ? adts_packet(music, &adts, aac.packet) :
                              m4a_packet(lengths, music, &stream, aac.packet);
        /* A clean end before any result on this call is normal. An
         * incomplete packet or a stream ending in warm-up is an error. */
        if (bytes <= 0) return attempt ? -1 : bytes;
        int pairs = aac.decode(out, bytes);
        /* Zero alone means warm-up. Pass a real block or an error back. */
        if (pairs) return pairs;
    }
    /* Do not mistake a failed decoder for a finished song. */
    return -1;
}
```

</details>

### [`pcm_close`](../src/audio/pcm_reader.c#L576)

Drain the audio channel first. The module owns a FLAC file, while WAV
opens a stream that this function must close directly. Leave the code
resident for the next song. [pcm_release](#pcm_release) can unload it later.

<details>
<summary>Read the full function</summary>

```c
void pcm_close(void) {
    /* A failed AAC open may have just one cursor. Close each exactly
     * once before unloading the module that lent us its packet buffer. */
    if (lengths) fclose(lengths);
    /* The music cursor has its own independent file handle. */
    if (music) fclose(music);
    lengths = music = NULL;
    adts = (AudioHeader){0}; /* A following M4A must use its own size table. */
    /* Even a malformed WAV can have an open file. Release it before retrying. */
    if (wave) fclose(wave);
    wave = NULL;
    /* A module can close even a partially initialized decoder. */
    if (entry) entry(CODEC_CLOSE, NULL, 0, NULL);
    /* Drain first, then unload all one-song modules, including AT1.
     * Even a failed startup with no callback can leave a module ID.
     * A software module keeps its entry for reuse on the next track. */
    if (av_loaded || (module_id >= 0 && !entry)) pcm_release();
}
```

</details>

### [`pcm_open`](../src/audio/pcm_reader.c#L609)

At 48 kHz a five-second bookmark skips 240,000 pairs. Move 960,000
bytes into a stereo 16-bit WAV or 720,000 into a mono 24-bit WAV.
An invalid header stops the calculation before any division by the frame width. Opus, FLAC or Vorbis asks the loaded module for pair
240,000. Without the module the selection fails before reserving audio.
For a WAV with unsigned bytes or floats, close the direct handle before
opening FFmpeg. This keeps the direct reader from consuming a float
as two integers.

<details>
<summary>Read the full function</summary>

```c
int pcm_open(const char *path, AudioFormat format, unsigned int second) {
    /* A new song has no samples still queued from the previous song. */
    bank = 0;
    /* One Sony reader handles all three generations. The file contents
     * determine which one gets requested from the firmware. */
    if (format == AUDIO_AT1 || format == AUDIO_AT3 || format == AUDIO_AT3PLUS) return open_atrac(path, second);
    /* AAC loads one module per song. Main, LTP, SSR, LD, ELD and v2 own a CPU thread. */
    if (format == AUDIO_AAC || format == AUDIO_ADTS) return open_aac(path, format, second);
    /* Native WMA v2 delivers its own blocks, so it never uses the WAV/FLAC banks. */
    if (format == AUDIO_WMA) return open_wma(path, second);
    AudioHeader header = {0}; /* Only a direct WAV needs this for seeking below. */
    /* Inspect the selected file once, even if its badge has not loaded.
     * A normal 16-bit WAV keeps this handle at the first sample. */
    if (format == AUDIO_WAV) {
        wave = fopen(path, "rb");
        /* A missing file has no trustworthy fallback. */
        if (!wave) return -1;
        header = audio_wave(wave, &wave_bytes);
        /* An unsigned byte or float needs a different conversion. Hand
         * ownership back before FFmpeg opens its own stream, so a failed
         * module load leaves neither a file nor a direct reader behind. */
        if (header.codec == AUDIO_WAV_FFMPEG) {
            fclose(wave);
            wave = NULL;
            format = header.codec;
        }
    }
    int software = format == AUDIO_FLAC || format == AUDIO_VORBIS || format == AUDIO_OPUS;
    /* All fallback formats fill the same pair of speaker banks. */
    software = software || audio_uses_ffmpeg(format);
    /* Only software decoders expose the common Open, Read and Close calls. */
    if (software) {
        /* A missing module affects only this format. */
        if (!load_software(format)) return -1;
        int rate = entry(CODEC_OPEN, path, second, NULL);
        /* Only the two supported stereo rates may reach the PSP channel. */
        if (rate == 44100 || rate == 48000) return rate;
        /* A partial open may own a decoder and a file. Release both. */
        pcm_close();
        return -1;
    }
    /* Never interpret an unknown compressed format as raw samples. */
    if (format != AUDIO_WAV) return -1;
    /* Count time in frames first. Widen before multiplying so an
     * out-of-range bookmark cannot wrap to the start of the song. */
    uint64_t skip = (uint64_t)second * header.rate;
    /* Only a valid header sets wave_bytes. Check it first, then keep
     * the byte offset within the PSP's signed seek range. A failed
     * seek closes the file so the normal bookmark recovery can retry. */
    if (!header.rate || skip >= header.frames || skip > INT32_MAX / wave_bytes ||
        (skip && fseek(wave, (long)(skip * wave_bytes), SEEK_CUR))) {
        pcm_close();
        return -1;
    }
    remaining = header.frames - skip;
    return header.rate;
}
```

</details>

### [`read_wave`](../src/audio/pcm_reader.c#L679)

Take a mono 24-bit sample stored as **80 00 20** in hexadecimal.
The first byte carries the smallest detail. Keep **00 20** and write
it twice. Both speakers receive 8,192. A six-byte frame instead supplies
two different samples, so the second read starts three bytes farther on.
If the last read is short, discard the whole unfinished bank.

<details>
<summary>Read the full function</summary>

```c
static int read_wave(int16_t *out, unsigned int count) {
    /* Reuse 1,536 bytes of audio thread stack for each group. Only
     * the finished bank survives this call. Byte ranges exclude the end.
     *
     * input [0,256 × wave_bytes)    output [0,256 × 4) per group
     * mono16   A B              -> A B A B
     * mono24   x A B            -> A B A B
     * stereo24 x A B y C D      -> A B C D
     */
    enum { GROUP = 256 };
    unsigned char input[GROUP * 6];
    unsigned char *dest = (unsigned char *)out;
    /* Skip the low byte only for 24-bit samples. Mono reads the same
     * two bytes twice. Stereo finds the second sample three bytes later. */
    unsigned int low = wave_bytes == 2 ? 0 : 1;
    unsigned int right = wave_bytes == 6 ? 3 : 0;
    /* Consume one group at a time, shortening the last read to stop
     * exactly before any pad byte or trailing album information. */
    while (count) {
        unsigned int take = count < GROUP ? count : GROUP;
        /* Reject the entire bank on damage. A partial frame must never
         * reach the speakers or trigger an automatic skip to the next song. */
        if (fread(input, wave_bytes, take, wave) != take) return 0;
        /* Each frame advances by its stored width. The destination
         * always advances by four bytes for one left/right pair. */
        for (unsigned int i = 0; i < take; ++i) {
            const unsigned char *p = input + i * wave_bytes + low;
            dest[0] = p[0];
            dest[1] = p[1];
            dest[2] = p[right];
            dest[3] = p[right + 1];
            dest += 4;
        }
        count -= take;
    }
    return 1;
}
```

</details>

### [`pcm_read`](../src/audio/pcm_reader.c#L727)

For WAV, a four-byte frame fits the PSP exactly. Otherwise [read_wave](#read_wave)
converts groups of up to 256 frames into the same output space.
The FLAC module fills the same bank WAV uses. For HE-AAC the decoder
lends a row twice that size. A return of 2,048 pairs fits that row
and would fail the size check for a software decoder. If a song ends with ten
pairs, append seven silent ones to reach the PSP minimum of seventeen.
Return zero only for a clean end. A negative result stops the queue.

<details>
<summary>Read the full function</summary>

```c
int pcm_read(int16_t **samples) {
    *samples = NULL;
    /* Borrow a direct Media Engine block. Copying into the smaller banks
     * would undo the two-buffer handoff verified in the WMA test. */
    if (wma_read) return wma_read(samples);
    /* Both ATRAC modules lend their own rows. A plus block would overrun the
     * smaller WAV banks, so hand the address straight to the channel. */
    if (atrac.decode) {
        /* Only reaching the declared end between blocks advances the queue. */
        if (!track.packets) return 0;
        /* Consume one packet per pass. Only the very first plus packet
         * can produce no row. Then try the next packet in this same call
         * so the queue never sees a false end of song. */
        while (track.packets) {
            /* A missing packet after a card removal is a read error. */
            if (fread(atrac.packet, 1, track.bytes, music) != track.bytes) return -1;
            --track.packets;
            int pairs = atrac.decode(samples);
            /* A complete row or a decoder error ends this request. */
            if (pairs) return pairs;
        }
        /* A file containing only a warm-up packet never played. */
        return -1;
    }
    /* Each row holds two values per instant. The same index picks
     * either the module's 8 KiB AAC bank or the player's 4 KiB row.
     * Only a successful read below swaps their roles. */
    int16_t *out = aac.decode ? aac.banks[bank] : output[bank];
    unsigned int count;
    /* Every supported WAV frame yields one pair, even for mono. */
    if (wave) {
        /* Do not play any tags following the data section. */
        if (!remaining) return 0;
        count = remaining < CODEC_PAIRS ? remaining : CODEC_PAIRS;
        /* Only 16-bit stereo has the PSP's exact four-byte layout.
         * Keep its single direct read and avoid the conversion buffer. */
        if (wave_bytes == 4) {
            /* The header promised this many complete pairs. */
            if (fread(out, 4, count, wave) != count) return -1;
        } else if (!read_wave(out, count)) {
            /* The conversion stopped early. Discard the incomplete bank. */
            return -1;
        }
        remaining -= count;
    } else {
        /* AAC fills its own larger bank on hardware or its private thread.
         * Other readers here use the smaller bank. Both need a live module. */
        if (!entry && !aac.decode) return -1;
        int pairs = aac.decode ? read_aac(out) : entry(CODEC_READ, NULL, 0, out);
        /* Preserve the distinction between a clean end and corruption. */
        if (pairs <= 0) return pairs;
        /* Never submit more than one bank to the PSP. */
        if (pairs > (aac.decode ? AAC_HE_PAIRS : CODEC_PAIRS)) return -1;
        count = pairs;
    }
    /* A tiny last block needs at least 17 stereo pairs for the PSP. */
    if (count < 17) {
        memset(out + count * 2, 0, (17 - count) * 4);
        count = 17;
    }
    bank ^= 1; /* Alternate banks until the channel drains. */
    *samples = out;
    return count;
}
```

</details>

### [`decoder_open`](../src/audio/decoder.c#L58)

A WAV goes to the PCM reader. An MP3 first loads the checked adapter and borrows its functions. If the card disappears after the module loads, the player still has to unload that code before returning the open error.

<details>
<summary>Read the full function</summary>

```c
int decoder_open(const char *path, unsigned int second, DecoderRunning running) {
    /* Protect a live stream from replacement. A failed file open owns
     * nothing, so neither early return should invoke cleanup. */
    if (!path || stage != CLOSED) return -1;
    AudioFormat format = audio_format(path);
    /* A bookmark may point at a known but unplayable extension even
     * before the browser loads. Never feed an AIFF to the MP3 hardware. */
    if (format == AUDIO_UNSUPPORTED) return -1;
    /* Cross can start a song before Browse finishes its badges.
     * Inspect this worker's own file so a stale row cannot choose the
     * wrong module. Close it before the decoder opens its own stream. */
    if (format == AUDIO_CONTAINER || format == AUDIO_AAC || format == AUDIO_WMA ||
        format == AUDIO_AC3) {
        FILE *file = fopen(path, "rb");
        /* A missing file cannot provide a decoder choice. */
        if (!file) return -1;
        AudioHeader header = audio_probe(file, format);
        fclose(file);
        /* Reject a partial AC-3 frame before FFmpeg can turn it into
         * concealed audio and advance past the failed song. */
        if (format == AUDIO_AC3 && !header.rate) return -1;
        /* A shared extension can identify a dedicated reader or FFmpeg.
         * Keep AAC with its profile reader and WMA v2 on the hardware path. */
        if (format == AUDIO_CONTAINER || audio_uses_ffmpeg(header.codec)) format = header.codec;
        /* Unsupported Ogg streams must never fall through to MP3 startup. */
        if (format == AUDIO_UNKNOWN) return -1;
    }
    /* One FFmpeg module survives AC-3 to ALAC. The loader compares
     * module names before reusing it for the next software song. */
    int software = format == AUDIO_FLAC || format == AUDIO_VORBIS ||
                   format == AUDIO_OPUS || audio_uses_ffmpeg(format);
    /* Return that memory before a different playback path starts. */
    if (!software && !pcm_release()) return DECODER_RELEASE_ERROR;
    /* WAV already contains samples. Opus, Vorbis, FLAC and ATRAC1 use the CPU.
     * AAC chooses hardware or a private Main or v2 module. All bypass MP3 setup. */
    if (format == AUDIO_WAV || software || format == AUDIO_WMA ||
        format == AUDIO_AAC || format == AUDIO_ADTS || format == AUDIO_AT3 || format == AUDIO_AT1) {
        int speed = pcm_open(path, format, second);
        /* A failed reader has already cleaned up. Keep CLOSED for retry. */
        if (speed > 0) stage = PCM_OPEN;
        return speed;
    }
    /* Only MP3 may load Sony's streaming service. An unknown filename
     * cannot become a decoder request just by falling through. */
    if (format != AUDIO_MP3) return -1;
    int loaded = pcm_load_mp3(&mp3);
    /* Startup unwinds its own partial reservations on failure. */
    if (loaded < 0) return loaded;
    int rate = mp3.open(path, second, running);
    /* Only a live stream may receive a later read or close. */
    if (rate > 0) {
        stage = MP3_OPEN;
        return rate;
    }
    mp3 = (Mp3Decoder){0};
    /* Preserve a retry request only if the previous code is gone. */
    return pcm_release() ? rate : DECODER_RELEASE_ERROR;
}
```

</details>

### [`stream_start`](../src/modules/codecs/mp3.c#L84)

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

### [`packet_size`](../src/modules/codecs/mp3.c#L134)

At 320 kbps and 44,100 sample pairs per second, try a header with byte two equal to 0xE0. The packet occupies 1,044 bytes. Replace it with 0xE2 and the padding bit adds one byte. Getting that one byte wrong misses the next header. An unsupported speed returns zero before any division.

<details>
<summary>Read the full function</summary>

```c
static int packet_size(const unsigned char *header, int *rate, int *bitrate) {
    /* Header indices select kilobits per second and samples per second.
     * Zero marks a reserved value or a packet of unspecified size. */
    static const int rates[] = {44100, 48000, 32000, 0};
    static const int kbps[] = {0, 32, 40, 48, 56, 64, 80, 96,
                               112, 128, 160, 192, 224, 256, 320, 0};
    /* FF FA and FF FB identify this format with and without a checksum.
     * Mask out the lowest bit to accept either one during a scan. */
    if (header[0] != 0xff || (header[1] & 0xfe) != 0xfa) return 0;
    /* Byte two holds four bitrate bits, two rate bits, padding and a
     * private flag. Index only the named bits in each lookup table. */
    *bitrate = kbps[header[2] >> 4];
    *rate = rates[(header[2] >> 2) & 3];
    /* Unknown speeds cannot give a safe distance to the next header. */
    if (!*bitrate || !*rate) return 0;
    /* 144,000 is 1,152 samples times 1,000 bits per kilobit divided by
     * eight bits per byte. The last term is just the padding bit. */
    return 144000 * (*bitrate) / (*rate) + ((header[2] >> 1) & 1);
}
```

</details>

### [`info_start`](../src/modules/codecs/mp3.c#L172)

At 03:14 in Avant, packet 7,426 is due. The first silent packet is ten earlier, at byte 7,903,365. The Info record gives a useful prediction only if its counts and rate agree. Verify the headers through packet 7,426. A missed prediction invalidates the borrowed input batch so the caller reads packet one again.

<details>
<summary>Read the full function</summary>

```c
static int info_start(int start, int end, int *batch, unsigned int target,
                      int rate, int bitrate) {
    /* After the four-byte header come 17 bytes of instructions for mono
     * or 32 for stereo. Checksum-protected packets have a different layout.
     * Only the first packet of a new file is examined here. */
    int tag = (input[3] >> 6) == 3 ? 21 : 36;
    /* Check the entire record through both counts before looking inside.
     * The low two flag bits announce a packet count and a byte count. */
    if (input[1] != 0xfb || *batch < tag + 16 || memcmp(input + tag, "Info", 4) ||
        (input[tag + 7] & 3) != 3) return 0;

    unsigned int frames = 0, bytes = 0;
    /* Each count starts with its most significant byte. Append one byte
     * to both values each turn until all four positions are filled. */
    for (int i = 0; i < 4; ++i) {
        frames = (frames << 8) | input[tag + 8 + i];
        bytes = (bytes << 8) | input[tag + 12 + i];
    }
    /* The frame count excludes packet zero. The byte count includes it.
     * Reject an old tag on a shortened file or a claim past the last song
     * packet. A trailing ID3 tag can make the file longer than the music. */
    if (target > frames || bytes > (unsigned int)(end - start)) return 0;
    /* Use 64 bits before multiplying. Even a few minutes at 320 kbps
     * overflow a 32-bit intermediate. The extra Info packet can round
     * separately, so allow two bytes of difference across the song. */
    uint64_t scale = 144000ULL * bitrate;
    uint64_t expected = (frames + 1ULL) * scale / rate;
    /* A mismatched average cannot predict a reliable starting packet. */
    if (expected > bytes + 2ULL || expected + 2 < bytes) return 0;
    /* The earliest possible prediction is two bytes before the average.
     * For nearby bookmarks the first batch already contains the headers. */
    uint64_t predicted = (target - WARMUP_PACKETS) * scale / rate;
    /* This also bounds the conversion to a signed file offset below. */
    if (predicted < sizeof(input) || predicted >= bytes) return 0;
    int base = (int)predicted - 2;
    /* Read once around the prediction. Never include a trailing tag.
     * A failed seek leaves the ordinary scan free to reposition the file. */
    if (sceIoLseek32(stream_fd, start + base, SEEK_SET) != start + base) return 0;
    unsigned int left = bytes - base;
    /* If none of the candidates works, packet one must be read again
     * because this new batch replaces the beginning of the song. */
    *batch = 0;
    int count = sceIoRead(stream_fd, input, left < sizeof(input) ? left : sizeof(input));
    /* A failed or very short read cannot even identify one packet. */
    if (count < 4) return 0;
    /* Try each of the five possible starts from two bytes early to two
     * bytes late. A random FF in compressed data is not enough evidence. */
    for (int candidate = 0; candidate <= 4; ++candidate) {
        int pos = candidate;
        /* Walk ten warm-up packets and one audible packet. Each accepted
         * length places pos exactly where the next header must begin. */
        for (int i = 0; i <= WARMUP_PACKETS; ++i) {
            int hz, kbps;
            /* A short read, including an I/O error, leaves no safe header. */
            if (count - pos < 4) break;
            int length = packet_size(input + pos, &hz, &kbps);
            /* A partial packet or a change of speed disqualifies this start. */
            if (!length || length > count - pos || hz != rate || kbps != bitrate) break;
            /* All eleven matched. Return the beginning of the silent part. */
            if (i == WARMUP_PACKETS) return start + base + candidate;
            pos += length;
        }
    }
    /* No candidate matched. The caller can still count real packet sizes. */
    return 0;
}
```

</details>

### [`prime_history`](../src/modules/codecs/mp3.c#L256)

The first silent packet in Avant points 470 bytes behind the jump. Keep the compressed bytes in RAM and tell the PSP to use none of them for this packet. The second packet can then use the original bytes. A protected packet keeps its original instructions and checksum.

Try the small packets in the variable-rate tone test. Each contributes
68 bytes. On packet two we already have 68 bytes, so set its backward
distance to 68 while silencing it. After eight packets we have 544 bytes.
The ninth needs 495, so its instructions can stay intact. Setting the
distance to zero every time made the PSP lose track of that earlier data.

<details>
<summary>Read the full function</summary>

```c
static void prime_history(unsigned char *data, int count) {
    /* available counts earlier payload bytes, excluding headers and
     * instructions. Nine bits can refer back at most 511 bytes. */
    int available = 0;
    /* Move one packet at a time. Once 511 bytes exist, every legal
     * reference fits. Never touch the first audible packet. */
    for (int i = 0; i < WARMUP_PACKETS && available < 511; ++i) {
        int hz, kbps;
        /* A checksum covers the instructions. Leave protected packets
         * and incomplete headers to the existing decoder recovery path. */
        if (count < 4 || data[1] != 0xfb) return;
        int length = packet_size(data, &hz, &kbps);
        /* The top two bits of byte three are both set for mono. These
         * instruction sizes exclude the four bytes of the header. */
        int side = (data[3] >> 6) == 3 ? 17 : 32;
        /* Avoid reading or changing instructions outside a complete packet. */
        if (length > count || length <= 4 + side) return;
        /* The first nine instruction bits give the distance back. Byte
         * four supplies eight bits and the high bit of byte five adds one. */
        int needed = (data[4] << 1) | (data[5] >> 7);
        /* Silence an impossible reference. The PSP still needs to know
         * how far back the next packet may reach. Keep the entire history
         * so far. For example, eight small packets can supply 8 × 68 bytes.
         * Resetting the distance each time loses the earliest ones. */
        if (needed > available) {
            /* Clear the audio instructions, leaving the payload intact.
             * Encode the available distance in the same nine bits we read.
             * For 137 bytes, write 68 and put the last 1 in the high bit
             * of the next byte. The decoder reads 68 × 2 + 1 again. */
            memset(data + 4, 0, side);
            data[4] = available >> 1;
            data[5] = (available & 1) << 7;
        }
        available += length - 4 - side;
        data += length;
        count -= length;
    }
}
```

</details>

### [`resume_start`](../src/modules/codecs/mp3.c#L318)

At 44,100 Hz the 300-second mark falls in packet 11,484. Try the verified Info jump or walk packet lengths, keeping the byte position of packet 11,474. The decoder reads those ten earlier packets silently. This extra read happens only when resuming a saved time. An unknown header or shorter file resets the start to zero.

<details>
<summary>Read the full function</summary>

```c
static int resume_start(int start, int end, unsigned int seconds, DecoderRunning running) {
    /* offset is an absolute file position. base is the first byte of
     * input and count says how many bytes in it are safe to inspect. */
    int offset = start, base = start, count = 0, rate = 0;
    /* Keep the earlier byte position until the target itself proves
     * to be a complete packet. A shortened song can end between them. */
    int lead_in = start;
    unsigned int packets = 0;
    /* Advance one complete packet each turn. A bad header or a file
     * ending before the saved time leaves recovery to the worker. */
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
        /* Variable-rate packets can change length every turn. Only the
         * number of samples per second must stay fixed for the clock. */
        int hz, bitrate;
        int bytes = packet_size(input + (offset - base), &hz, &bitrate);
        /* A bad header, truncated packet or changed clock invalidates
         * the byte offset. The worker can try counting from zero instead. */
        if (!bytes || bytes > end - offset || (rate && rate != hz)) return start;
        rate = hz;
        unsigned int target = seconds * rate / 1152;
        /* Only packet zero can carry the Info record. One whole second
         * at any supported rate already exceeds the ten warm-up packets. */
        if (!packets && target > WARMUP_PACKETS) {
            /* Stop may have arrived during the first Memory Stick read. */
            if (!running()) return -1;
            int quick = info_start(start, end, &count, target, rate, bitrate);
            /* A verified jump includes the complete first audible packet. */
            if (quick) return quick;
        }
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

### [`refill`](../src/modules/codecs/mp3.c#L384)

Only the first read after a jump can repair missing history. Every ordinary refill must preserve music the listener will hear. On the PSP, the final Kaizin read began at byte 2,353,064 and supplied 6,687 bytes. Their sum equals the file size, 2,359,751. Set the flag only after the firmware accepts those bytes.

The decoder reuses a small area of memory as it plays. It tells us where the
free part begins, how much will fit and where to start reading the file.
Suppose it offers 4,096 bytes but there are only 200 left in the file. We
tell it we supplied 200. Reporting 4,096 would let it play stale bytes from
an earlier read.

<details>
<summary>Read the full function</summary>

```c
static int refill(int fd, int handle, int resume) {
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
    /* Only the first silent packets may refer to history we skipped.
     * Normal playback and subsequent refills pass through unchanged. */
    if (resume) prime_history(buffer, count);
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

### [`mp3_close`](../src/modules/codecs/mp3.c#L434)

A tag-only file stops after FILE_OPEN. The handle and pool tests both fail, so only the descriptor is closed. A playing song returns all three resources in reverse order.

```c
static int mp3_close(void) {
    int clean = 1; /* Keep the first failure through later successes. */
    /* These are separate if statements. A song that reached
     * HANDLE_RESERVED needs all the cleanup steps below. An else-if chain
     * would run just the first one and leave the rest in use. */
    if (stage >= HANDLE_RESERVED && sceMp3ReleaseMp3Handle(stream_handle) < 0) clean = 0;
    /* Free the shared pool after releasing its last handle. */
    if (stage >= POOL_READY && sceMp3TermResource() < 0) clean = 0;
    /* Even an invalid header may have reached FILE_OPEN. The thread
     * owns this file until all the firmware calls above have finished. */
    if (stage >= FILE_OPEN && sceIoClose(stream_fd) < 0) clean = 0;
    /* A second close must never act on a stale file or codec handle. */
    stage = CLOSED;
    return clean;
}
```

### [`mp3_read`](../src/modules/codecs/mp3.c#L467)

Follow a 4,608-byte block. Dividing by four yields 1,152 pairs. Zero bytes before the final refill means retry. Reporting an ordinary end there would skip a song.

```c
static int mp3_read(int16_t **samples) {
    /* An unsuccessful read must never expose the previous block. */
    *samples = NULL;
    /* A closed or partially initialized stream has no usable handle. */
    if (stage != HANDLE_RESERVED) return -1;

    /* The firmware decides when free ring space needs more file data.
     * Zero bytes at the end still allow it to decode buffered frames. */
    int needed = sceMp3CheckStreamDataNeeded(stream_handle);
    /* Ask for file data only when the codec requests it. A failed query or
     * failed refill stops the worker from decoding stale input. */
    if (needed < 0 || (needed && refill(stream_fd, stream_handle, 0) < 0)) return -1;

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

### [`mp3_open`](../src/modules/codecs/mp3.c#L527)

Imagine waking at second ten. Find a nearby packet, let the PSP decode ten earlier packets silently and then allow the first loudspeaker submission. A cancelled search returns the descriptor even though no handle exists yet.

```c
static int mp3_open(const char *path, unsigned int second, DecoderRunning running) {
    /* Protect a live stream from replacement. A failed file open owns
     * nothing, so neither early return should invoke cleanup. */
    if (!path || stage != CLOSED) return -1;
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
    if (second) {
        int offset = resume_start(start, end, second, running);
        /* A cancelled request should never open the decoder. */
        if (offset < 0) goto failed;
        /* If the packet scan could not find 00:42, preserve 42 for
         * recover_position(). It can decode the earlier audio silently
         * and send only the requested part to the speakers. */
        if (offset == start) goto failed;
        start = offset;
    }

    /* The PSP needs a shared area of memory for its MP3 service. A
     * failure here leaves only our file to close. The player then
     * unloads this module and releases both firmware services. */
    if (sceMp3InitResource() < 0) {
        /* The player owns the firmware. We only have a file to close. */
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
     * Cleanup still owns the pool and the file. */
    if (stream_handle < 0) goto failed;
    stage = HANDLE_RESERVED;

    /* The PSP reads the first part of the MP3 to learn how it was
     * recorded. If we could not supply even one byte, close immediately
     * without handing empty memory to sceMp3Init(). */
    if (refill(stream_fd, stream_handle, second != 0) <= 0) goto failed;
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
    if (second) {
        /* Ten packets match the lead-in chosen by resume_start(). */
        for (int packet = 0; packet < WARMUP_PACKETS; ++packet) {
            int16_t *discard;
            /* Never count a rejected or missing packet as real audio. */
            if (!running() || mp3_read(&discard) <= 0) goto failed;
        }
    }
    /* The worker can now interpret frame counts as seconds using this rate
     * in hertz. */
    return rate;

failed:
    /* Every goto failed above lands here. Even a partly opened song has
     * to release what it has already acquired. */
    /* A failed release is more serious than a bad header. The worker
     * must prevent both a retry and an explicit request to suspend. */
    if (!mp3_close()) return DECODER_RELEASE_ERROR;
    /* Preserve the reason for closing so the worker can distinguish
     * a native startup error from a missing file or cancellation. */
    return failure;
}
```

### [`decoder_read`](../src/audio/decoder.c#L126)

The worker gets a count and an address. For MP3 the address points inside mp3.prx until the next read. For a closed player the address is cleared and the call fails.

<details>
<summary>Read the full function</summary>

```c
int decoder_read(int16_t **samples) {
    *samples = NULL; /* A failed read cannot replay the preceding row. */
    /* The PCM reader selects the appropriate bank for its format. */
    if (stage == PCM_OPEN) return pcm_read(samples);
    /* MP3 returns the address written by the PSP itself. */
    if (stage == MP3_OPEN) return mp3.read(samples);
    /* Neither route is open, so there is no valid buffer to lend. */
    return -1;
}
```

</details>

### [`decoder_close`](../src/audio/decoder.c#L30)

On MP3, first return the handle, pool and file through the borrowed close function. Discard its address before the module unloads. A second close cannot call unallocated code.

<details>
<summary>Read the full function</summary>

```c
int decoder_close(void) {
    int clean = 1; /* Closing an idle player is harmless. */
    /* PCM readers handle their own release and reuse decisions. */
    if (stage == PCM_OPEN) pcm_close();
    /* Only an open MP3 owns a callable close function. */
    if (stage == MP3_OPEN) {
        clean = mp3.close();
        mp3 = (Mp3Decoder){0};
        /* A refused unload must survive even if the file closed cleanly. */
        if (!pcm_release()) clean = 0;
    }
    stage = CLOSED;
    /* A second close cannot call the previous module again. */
    return clean;
}
```

</details>

## Playing a block

### [`wait_for_playback`](../src/audio/mp3_player.c#L100)

Pausing Kaizin removes RUN. The worker rests until another signal
arrives. Both Stop and a power request end this wait, even if RUN
is also present. The worker can release the speaker channel and close
the song without waiting for another screen refresh.

<details>
<summary>Read the full function</summary>

```c
static int wait_for_playback(void) {
    /* bits receives the signals that are on when we wake. During play RUN
     * stays on, so usually this function has no waiting to do. During
     * Pause all three bits are off and the PSP lets other threads use the
     * processor. */
    u32 bits;
    /* Combining the bits with a vertical bar tells the PSP which signals
     * interest us. WAITOR means either one will do. The final NULL means
     * no time limit. If the wait itself fails, stop playing. */
    if (sceKernelWaitEventFlag(events, AUDIO_RUN | AUDIO_STOP | AUDIO_SLEEP, PSP_EVENT_WAITOR,
                               &bits, NULL) < 0) return 0;
    /* An exit request wins even if Play was pressed at the same time. */
    return !(bits & (AUDIO_STOP | AUDIO_SLEEP));
}
```

</details>

### [`output_track`](../src/audio/mp3_player.c#L137)

The first accepted block begins the final 500 ms of startup protection.
Subsequent blocks never extend it. If sound never starts, the worker
reports completion as it leaves so even a failed open gets that grace.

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
        if (first) {
            /* Start the final half second of protection once. Extending
             * it on every block would prevent sleep for the whole song. */
            psp_status_guard(0, GUARD_READY);
            sceKernelSetEventFlag(events, AUDIO_STARTED);
        }
    }
    /* A release failure overrides even a clean end of stream. */
    if (audio_output_close(&output) < 0) {
        atomic_store(&release_failed, 1);
        /* Report playback failure too. The channel may still be busy. */
        return -1;
    }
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

### [`mp3_update`](../src/audio/mp3_player.c#L424)

Imagine pressing Next twice while A is playing. A is still closing, B was
requested first, and C is now the saved choice. When A reports that it
ended, we ignore its outcome and start C. Treating that same message as a
normal end would skip another song.

Main calls again on the next turn, even while browsing albums. A natural
end gives the queue that turn to start another FLAC with the same module.
If there is no worker on the next poll, give the code back to the PSP.

<details>
<summary>Read the full function</summary>

```c
void mp3_update(void) {
    /* Main gives the queue one turn to start the next song after an end.
     * If no worker took over, release any cached decoder now. With no
     * module this is just an ID check. There is no audio event to poll. */
    if (worker < 0) {
        pcm_release();
        return;
    }
    u32 bits;
    /* Poll without waiting. A negative result supplies no new state, so
     * let the main thread continue processing input. */
    if (sceKernelPollEventFlag(events, AUDIO_STARTED | AUDIO_FINISHED | AUDIO_FAILED | AUDIO_SLEEP,
                               PSP_EVENT_WAITOR, &bits) < 0) return;
    /* POWER can interrupt the frame just before this poll. The worker
     * may already have closed a playing song. Leave Playing or Paused
     * intact until main remembers which one to restore. After Stop,
     * retiring is set and we must allow collection, even after a timeout. */
    if ((bits & AUDIO_SLEEP) && !retiring) return;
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

### [`collect_worker`](../src/audio/mp3_player.c#L329)

Imagine the PSP has finished playing and the power callback is
about to send one last message to the worker. A value of −2 means the
callback is still using the event. Leave both objects alone until
the next poll. Once the event is withdrawn, the PSP might still need
another moment to finish the thread. Delete its event only after
deleting that thread succeeds.

<details>
<summary>Read the full function</summary>

```c
static int collect_worker(void) {
    int expected = events;
    /* Withdraw the address before deleting anything. Compare and exchange
     * sets NO_TARGET on a match. Otherwise expected gets the live ID or
     * a marker. SENDING_SLEEP means try again on the next poll.
     * NO_TARGET already means safe, including a failed worker start. */
    if (!atomic_compare_exchange_strong(&sleep_target, &expected, NO_TARGET) &&
        expected == SENDING_SLEEP) return 0;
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

### [`mp3_toggle_pause`](../src/audio/mp3_player.c#L633)

The decoder has already found our place in the song. To pause we let the
sound thread go to sleep at its next check. To resume we wake the same
thread, which still has its samples and its place in the file. After
system sleep the track can still say Paused even though there is no
live worker. In that case Play opens the saved file at the displayed time.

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
        /* A paused wake kept only the position. A retiring worker is
         * still closing, so never send RUN to it or to a deleted event. */
        if (worker < 0 || retiring) {
            mp3_wake(PLAYBACK_PLAYING, requested_second);
            return;
        }
        /* A paused worker is waiting for a bit. Restoring RUN wakes it at its
         * current block. */
        if (sceKernelSetEventFlag(events, AUDIO_RUN) >= 0) state = PLAYBACK_PLAYING;
    }
}
```

</details>

### [`mp3_stop`](../src/audio/mp3_player.c#L481)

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

### [`mp3_shutdown`](../src/audio/mp3_player.c#L523)

When you pause and flick POWER, the worker might still be resting.
Stop wakes it. Main allows up to 500 ms for it to finish before
returning its shared services. A timeout leaves those resources with
their owner. Even when the worker finishes on time we check for a
reported release failure. Either problem makes main skip its own
request to sleep. Main checks again after the wake wait.

<details>
<summary>Read the full function</summary>

```c
int mp3_shutdown(void) {
    mp3_stop();
    /* Allow 500 ms for the last block and for buffered sound to finish
     * (up to 250 ms). A driver may stall. On timeout the worker still
     * owns its event until main can check again after wake or the whole
     * application exits. Deleting that event here could strand the worker. */
    SceUInt timeout = 500000;
    /* Only wait if a thread exists. A successful wait means it can no
     * longer touch its signals, so it is safe to give them back to the
     * PSP. */
    if (worker >= 0 && sceKernelWaitThreadEnd(worker, &timeout) >= 0) {
        collect_worker();
    }
    /* Sleep and exit have no next poll. After a timeout the worker
     * still owns the module and may be executing its instructions. */
    /* With no live worker, always try to unload shared services even
     * if the speaker already reported an error. One failed release
     * cancels this handoff. A later song starts with a clean record. */
    return worker < 0 && pcm_shutdown() && !atomic_load(&release_failed);
}
```

</details>

### [`mp3_state`](../src/audio/mp3_player.c#L663)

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

### [`mp3_seconds`](../src/audio/mp3_player.c#L677)

At 44,100 frames per second, 88,199 frames count as one whole second. The
next frame brings the total to two. During a song change the counter may
still belong to the old thread, so show the requested starting second.
Use the same number when a paused song wakes with no live worker.

<details>
<summary>Read the full function</summary>

```c
unsigned int mp3_seconds(void) {
    /* During startup show the requested time instead of briefly
     * displaying zero or the outgoing song's final clock. */
    if (state == PLAYBACK_LOADING) return requested_second;
    /* After sleeping while paused there may be no live clock to read.
     * A previous worker still shutting down also has the wrong clock. */
    if (state == PLAYBACK_PAUSED && (worker < 0 || retiring)) return requested_second;
    /* Hide the old counter during a change of song. A paused or finished
     * song still has a useful final time, so let those states read it. */
    if (retiring || state == PLAYBACK_IDLE || state == PLAYBACK_ERROR) return 0;
    /* The result belongs to the current displayable track. No pointer into
     * the worker is returned. */
    return atomic_load_explicit(&seconds, memory_order_relaxed);
}
```

</details>

### [`mp3_name`](../src/audio/mp3_player.c#L701)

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

### [`psp_setup_callbacks`](../src/lib/init_subsystems/psp_callbacks.c#L323)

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

### [`power_callback`](../src/lib/init_subsystems/psp_callbacks.c#L75)

A quick overshoot after HOLD should leave the song alone. An ordinary
POWER press should wake even a paused audio thread so it can give back
the speakers. Before sending that signal we ask the guard to watch
for the PSP’s first sleep query. If it agrees, we can return immediately.
Waiting here could delay the very query we want to observe.

With no guard we still give main a bounded chance to finish. Only the
callback that acquired a power lock may release it. A second notification
can arrive during main’s request to sleep. Waiting for main again there
could leave both threads waiting for each other.

Try a notification with POWER and RESUMING together. The listener
has already asked to wake. Strip POWER so main receives only wake.
The phase tells us whether a second press arrived while the audio
thread was still stopping or after suspension began. See the
[rapid switch tests](003-device-status.md#wake-6--ignore-repeated-power-reports).

<details>
<summary>Read the full function</summary>

```c
static int power_callback(int count, int flags, void *common) {
	(void)count;
	(void)common;
	/* The PSP can request sleep when the slider springs back. Check
	 * battery safety on the earlier press. Even an unknown reading
	 * must cancel any permission to decline that request. */
	if ((flags & PSP_POWER_CB_POWER_SWITCH) && scePowerIsLowBattery() != 0) {
		flags |= PSP_POWER_CB_BATTERY_LOW;
	}
	/* The first push owns this cycle. Once the PSP reports a transition,
	 * an extra push must never start a second shutdown. Preserve all other
	 * bits, especially a simultaneous wake or low battery warning. */
	unsigned int phase = atomic_load(&sleep_active);
	int transition = flags & (PSP_POWER_CB_SUSPENDING | PSP_POWER_CB_RESUMING |
	                          PSP_POWER_CB_RESUME_COMPLETE);
	int repeat = (flags & PSP_POWER_CB_POWER_SWITCH) &&
	             (phase || (flags & (PSP_POWER_CB_RESUMING | PSP_POWER_CB_RESUME_COMPLETE)));
	/* A wake push is already doing its job even if the sleep was missed. */
	if (repeat) flags &= ~PSP_POWER_CB_POWER_SWITCH;
	/* A protected press after HOLD or during initialization leaves audio alone. A real suspend notification
	 * always comes through, even if the earlier switch press was guarded. */
	if (psp_status_guard(flags, GUARD_REPORT)) return 0;
	/* Never give a low battery a reason to wait. Before the PSP announces
	 * sleep, allow the first request through if cleanup is already done.
	 * Later, protect only an actual repeated push until controls return. */
	if (repeat && phase && !(flags & PSP_POWER_CB_BATTERY_LOW)) {
		int recovering = transition || phase == SYSTEM_TRANSITION;
		psp_status_guard(0, recovering ? GUARD_RECOVERING : GUARD_REPEATED);
	}
	/* Start empty. The physical switch and automatic suspend both
	 * invalidate a live audio stream. HOLD has its own unrelated bit. */
	unsigned int events = 0;
	if (flags & (PSP_POWER_CB_POWER_SWITCH | PSP_POWER_CB_SUSPENDING)) {
		/* Ask main to keep the song before collecting any audio error. */
		events |= PLAYER_SLEEP;
	}
	/* Either stage can arrive alone. In particular, completion alone
	 * must still allow a waiting player to recover. */
	if (flags & PSP_POWER_CB_RESUMING) events |= PLAYER_WAKE;
	/* Keep this bit even when the earlier notice is still pending. */
	if (flags & PSP_POWER_CB_RESUME_COMPLETE) events |= PLAYER_WAKE_COMPLETE;

	/* Only wait on the way into sleep. A combined wake means the PSP
	 * already came back. Never delay a low battery notification. */
	int wait = events == PLAYER_SLEEP && !(flags & PSP_POWER_CB_BATTERY_LOW);
	/* Claim the first sleep notice before publishing it to main. A second
	 * notification can arrive when we give the switch back. It must not
	 * start a new lock. The comparison succeeds only for an idle
	 * player. A wake alone can advance an existing cycle but never start one. */
	unsigned int idle = 0;
	int first = (events & PLAYER_SLEEP) &&
	            atomic_compare_exchange_strong(&sleep_active, &idle, PREPARING_SLEEP);
	/* A late completion after recovery must never reopen a finished cycle.
	 * Upgrade only a still-active preparation to the firmware phase. */
	if (transition) {
		unsigned int preparing = PREPARING_SLEEP;
		atomic_compare_exchange_strong(&sleep_active, &preparing, SYSTEM_TRANSITION);
	}
	int locked = 0; /* Only this callback can release a lock it obtained. */
	/* The switch press is our early opportunity. SUSPENDING alone or
	 * together with the press means shutdown is already under way. Low
	 * battery and combined wake were excluded by the wait test above. */
	if (first && wait && (flags & PSP_POWER_CB_POWER_SWITCH) &&
	    !(flags & (PSP_POWER_CB_SUSPENDING | PSP_POWER_CB_STANDBY | PSP_POWER_CB_HOLD_SWITCH))) {
		/* A managed press uses no power lock. Unlocking one could issue
		 * its own sleep request even after the guard declined a query. */
		if (psp_status_guard(0, GUARD_ARM)) {
			/* Let the PSP ask its question while the audio worker closes. */
			wait = 0;
		} else {
			/* Older packages may have no handoff. The SDK requires zero.
			 * Only a successful lock needs a matching unlock. */
			locked = scePowerLock(0) == 0;
		}
	}
	/* A second notice may be caused by main's own suspend call. Never
	 * wait for main while main may be waiting for that call to return. */
	if (!first) wait = 0;
	/* Only a real sleep request reaches this point with PLAYER_SLEEP.
	 * Signal audio before publishing the request to main. Even when a
	 * screen refresh stalls, the worker can finish its last block and
	 * give back the decoder. Main alone remembers what was playing. */
	if (events & PLAYER_SLEEP) mp3_prepare_sleep();
	/* Mark the reply due first or a fast main loop could answer before
	 * we start waiting and have its answer overwritten here. */
	if (wait) atomic_store(&reply_due, 1);
	/* OR keeps an earlier sleep bit if wake arrives before main runs. */
	if (events) atomic_fetch_or(&power_events, events);
	/* Yield in 5 ms slices. Stop at the first reply or after 110 slices
	 * (550 ms requested, allowing 50 ms beyond the worker's 500 ms wait).
	 * The callback never frees audio resources, even on timeout. */
	if (wait) {
		/* Each sleep allows lower priority main and audio to make progress. */
		for (int left = 110; left > 0 && atomic_load(&reply_due); --left) {
			sceKernelDelayThread(5000);
		}
	}
	/* A pending switch request may take effect immediately on unlock.
	 * Both the reply and timeout paths reach this single release. Never
	 * unlock after a failed request or retry against someone else's lock. */
	if (locked) scePowerUnlock(0);
	/* Keep receiving notifications for the rest of the session. */
	return 0;
}
```

</details>

### [`psp_take_power_events`](../src/lib/init_subsystems/psp_callbacks.c#L189)

Sleep and early wake together give 1 + 2 = 3. Main closes the song first. Exchanging that 3 for zero leaves a later completion (4) available for the next turn.

<details>
<summary>Read the full function</summary>

```c
unsigned int psp_take_power_events(void) {
	/* The returned bits now belong to main. New arrivals start at zero. */
	return atomic_exchange(&power_events, 0);
}
```

</details>

### [`callback_thread`](../src/lib/init_subsystems/psp_callbacks.c#L286)

Register separate functions for exit and sleep so waking the PSP keeps
the current album. After registration, let this thread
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

	/* A separate callback keeps sleep from being mistaken for exit.
	 * Slot -1 asks for a free power slot, leaving other modules alone.
	 * A failed registration leaves ordinary exit handling available. */
	int power = sceKernelCreateCallback("Player power", power_callback, NULL);
	/* A negative ID means creation failed. Never register an invalid ID. */
	if (power >= 0) scePowerRegisterCallback(-1, power);

	/* Sleep in callback-aware mode so the callback thread stays alive. */
	sceKernelSleepThreadCB();

	/* The callback-aware sleep can return. End the thread with status zero
	 * if it does. */
	return 0;
}
```

</details>

### [`exit_callback`](../src/lib/init_subsystems/psp_callbacks.c#L261)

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
	psp_request_exit();
	return 0;
}
```

</details>

### [`psp_exit_requested`](../src/lib/init_subsystems/psp_callbacks.c#L347)

Reading the flag leaves it alone. If the request arrives just after one
check, the next trip around the main loop will still see it. That is all
main needs to decide whether to begin another frame.

<details>
<summary>Read the full function</summary>

```c
int psp_exit_requested(void) {
	/* A nonzero result ends the loop at the next condition check. */
	return atomic_load(&exit_requested);
}
```

</details>

## Verification

The [test record](003-playback-tests.md) separates the stereo demo, the
folder test and the [PSP-3000 listening check](003-playback-tests.md#psp-3000-listening-check).

### [`psp_sleep_prepared`](../src/lib/init_subsystems/psp_callbacks.c#L204)

Try two timings with a firmware query at 40 ms. If the player finished
closing the song at 20 ms the original query goes through. If cleanup
took 80 ms the guard already answered busy, so main asks the PSP to
sleep once. A failed release cancels that permission. Even a successful
cleanup leaves the player awake if a wake notice is already waiting.

See the [Wake 5 test and timing diagram](003-device-status.md#wake-5--application-managed-sleep).

<details>
<summary>Read the full function</summary>

```c
void psp_sleep_prepared(int ready) {
	/* A fallback callback still needs its reply on timeout. */
	atomic_store(&reply_due, 0);
	/* A slow worker keeps its resources. Cancel instead of forcing sleep
	 * over a busy device. Never schedule a new sleep during exit or wake. */
	if (!ready || psp_exit_requested() || atomic_load(&power_events) ||
	    scePowerIsLowBattery() != 0) {
		psp_status_guard(0, GUARD_CANCEL);
		return;
	}
	/* A second FINISH returns zero. Even a rejected suspend request
	 * must not start a retry loop. Main already has a wake timeout. */
	if (psp_status_guard(0, GUARD_FINISH)) scePowerRequestSuspend();
}
```

</details>

### [`psp_sleep_finished`](../src/lib/init_subsystems/psp_callbacks.c#L227)

Follow one POWER press through the two replies. Main first tells the callback it tried to close the song. Only when the wake wait ends does main allow a fresh lock request. This also works when no wake notice arrived.

<details>
<summary>Read the full function</summary>

```c
void psp_sleep_finished(void) {
	/* A repeated press that had no query must not affect normal input. */
	psp_status_guard(0, GUARD_END);
	/* The next sleep notification will see zero and begin its own cycle. */
	atomic_store(&sleep_active, 0);
}
```

</details>

### [`mp3_prepare_sleep`](../src/audio/mp3_player.c#L501)

Imagine pressing POWER with Kaizin paused. The screen may be waiting
for a refresh. The callback can still send SLEEP to the audio thread.
If the event number was 42, the callback changes 42 to −2 in a single
step. That tells main to leave event 42 alive until the callback has
finished sending. Main can then withdraw 42 and delete it. If main got
there first, the comparison fails and the callback sends nothing.
Main also sends Stop in case a worker started too late for the signal.

See the [measured sleep sequence](003-device-status.md#wake-4--stop-audio-before-sleep).

<details>
<summary>Read the full function</summary>

```c
void mp3_prepare_sleep(void) {
    int target = atomic_load(&sleep_target);
    /* Borrow only a live event ID. If main withdrew it between the
     * read and the claim, the comparison fails. Never retry against
     * a newly selected song. A negative value needs no message. */
    if (target < 0 || !atomic_compare_exchange_strong(&sleep_target, &target, SENDING_SLEEP))
        return;
    /* Setting the bit is enough to interrupt Pause. Restore the ID
     * even after an SDK error so main can still stop and collect it. */
    sceKernelSetEventFlag(target, AUDIO_SLEEP);
    atomic_store(&sleep_target, target);
}
```

</details>

### [`mp3_wake`](../src/audio/mp3_player.c#L606)

Pause a song at 00:42, sleep and wake. Main still owns the saved
filename, so the only new information needed is Paused and 42.
Leave the decoder closed and show that time. Play will call this
function again with Playing and 42. If a slow worker is still
closing its file, Loading lets the normal replacement mechanism
finish the job before opening the same path again.

<details>
<summary>Read the full function</summary>

```c
void mp3_wake(PlaybackState before, unsigned int second) {
    /* Ready, Finished and Error must never start sound on their own. */
    if (before != PLAYBACK_PLAYING && before != PLAYBACK_LOADING && before != PLAYBACK_PAUSED)
        return;
    /* Match the decoder's one-day limit for the sample counter. */
    requested_second = second < 86400 ? second : 0;
    /* A paused track needs only its name and time until the next Play. */
    if (before == PLAYBACK_PAUSED) {
        state = PLAYBACK_PAUSED;
        return;
    }
    /* A slow old worker still owns its decoder. The ordinary replacement
     * path in mp3_update will start the song when that worker finishes. */
    if (retiring) state = PLAYBACK_LOADING;
    /* Otherwise start the same path now without copying it over itself. */
    else start_worker();
}
```

</details>

### [`psp_request_exit`](../src/lib/init_subsystems/psp_callbacks.c#L244)

The callback may arrive during a frame. Writing one twice still leaves one request for the owner of the files and audio threads. Main checks it before starting another frame.

<details>
<summary>Read the full function</summary>

```c
void psp_request_exit(void) {
    atomic_store(&exit_requested, 1);
}
```

</details>
