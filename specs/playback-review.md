# Native MP3 playback

Start with [Now Playing](003-now-playing.md) to trace a button press or
[the queue](002-folder-playback.md) to trace a file selection. Both enter
the player through `mp3_play`. Expand one function at a time below.

When you press Cross, main asks the PSP to run the music code separately.
That separate sequence of instructions is the audio thread. It can wait
for the speakers to finish a piece of sound while main keeps reading the
buttons. When you pause, the audio thread sleeps with its place in the
song saved.

## Native audio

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

### [`mp3_play`](../src/audio/mp3_player.c#L365)

A path like demo/track.mp3 depends on which directory we start from. A new
PSP thread does not inherit that directory. Resolve the name here while main
still knows it. If another song is closing, leave the full name for
mp3_update() to start later.

<details>
<summary>Read the full function</summary>

```c
void mp3_play(const char *file) {
    mp3_stop();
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

### [`start_worker`](../src/audio/mp3_player.c#L226)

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
    atomic_store_explicit(&seconds, 0, memory_order_relaxed);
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

### [`audio_thread`](../src/audio/mp3_player.c#L173)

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
    /* A missing argument or an early Stop skips file access entirely. */
    if (args && wait_for_playback()) {
        int rate = decoder_open(argp);
        /* Only a successful open owns a stream. Close it even when
         * output_track exits early. */
        if (rate > 0) {
            result = output_track(rate);
            decoder_close();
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

### [`decoder_open`](../src/audio/decoder.c#L185)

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
int decoder_open(const char *path) {
    /* Protect a live stream from replacement. A failed file open owns
     * nothing, so neither early return should invoke cleanup. */
    if (!path || stage != CLOSED) return -1;
    stream_fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    /* No file was acquired. Returning here avoids passing an invalid
     * descriptor to the header reader. */
    if (stream_fd < 0) return -1;
    stage = FILE_OPEN;

    /* start counts the bytes before the audio. Seeking zero bytes from
     * SEEK_END puts us just past the last byte of the file and tells us
     * that position. refill() will move back to the right place to begin
     * reading. */
    int start = stream_start(stream_fd);
    int end = sceIoLseek32(stream_fd, 0, SEEK_END);
    /* No audio can follow an invalid or empty interval. The failure label
     * closes the descriptor already held. */
    if (start < 0 || end <= start) goto failed;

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
    if (sceMp3InitResource() < 0) goto failed;
    stage = POOL_READY;

    /* A name after a dot tells C which field to fill. The first pair
     * marks the part of the file to play. The next two pairs give each
     * array's starting address and size in bytes. sizeof reads the full
     * array size here. */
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
     * recorded. If we could not supply even one byte, the left half of
     * the condition is true and C skips the call to sceMp3Init(). */
    if (refill(stream_fd, stream_handle) <= 0 || sceMp3Init(stream_handle) < 0) goto failed;
    /* The player divides the submitted frame count by this rate. Leave
     * repeat disabled so the folder queue decides what plays next. */
    int rate = sceMp3GetSamplingRate(stream_handle);
    /* A usable rate is required to time playback. Disable automatic codec
     * looping so the folder queue sees the end of this song. */
    if (rate <= 0 || sceMp3SetLoopNum(stream_handle, 0) < 0) goto failed;
    /* The worker can now interpret frame counts as seconds using this rate
     * in hertz. */
    return rate;

failed:
    /* Every goto failed above lands here. Even a partly opened song has
     * to release what it has already acquired. */
    decoder_close();
    /* The shared cleanup removed all resources acquired by this attempt.
     * No samples can be read. */
    return -1;
}
```

</details>

### [`stream_start`](../src/audio/decoder.c#L66)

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

### [`refill`](../src/audio/decoder.c#L112)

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
    /* Return how many bytes we actually gave the decoder. The caller can
     * use this count to check that we supplied audio. */
    return count;
}
```

</details>

### [`decoder_read`](../src/audio/decoder.c#L273)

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
    /* Both end markers tell the queue that no new samples remain. Test
     * them before treating negative codes as failures. */
    if (bytes == 0 || (unsigned int)bytes == MP3_END_OF_STREAM) return 0;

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

### [`decoder_close`](../src/audio/decoder.c#L151)

For example, we might open a file and discover it contains only a title and
no sound. Then the file is the only thing to close. A fully playing song
also has decoder memory and PSP services to release. The stage variable
tells us how far we got in both cases.

<details>
<summary>Read the full function</summary>

```c
void decoder_close(void) {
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

### [`wait_for_playback`](../src/audio/mp3_player.c#L69)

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

### [`output_track`](../src/audio/mp3_player.c#L103)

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
static int output_track(int rate) {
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
        atomic_store_explicit(&seconds, frames / rate, memory_order_relaxed);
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

### [`mp3_update`](../src/audio/mp3_player.c#L273)

Imagine pressing Next twice while A is playing. A is still closing, B was
requested first, and C is now the saved choice. When A reports that it
ended, we ignore its outcome and start C. Treating that same message as a
normal end would skip another song.

The function checks once and returns immediately when there is nothing to
do. Main calls it again on the next turn, even if the listener is on Home.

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

### [`collect_worker`](../src/audio/mp3_player.c#L206)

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

### [`mp3_toggle_pause`](../src/audio/mp3_player.c#L410)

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

### [`mp3_stop`](../src/audio/mp3_player.c#L321)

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

### [`mp3_shutdown`](../src/audio/mp3_player.c#L340)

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
     * never make START wait forever. Leave live resources to process exit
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

### [`mp3_state`](../src/audio/mp3_player.c#L434)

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

### [`mp3_seconds`](../src/audio/mp3_player.c#L448)

At 44,100 frames per second, 88,199 frames count as one whole second. The
next frame brings the total to two. During a song change the counter may
still belong to the old thread, so use zero until the new song starts.

<details>
<summary>Read the full function</summary>

```c
unsigned int mp3_seconds(void) {
    /* Hide the old counter during a change of song. A paused or finished
     * song still has a useful final time, so let those states read it. */
    if (retiring || state == PLAYBACK_IDLE || state == PLAYBACK_LOADING || state == PLAYBACK_ERROR) return 0;
    /* The result belongs to the current displayable track. No pointer into
     * the worker is returned. */
    return atomic_load_explicit(&seconds, memory_order_relaxed);
}
```

</details>

### [`mp3_name`](../src/audio/mp3_player.c#L466)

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

## Home

### [`draw_home_image`](../src/screens/home_screen.c#L39)

Trace the bottom of the translucent panel. Its first 128 rows start at
LCD row 76, so the next part starts at 76 + 128 = 204. The panel needs
190 rows altogether. We ask for 190 − 128 = 62 more, ending at row 265.
If the second draw started at 203, the overlap would blend one row twice.
If we drew all 64 stored rows, the last two would cover the background.

The two rectangles are small local variables. The [renderer](functions/framebuffer.md#framebuffer_draw_region)
uses them immediately to build commands. The pixels themselves stay in
[theme memory](functions/theme.md#themeloadtexture) until drawing finishes.

<details>
<summary>Read the full function</summary>

```c
static void draw_home_image(int x, int y, const ThemeImage *image) {
	/* The two small rectangles live only while we submit the drawing
	 * commands. Their pages belong to the theme and outlive the frame. */
	int split = image->top.height;
	TextureRegion top = {&image->top, 0, 0, image->width, split};
	TextureRegion bottom = {&image->bottom, 0, 0, image->width, image->height - split};

	/* The last row of the top part is y + split - 1. Starting the next
	 * part one row later prevents a gap or double blending at the seam. */
	framebuffer_draw_region(x, y, &top);
	framebuffer_draw_region(x, y + split, &bottom);
}
```

</details>

### [`home_screen_render`](../src/screens/home_screen.c#L61)

With both pictures available, draw the two parts of the background first,
then both parts of the panel. That order lets the transparent areas show
the right colors underneath. The menu and words go on last.

Return from Files with no theme installed. Clearing the whole screen
first removes any old folder names around the menu. The title, blue row
and playback hints all use the same [sheet of letters](functions/framebuffer.md#prepare_font)
as the other screens. Only the surround changes when you install a theme.

<details>
<summary>Read the full function</summary>

With a theme, the opaque background fills the screen. The optional panel
can be partly transparent, so the background may show through its edges.
The menu itself covers columns 157 through 450 and rows 89 through 250.
Anything drawn underneath that area will be invisible.

Home draws from the UI's playback status sample and never reads the elapsed
clock. A song can keep playing without changing any visible label.

```c
void home_screen_render(void) {
	/* These pointers remain valid until the theme is freed. A panel can
	 * only come from the same folder as a successfully loaded background. */
	const ThemeImage *background = getHomeBackgroundTexture();

	/* A complete background replaces every pixel from the old screen. */
	if (background) {
		draw_home_image(0, 0, background);
		const ThemeImage *panel = getHomeMenuBackgroundTexture();
		/* Some themes supply only a background. The menu below works
		 * with or without the translucent decoration behind it. */
		if (panel) draw_home_image(HOME_MENU_X, HOME_MENU_Y, panel);
	} else {
		/* Coming back from Files without a theme, the old rows would still
		 * show around the menu. White replaces every pixel in one clear. */
		framebuffer_clear(0xffffffff);
	}

	/* The opaque menu starts at (157, 89) and covers 294 by 162 pixels.
	 * The theme can show around its edges. The blue row marks Cross as
	 * the way to browse, even when we have no pictures. */
	framebuffer_fill_rect(157, 89, 294, 162, 0xfff9f8f7);
	framebuffer_text(172, 105, "PSPlayer", 0xff443327);
	framebuffer_fill_rect(158, 128, 292, 29, 0xffd87316);
	framebuffer_text(172, 139, "X  Browse music", 0xffffffff);
	/* Use the same playback reading for the label and the hints. Idle hides the
	 * filename even when Stop has preserved a queue selection. */
	PlaybackState status = app_state.playback;
	/* After Stop the queue remembers the song for replay, but Home hides its
	 * name. Show the same idle message we use at startup. */
	if (status == PLAYBACK_IDLE) {
		framebuffer_text(172, 178, "No track selected", 0xff69594c);
	} else {
		/* Read the nested question marks from top to bottom. The first matching
		 * state chooses the text. If none matches, we have already ruled out
		 * Idle and the remaining possibility is a playback error. */
		framebuffer_text(172, 175, status == PLAYBACK_PAUSED ? "Paused" :
			status == PLAYBACK_PLAYING ? "Playing" :
			status == PLAYBACK_FINISHED ? "Finished" :
			status == PLAYBACK_LOADING ? "Opening..." : "Cannot play track", 0xff443327);
		/* Keep 37 filename bytes plus the terminating zero. The saved full
		 * path remains available for replay. */
		char title[38];
		snprintf(title, sizeof(title), "%.37s", mp3_name());
		framebuffer_text(172, 191, title, 0xff69594c);
	}
	/* Only non-idle states offer skipping. The final hint follows the same
	 * snapshot as the status above. */
	if (status != PLAYBACK_IDLE) framebuffer_text(172, 211, "Left / Right  Previous / Next", 0xff69594c);
	framebuffer_text(172, 227, status == PLAYBACK_IDLE ? "START  Exit" : "Square  Pause/resume   Triangle  Stop", 0xff69594c);
}
```

</details>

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
