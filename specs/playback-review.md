# Native MP3 playback

Start with [Now Playing](003-now-playing.md) to trace a button press or
[the queue](002-folder-playback.md) to trace a file selection. Both enter
the player through `mp3_play`. Expand one function at a time below.

The UI owns the request. The audio thread owns the open file, codec handle
and output channel. It sleeps when paused and waits inside blocking audio
output during playback. The main thread can still read buttons and draw.

## Native audio

The player starts one audio worker for the selected track. Follow one
block from [decoder_read](#decoder_read) through [output_track](#output_track)
to [audio_output_write](#audio_output_write). The same PCM pointer crosses
both boundaries. No second sample array or message queue is needed.

The [PSPSDK MP3 interface](https://pspdev.github.io/pspsdk/pspmp3_8h.html)
exposes the firmware streaming decoder. On PSP, [sceMp3](https://www.ppsspp.org/docs/development/ppsspp-internals/mp3/)
uses the audio codec service backed by the [Media Engine](https://www.ppsspp.org/docs/development/ppsspp-internals/media-engine/).
PPSSPP emulates these calls. If the firmware cannot initialize a track,
the player reports the existing playback error. There is no software
decoder bundled in the app.

The decoder owns one 16 KiB compressed input ring and 9 KiB of PCM
storage, both aligned to 64 bytes. The worker borrows those buffers
exclusively until it closes the decoder. Track order stays with the
folder queue.

## Starting a track

One kernel event flag carries commands and results for one track. The
[SDK event API](https://pspdev.github.io/pspsdk/pspthreadman_8h.html)
uses a bit mask. The UI controls RUN (1) and STOP (2). The worker
signals STARTED (4), FINISHED (8) or FAILED (16). A paused worker can
still see STOP. The UI never consumes a cancelled track's completion
as a reason to skip forward.

For example, while A drains, selecting B and then C overwrites one
waiting path. On completion of A the UI starts C directly. A final Stop
instead leaves the queue selection available for replay. See the
[PPSSPP event implementation](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceKernelEventFlag.cpp)
for the keep mask and [thread startup](https://github.com/hrydgard/ppsspp/blob/master/Core/HLE/sceKernelThread.cpp)
for the argument copy.

### [`mp3_play`](../src/audio/mp3_player.c#L221)

The UI resolves relative paths because a fresh PSP thread has no working
directory. It copies the requested name into one slot. If two skips arrive
while a channel drains, the second replaces the first without creating
another thread. An invalid path cancels any earlier pending request.

<details>
<summary>Read the full function</summary>

```c
void mp3_play(const char *file) {
    mp3_stop();
    /* Invalid requests also supersede the old track. Leave Error visible
     * and reserve space for the trailing zero on every successful copy. */
    state = PLAYBACK_ERROR;
    if (!file || strlen(file) >= sizeof(path)) return;
    /* The new thread has no working directory. A device path already
     * includes its prefix, while a relative name needs the UI's cwd. */
    if (strchr(file, ':')) {
        strcpy(path, file);
    } else {
        if (!getcwd(path, sizeof(path))) return;
        /* Budget one slash and the terminator. Check used before looking
         * at the last character so an empty prefix cannot underflow. */
        size_t used = strlen(path);
        if (!used || used + 1 + strlen(file) >= sizeof(path)) return;
        if (path[used - 1] != '/') path[used++] = '/';
        strcpy(path + used, file);
    }
    /* While draining, mp3_update will launch the most recent path.
     * Otherwise the decoder is available immediately. */
    if (retiring) state = PLAYBACK_LOADING;
    else start_worker();
}
```

</details>

### [`start_worker`](../src/audio/mp3_player.c#L133)

Only a free decoder can accept a new request. The kernel copies the
terminated path to the new thread's stack. Once startup returns, changing
the UI's path cannot redirect a file open already in progress. On a failed
launch the UI releases any kernel objects that it acquired.

<details>
<summary>Read the full function</summary>

```c
static void start_worker(void) {
    /* The worker can wait for RUN while the UI checks the result bits
     * on the same object. Start enabled, with no stale completion bits. */
    state = PLAYBACK_ERROR;
    events = sceKernelCreateEventFlag("psplayer_audio", PSP_EVENT_WAITMULTIPLE,
                                      AUDIO_RUN, NULL);
    if (events < 0) return;

    /* Retain priority 24 and the 32 KiB stack. The kernel copies the path
     * including its terminator onto that stack before StartThread returns.
     * Later UI requests may therefore reuse the one static path array. */
    worker = sceKernelCreateThread("psplayer_audio", audio_thread, 0x18,
                                    32 * 1024, PSP_THREAD_ATTR_USER, NULL);
    if (worker < 0) {
        sceKernelDeleteEventFlag(events);
        return;
    }
    atomic_store_explicit(&seconds, 0, memory_order_relaxed);
    if (sceKernelStartThread(worker, strlen(path) + 1, path) < 0) {
        /* A never-started thread is dormant and still owns an ID. */
        collect_worker();
        return;
    }
    /* Only the UI sets state. Even a fast completion waits in the flag. */
    state = PLAYBACK_LOADING;
}
```

</details>

### [`audio_thread`](../src/audio/mp3_player.c#L98)

The arguments contain a private path. The worker alone owns the file,
decoder and output. Its terminal event follows cleanup, including a
failed open. The kernel return value and the track result are separate.

<details>
<summary>Read the full function</summary>

```c
static int audio_thread(SceSize args, void *argp) {
    /* A cancelled request can be superseded before its first time slice.
     * Do not open it. A failed decoder setup unwinds its own resources. */
    int result = -1;
    if (args && wait_for_playback()) {
        int rate = decoder_open(argp);
        if (rate > 0) {
            result = output_track(rate);
            decoder_close();
        }
    }
    /* Signal only after releasing the stream. The UI discards this event
     * if it has already asked for Stop or selected a replacement. */
    sceKernelSetEventFlag(events, result == 0 ? AUDIO_FINISHED : AUDIO_FAILED);
    return 0;
}
```

</details>

## Reading an MP3

### [`decoder_open`](../src/audio/decoder.c#L118)

The return value carries the sample rate in Hz. The file, module IDs
and MP3 handle stay private. Each successful acquisition advances
`stage`. A single failure label can therefore release just the resources
acquired so far. A second open cannot overwrite a live stream.

<details>
<summary>Read the full function</summary>

```c
int decoder_open(const char *path) {
    /* Protect a live stream from replacement. A failed file open owns
     * nothing, so neither early return should invoke cleanup. */
    if (!path || stage != CLOSED) return -1;
    stream_fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    if (stream_fd < 0) return -1;
    stage = FILE_OPEN;

    /* Exclude the ID3 prefix. Reject an invalid offset, a failed seek
     * or an empty audio range before loading any firmware modules. */
    int start = stream_start(stream_fd);
    int end = sceIoLseek32(stream_fd, 0, SEEK_END);
    if (start < 0 || end <= start) goto failed;

    /* Load the underlying audio codec first, then its MP3 streaming
     * interface. Each stage advances only after a successful SDK call. */
    if (sceUtilityLoadModule(PSP_MODULE_AV_AVCODEC) < 0) goto failed;
    stage = CODEC_LOADED;
    if (sceUtilityLoadModule(PSP_MODULE_AV_MP3) < 0) goto failed;
    stage = MP3_LOADED;
    if (sceMp3InitResource() < 0) goto failed;
    stage = POOL_READY;

    /* Byte offsets describe the file. The two sizes describe the static
     * buffers that must remain alive through the last decoder call. */
    SceMp3InitArg config = {
        .mp3StreamStart = start, .mp3StreamEnd = end,
        .mp3Buf = input, .mp3BufSize = sizeof(input),
        .pcmBuf = pcm, .pcmBufSize = sizeof(pcm)
    };
    stream_handle = sceMp3ReserveMp3Handle(&config);
    if (stream_handle < 0) goto failed;
    stage = HANDLE_RESERVED;

    /* The codec needs compressed bytes before it can inspect the header.
     * A short-circuit skips initialization if the initial read failed. */
    if (refill(stream_fd, stream_handle) <= 0 || sceMp3Init(stream_handle) < 0) goto failed;
    /* The player divides the submitted frame count by this rate. Leave
     * repeat disabled so the folder queue decides what plays next. */
    int rate = sceMp3GetSamplingRate(stream_handle);
    if (rate <= 0 || sceMp3SetLoopNum(stream_handle, 0) < 0) goto failed;
    return rate;

failed:
    /* A single rollback also handles an error after handle reservation. */
    decoder_close();
    return -1;
}
```

</details>

### [`stream_start`](../src/audio/decoder.c#L49)

The decoder needs the offset after the entire ID3 tag. The separate text
reader examines only the first 4 KiB. A large tag can therefore hide the
title from the UI while leaving the audio playable.

<details>
<summary>Read the full function</summary>

```c
static int stream_start(int fd) {
    /* For tagged files, the first ten bytes hold the ID3 signature,
     * version, flags and size. A short read leaves the header incomplete. */
    unsigned char tag[10];
    if (sceIoRead(fd, tag, sizeof(tag)) != sizeof(tag)) return -1;
    /* Without a tag the first compressed byte can be at offset zero. */
    if (memcmp(tag, "ID3", 3) != 0) return 0;
    /* ID3 stores the length in four seven-bit groups. Shift the accumulated
     * count before appending each group. A set high bit invalidates it. */
    int size = 0;
    for (int i = 6; i < 10; ++i) {
        if (tag[i] & 0x80) return -1;
        size = (size << 7) | tag[i];
    }
    /* Include the header itself and, for v2.4 flag bit 4, a ten-byte
     * footer. */
    return size + 10 + (tag[3] == 4 && (tag[5] & 0x10) ? 10 : 0);
}
```

</details>

### [`refill`](../src/audio/decoder.c#L78)

The decoder supplies a file offset, destination and maximum byte count. Only bytes actually read are reported back.

<details>
<summary>Read the full function</summary>

```c
static int refill(int fd, int handle) {
    /* The codec supplies a writable region in its ring, its capacity in
     * bytes and the absolute file offset it wants next. It owns the region. */
    SceUChar8 *buffer;
    SceInt32 capacity, offset;
    if (sceMp3GetInfoToAddStreamData(handle, &buffer, &capacity, &offset) < 0) return -1;
    /* No free space means no read is needed. Reject negative ranges before
     * seeking, and stop if the file cannot reach the requested position. */
    if (capacity == 0) return 0;
    if (capacity < 0 || offset < 0 || sceIoLseek32(fd, offset, SEEK_SET) < 0) return -1;
    /* A short read is legal. Pass zero at EOF or a negative I/O error back
     * to the caller without announcing any bytes to the decoder. */
    int count = sceIoRead(fd, buffer, capacity);
    if (count <= 0) return count;
    /* Commit only bytes actually read. A failed notification leaves the
     * stream unusable even though the file read succeeded. */
    if (sceMp3NotifyAddStreamData(handle, count) < 0) return -1;
    return count;
}
```

</details>

### [`decoder_read`](../src/audio/decoder.c#L172)

The firmware writes a pointer through `&block` and returns a byte count.
One stereo frame is two 16-bit samples, so 4,608 bytes become 1,152 frames.
The caller gets the borrowed pointer only on success. An empty file read
can leave compressed data in the ring. Only the decoder's end result
signals normal completion.

<details>
<summary>Read the full function</summary>

```c
int decoder_read(int16_t **samples) {
    /* An unsuccessful read must never expose the previous block. */
    *samples = NULL;
    if (stage != HANDLE_RESERVED) return -1;

    /* The firmware decides when free ring space needs more file data.
     * Zero bytes at the end still allow it to decode buffered frames. */
    int needed = sceMp3CheckStreamDataNeeded(stream_handle);
    if (needed < 0 || (needed && refill(stream_fd, stream_handle) < 0)) return -1;

    /* Keep the returned address private until the byte count is valid.
     * The PSP can signal end with either zero bytes or a special code. */
    SceShort16 *block = NULL;
    int bytes = sceMp3Decode(stream_handle, &block);
    if (bytes == 0 || (unsigned int)bytes == MP3_END_OF_STREAM) return 0;

    /* One stereo frame contains two signed 16-bit samples. A partial
     * pair or missing address cannot be submitted to the audio channel. */
    const int frame_bytes = 2 * sizeof(*block);
    if (bytes < 0 || !block || bytes % frame_bytes != 0) return -1;
    *samples = block;
    return bytes / frame_bytes;
}
```

</details>

### [`decoder_close`](../src/audio/decoder.c#L101)

The stage records ownership even when the firmware gives us handle
zero. Each comparison includes all later stages, so a fully initialized
stream runs every cleanup call. Resetting the stage makes a second close
harmless.

<details>
<summary>Read the full function</summary>

```c
void decoder_close(void) {
    /* Each test is independent. A reserved handle also implies that the
     * pool, both firmware modules and the underlying file are ours. */
    if (stage >= HANDLE_RESERVED) sceMp3ReleaseMp3Handle(stream_handle);
    if (stage >= POOL_READY) sceMp3TermResource();
    if (stage >= MP3_LOADED) sceUtilityUnloadModule(PSP_MODULE_AV_MP3);
    if (stage >= CODEC_LOADED) sceUtilityUnloadModule(PSP_MODULE_AV_AVCODEC);
    if (stage >= FILE_OPEN) sceIoClose(stream_fd);
    /* A second close must never act on a stale file or codec handle. */
    stage = CLOSED;
}
```

</details>

## Playing a block

### [`wait_for_playback`](../src/audio/mp3_player.c#L45)

RUN is a persistent permission. A normal block passes immediately.
Pause clears the bit, so a worker with no work sleeps in the kernel.
Stop sets a separate bit, waking a paused worker. If both bits are set,
Stop takes precedence.

<details>
<summary>Read the full function</summary>

```c
static int wait_for_playback(void) {
    /* RUN stays set throughout playback, so the normal path returns
     * immediately. With neither bit set, sleep without a timer. OR lets
     * Stop wake a paused thread. The returned pattern can contain both. */
    u32 bits;
    if (sceKernelWaitEventFlag(events, AUDIO_RUN | AUDIO_STOP, PSP_EVENT_WAITOR,
                               &bits, NULL) < 0) return 0;
    return !(bits & AUDIO_STOP);
}
```

</details>

### [`output_track`](../src/audio/mp3_player.c#L60)

The worker checks permission before decoding and again before output.
A pause during a refill holds the borrowed samples until resume. Stop
can discard that one block. At 44,100 Hz a 1,152-frame submission adds
about 26 ms to the clock. Only accepted blocks count toward progress.

<details>
<summary>Read the full function</summary>

```c
static int output_track(int rate) {
    /* The first block determines the output channel's reservation size.
     * Until a nonempty track ends normally, assume the request failed. */
    AudioOutput output = {.rate = rate, .reserved = 0};
    unsigned int frames = 0;
    int result = -1;
    while (wait_for_playback()) {
        /* Zero means EOF. A negative count means a decoder error. Both
         * paths must drain any queued audio before releasing the decoder. */
        int16_t *samples;
        int count = decoder_read(&samples);
        if (count <= 0) {
            if (count == 0 && frames) result = 0;
            break;
        }
        /* Recheck after a potentially slow refill. A pause holds this
         * borrowed block until resume. Stop discards it without output. */
        if (!wait_for_playback()) break;
        if (audio_output_write(&output, samples, count) < 0) break;

        /* Count only accepted frames. The clock is independent of other
         * data, so the atomic store needs no additional ordering barrier. */
        int first = frames == 0;
        frames += count;
        atomic_store_explicit(&seconds, frames / rate, memory_order_relaxed);
        if (first) sceKernelSetEventFlag(events, AUDIO_STARTED);
    }
    /* A release failure overrides even a clean end of stream. */
    if (audio_output_close(&output) < 0) return -1;
    return result;
}
```

</details>

### [`audio_output_write`](../src/audio/audio_output.c#L42)

The first block supplies the reservation size. Later blocks normally
reuse the channel. The PSP receives the same address the decoder returned
and the full channel gain. The physical volume buttons still control how
loud the listener hears it.

<details>
<summary>Read the full function</summary>

```c
int audio_output_write(AudioOutput *output, int16_t *samples, int frames) {
    /* The PSP fixes the submission size at reservation time. A changed
     * block length needs a fresh channel. The usual path reuses it. */
    if (frames != output->reserved) {
        /* Close is harmless on the first block. A failed release must
         * prevent another reservation on the same hardware channel. */
        if (audio_output_close(output) < 0) return -1;
        if (sceAudioSRCChReserve(frames, output->rate, 2) < 0) return -1;
        output->reserved = frames;
    }
    /* Blocking output paces the worker. The channel stays at 100% gain
     * (0x8000) and the listener controls volume with the PSP buttons. */
    if (sceAudioSRCOutputBlocking(PSP_AUDIO_VOLUME_MAX, samples) < 0) return -1;
    return 0;
}
```

</details>

### [`audio_output_close`](../src/audio/audio_output.c#L18)

A blocking submission may leave samples queued. Let the last block
drain, then retry a busy channel with a bounded delay. Exhausting the
retry budget makes the track fail even after a normal decoder end.

<details>
<summary>Read the full function</summary>

```c
int audio_output_close(AudioOutput *output) {
    /* An empty stream or a failed reservation has nothing to release.
     * Consume this reservation once, even if every release attempt fails. */
    if (!output->reserved) return 0;
    output->reserved = 0;
    /* Give queued samples 35 ms to drain, then try at most 43 releases. A
     * nonnegative SDK result ends the loop immediately. */
    sceKernelDelayThread(35000);
    for (int retry = 0; retry < 43; ++retry) {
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

### [`mp3_update`](../src/audio/mp3_player.c#L163)

Main calls this once after input, even on Home. The event check returns
immediately. A completion supersedes the first output bit. When the UI
has already cancelled the worker, the result belongs to an old request.
Only a waiting Play starts another worker.

<details>
<summary>Read the full function</summary>

```c
void mp3_update(void) {
    /* No worker means no kernel query. The result bits remain readable
     * even if the first block and completion arrived in the same frame. */
    if (worker < 0) return;
    u32 bits;
    if (sceKernelPollEventFlag(events, AUDIO_STARTED | AUDIO_FINISHED | AUDIO_FAILED,
                               PSP_EVENT_WAITOR, &bits) < 0) return;
    if (!(bits & (AUDIO_FINISHED | AUDIO_FAILED))) {
        /* STARTED remains set. Apply it only once and never to a new
         * selection, a paused track or an explicit Stop. */
        if (!retiring && state == PLAYBACK_LOADING) state = PLAYBACK_PLAYING;
        return;
    }

    /* Snapshot cancellation before collecting the worker clears it.
     * Only the latest pending Play can use the released decoder. */
    int cancelled = retiring;
    if (!collect_worker()) return;
    if (cancelled) {
        if (state == PLAYBACK_LOADING) start_worker();
        return;
    }
    /* Automatic advance requires an uncancelled natural end. */
    state = bits & AUDIO_FINISHED ? PLAYBACK_FINISHED : PLAYBACK_ERROR;
}
```

</details>

### [`collect_worker`](../src/audio/mp3_player.c#L119)

The last event can arrive just before the kernel marks the thread
dormant. If deletion fails, the UI keeps the event and retries on a
later frame. The worker can never lose its flag while it still runs.

<details>
<summary>Read the full function</summary>

```c
static int collect_worker(void) {
    /* A completion event can precede the thread's return. The kernel
     * refuses deletion of a running thread. Leave its flag intact and
     * retry on the next frame instead of waiting inside the UI loop. */
    if (sceKernelDeleteThread(worker) < 0) return 0;
    sceKernelDeleteEventFlag(events);
    worker = -1;
    retiring = 0;
    return 1;
}
```

</details>

### [`mp3_toggle_pause`](../src/audio/mp3_player.c#L249)

The clear operation keeps bits selected by its mask. The complement
of RUN clears that one permission while preserving Stop and completion.
Resume sets RUN again. Neither operation changes the file position.

<details>
<summary>Read the full function</summary>

```c
void mp3_toggle_pause(void) {
    /* ClearEventFlag takes a mask of bits to KEEP. Preserve STOP and the
     * result bits. Only reflect a change accepted by the kernel. */
    if (state == PLAYBACK_PLAYING) {
        if (sceKernelClearEventFlag(events, ~AUDIO_RUN) >= 0) state = PLAYBACK_PAUSED;
    } else if (state == PLAYBACK_PAUSED) {
        /* Setting RUN wakes the sleeping worker. Other states ignore pause. */
        if (sceKernelSetEventFlag(events, AUDIO_RUN) >= 0) state = PLAYBACK_PLAYING;
    }
}
```

</details>

### [`mp3_stop`](../src/audio/mp3_player.c#L192)

Stop changes the visible state to Idle immediately. The worker still owns
the stream until it has drained and closed it. A second Stop can cancel a
waiting replacement without sending a second wakeup.

<details>
<summary>Read the full function</summary>

```c
void mp3_stop(void) {
    /* Repeated Stop or Skip requests share a single cancellation. The
     * old clock is hidden immediately and the selection stays replayable. */
    if (worker >= 0 && !retiring) {
        retiring = 1;
        sceKernelSetEventFlag(events, AUDIO_STOP);
    }
    state = PLAYBACK_IDLE;
}
```

</details>

### [`mp3_shutdown`](../src/audio/mp3_player.c#L205)

The application is leaving its input loop. It can now wait briefly for
resource release. The timeout is in microseconds. On expiry only process
exit can reclaim resources still in use by firmware. Never reuse this
shutdown path for an ordinary song change.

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
    if (worker >= 0 && sceKernelWaitThreadEnd(worker, &timeout) >= 0) {
        collect_worker();
    }
}
```

</details>

### [`mp3_state`](../src/audio/mp3_player.c#L264)

Only the UI changes this value. A completion that arrives during a draw
takes effect when main next calls mp3_update.

<details>
<summary>Read the full function</summary>

```c
PlaybackState mp3_state(void) {
    /* A worker event cannot change the UI halfway through a frame. */
    return state;
}
```

</details>

### [`mp3_seconds`](../src/audio/mp3_player.c#L273)

The worker and UI share a single atomic counter. Its value describes
submitted audio, which can lead the speakers by the channel's queue delay.
A replacement starts at zero even while its predecessor drains.

<details>
<summary>Read the full function</summary>

```c
unsigned int mp3_seconds(void) {
    /* Old audio may still be draining after Stop or a replacement. Never
     * attribute that worker's clock to a new selection or failed request. */
    if (retiring || state == PLAYBACK_IDLE || state == PLAYBACK_LOADING || state == PLAYBACK_ERROR) return 0;
    return atomic_load_explicit(&seconds, memory_order_relaxed);
}
```

</details>

### [`mp3_name`](../src/audio/mp3_player.c#L284)

The returned pointer borrows the latest UI path. The current worker
already has its own copy, so its shutdown cannot invalidate the name.

<details>
<summary>Read the full function</summary>

```c
const char *mp3_name(void) {
    /* Both paths point inside the UI's array. Skip only a real separator. */
    const char *slash = strrchr(path, '/');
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

### [`home_screen_render`](../src/screens/home_screen.c#L26)

The background always uses RGB565. The optional menu panel uses RGBA4444
for its alpha. Without a background, the [four fallback letters](functions/block-font.md#block_font_draw_home)
are drawn at the same coordinates. Playback controls go on top. Each theme region supplies
its source coordinates while Home supplies its LCD position.
Home draws from the UI's playback status sample and never reads the elapsed
clock. A song can keep playing without changing any visible label.

<details>
<summary>Read the full function</summary>

```c
void home_screen_render(void) {
	/* Ask theme state for the already loaded home background texture. */
	const TextureRegion *background = getHomeBackgroundTexture();
	const TextureRegion *menu_background = getHomeMenuBackgroundTexture();

	/* The two theme slots have fixed file formats. Expand the 16-bit
	 * background into the display buffer or draw HOME when it is absent. */
	if (background) {
		framebuffer_draw_region(0, 0, background);
	} else {
		framebuffer_clear(framebuffer_rgb(255, 255, 255));
		block_font_draw_home(framebuffer_rgb(0, 0, 0));
	}

	/* A missing panel simply leaves the background visible. Its source
	 * rectangle comes from the theme, its LCD position from this screen. */
	framebuffer_draw_region(HOME_MENU_X, HOME_MENU_Y, menu_background);

	/* The current theme panel stays visible behind the listening controls. */
	framebuffer_fill_rect(157, 89, 294, 162, 0xfff9f8f7);
	framebuffer_text(172, 105, "PSPlayer", 0xff443327);
	framebuffer_fill_rect(158, 128, 292, 29, 0xffd87316);
	framebuffer_text(172, 139, "X  Browse music", 0xffffffff);
	/* Use one state snapshot for both status and hints. Idle hides the
	 * filename even when Stop has preserved a queue selection. */
	PlaybackState status = app_state.playback;
	if (status == PLAYBACK_IDLE) {
		framebuffer_text(172, 178, "No track selected", 0xff69594c);
	} else {
		/* Choose the first matching label. After the idle check, the
		 * remaining unmatched state is a playback error. */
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

### [`psp_setup_callbacks`](../src/lib/init_subsystems/psp_callbacks.c#L69)

The UI creates a separate PSP thread. Its ID reports thread creation. The current implementation does not propagate errors from starting the thread or registering the callback.

<details>
<summary>Read the full function</summary>

```c
int psp_setup_callbacks(void) {
	/* thid identifies the new thread. The SDK arguments specify priority
	 * 0x11 and a 0xFA0-byte (4,000-byte) stack for registration and sleep. */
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

### [`callback_thread`](../src/lib/init_subsystems/psp_callbacks.c#L46)

The kernel can invoke a callback while this thread sleeps in callback-aware mode. The thread spends its idle time asleep.

<details>
<summary>Read the full function</summary>

```c
static int callback_thread(SceSize args, void *argp) {
	/* Mark unused thread startup arguments intentionally ignored. */
	(void)args;
	(void)argp;

	/* cbid identifies the callback, separate from the thread ID. Pass that
	 * ID to the kernel as the handler for system exit requests. */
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

### [`exit_callback`](../src/lib/init_subsystems/psp_callbacks.c#L26)

The callback requests shutdown. The main thread handles cleanup.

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

### [`psp_exit_requested`](../src/lib/init_subsystems/psp_callbacks.c#L87)

The main loop checks this flag before starting another update.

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
