# Native MP3 playback

Start with [Now Playing](003-now-playing.md) to trace a button press or
[the queue](002-folder-playback.md) to trace a file selection. Both enter
the decoder through `mp3_play`. Expand one function at a time below.

The UI owns the request. The audio thread owns the open file, codec handle
and output channel. It sleeps when paused and waits inside blocking audio
output during playback. The main thread can still read buttons and draw.

## Native audio

### [`mp3_play`](../src/audio/mp3_player.c#L291)

The queue lends the path for this call. The player waits for the old worker,
copies a device path or resolves a relative path, then starts the new worker.
The first demo failed with `NOCWD` because the new worker tried to open
`demo/track.mp3` relative to a working directory it did not have. The UI
now resolves that path before creating the thread.

<details>
<summary>Read the full function</summary>

```c
void mp3_play(const char *file) {
    mp3_stop();
    /* Each early return leaves an error visible. Check NULL before strlen
     * and leave one byte in the destination for the terminating zero. */
    state = PLAYBACK_ERROR;
    if (!file || strlen(file) >= sizeof(path)) return;
    /* A new PSP thread has no working directory. Resolve app-relative
     * files on the UI thread before giving the worker its private path. */
    /* A colon marks a device path such as ms0:/MUSIC/song.mp3. Otherwise
     * the current directory must supply the prefix. */
    if (strchr(file, ':')) {
        strcpy(path, file);
    } else {
        if (!getcwd(path, sizeof(path))) return;
        /* used counts bytes before the terminator. Budget one slash and a
         * final zero. Reject an empty prefix before indexing used - 1. */
        size_t used = strlen(path);
        if (!used || used + 1 + strlen(file) >= sizeof(path)) return;
        /* Append a separator only when missing. The postfix increment
         * leaves used pointing to the first byte of the filename. */
        if (path[used - 1] != '/') path[used++] = '/';
        strcpy(path + used, file);
    }
    /* Clear the previous worker's stop request only after the path is
     * ready. */
    stopping = 0;
    /* 0x18 is the PSP scheduling priority. The following argument
     * reserves a 32 KiB stack. The large codec buffers live outside it. */
    worker = sceKernelCreateThread("psplayer_audio", audio_thread, 0x18, 32 * 1024, PSP_THREAD_ATTR_USER, NULL);
    /* A negative ID cannot be started. Publish Loading before starting a
     * valid thread because it may begin writing state immediately. */
    if (worker < 0) return;
    state = PLAYBACK_LOADING;
    if (sceKernelStartThread(worker, 0, NULL) < 0) {
        /* A failed start still owns a thread ID. Discard it so Stop will
         * skip the join and the UI can report the failure. */
        sceKernelDeleteThread(worker);
        worker = -1;
        state = PLAYBACK_ERROR;
    }
}
```

</details>

### [`audio_thread`](../src/audio/mp3_player.c#L212)

Read the acquisition calls from top to bottom, then follow the cleanup labels.
If the MP3 module fails to load, the codec is already loaded and must be
released. A successful thread return only means the worker exited. The UI
uses the shared playback state to distinguish success and failure.

<details>
<summary>Read the full function</summary>

```c
static int audio_thread(SceSize args, void *argp) {
    /* The kernel requires both parameters. Casting to void marks them
     * intentionally unused because startup passes no argument block. */
    (void)args;
    (void)argp;
    /* Default to failure through every setup step. A negative file
     * descriptor means there is nothing to close. */
    int result = -1;
    int fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    if (fd < 0) goto done;
    /* start skips metadata. end is the file length in bytes. An invalid
     * offset or an empty audio range sends us straight to file cleanup. */
    int start = stream_start(fd);
    int end = sceIoLseek32(fd, 0, SEEK_END);
    if (start < 0 || end <= start) goto close_file;
    /* Each error jumps to the last resource acquired successfully. For
     * example, a failed MP3 load still leaves the codec module loaded. */
    if (sceUtilityLoadModule(PSP_MODULE_AV_AVCODEC) < 0) goto close_file;
    if (sceUtilityLoadModule(PSP_MODULE_AV_MP3) < 0) goto unload_codec;
    if (sceMp3InitResource() < 0) goto unload_mp3;

    /* Named initializers pair the valid file range with two distinct
     * buffers. sizeof reports their capacities in bytes. */
    SceMp3InitArg config = {
        .mp3StreamStart = start, .mp3StreamEnd = end,
        .mp3Buf = input, .mp3BufSize = sizeof(input),
        .pcmBuf = pcm, .pcmBufSize = sizeof(pcm)
    };
    /* A nonnegative handle must be released even if its first refill fails.
     * Short-circuiting keeps initialization from reading an empty buffer. */
    int handle = sceMp3ReserveMp3Handle(&config);
    if (handle >= 0) {
        if (refill(fd, handle) > 0 && sceMp3Init(handle) >= 0)
            result = output_track(fd, handle);
        sceMp3ReleaseMp3Handle(handle);
    }
    /* Once initialized, the resource pool needs termination even if
     * reservation failed. The following labels fall through in reverse
     * setup order. */
    sceMp3TermResource();
unload_mp3:
    sceUtilityUnloadModule(PSP_MODULE_AV_MP3);
unload_codec:
    sceUtilityUnloadModule(PSP_MODULE_AV_AVCODEC);
close_file:
    sceIoClose(fd);
done:
    /* The UI reads the result from state. Returning zero simply ends the
     * thread. On Stop the UI replaces this state after the join. */
    state = result == 0 ? PLAYBACK_FINISHED : PLAYBACK_ERROR;
    return 0;
}
```

</details>

### [`stream_start`](../src/audio/mp3_player.c#L54)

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

### [`refill`](../src/audio/mp3_player.c#L83)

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

### [`output_track`](../src/audio/mp3_player.c#L134)

The decoded byte count and the output channel's frame count use different
units. At 44,100 Hz, 4,608 bytes hold 1,152 stereo frames, or about 26 ms.
A block is counted only after the output call accepts it. The queue advances
on natural completion. A failed read or a user stop takes a different path.

The first hardware test used `0x6000` and sounded quiet. The player now
passes `PSP_AUDIO_VOLUME_MAX` (`0x8000`) for every block. This is 100% of
the channel's range. The PSP's physical +/− buttons still set the listening
level. The [log check](003-playback-tests.md#outputs) verifies this argument.

<details>
<summary>Read the full function</summary>

```c
static int output_track(int fd, int handle) {
    /* The rate is stereo frames per second. It must be positive for
     * division. Disabling codec repeats lets the UI choose the next song. */
    int rate = sceMp3GetSamplingRate(handle);
    if (rate <= 0 || sceMp3SetLoopNum(handle, 0) < 0) return -1;
    /* Count accepted frames across blocks. A zero reservation means no
     * channel needs releasing. Keep the failure result until a clean end. */
    unsigned int frames = 0;
    int reserved = 0;
    int result = -1;
    /* Stop is checked between blocks and after each pause sleep. Pausing
     * waits 20 ms and skips the decode step, preserving the stream
     * position. */
    while (!stopping) {
        if (paused) {
            sceKernelDelayThread(20000);
            continue;
        }
        /* Only refill on demand. Either a failed query or a failed refill
         * leaves the loop through the shared channel cleanup below. */
        int needed = sceMp3CheckStreamDataNeeded(handle);
        if (needed < 0 || (needed && refill(fd, handle) < 0)) break;

        /* The decoder lends a pointer to its PCM block and returns the byte
         * count separately. Use the samples before decoding the next block. */
        SceShort16 *samples = NULL;
        int bytes = sceMp3Decode(handle, &samples);
        /* Either signal ends decoding. Without previous output, an empty
         * stream counts as a failure. */
        if (bytes == 0 || (unsigned int)bytes == MP3_END_OF_STREAM) {
            if (frames) result = 0;
            break;
        }
        /* Reject a decoder error, missing buffer or incomplete stereo
         * frame. */
        if (bytes < 0 || !samples || bytes % 4 != 0) break;

        /* The PSP supplies interleaved 16-bit stereo PCM. The channel takes
         * a count of stereo frames, while sceMp3Decode returns bytes. */
        int count = bytes / 4;
        /* A reservation fixes the number of stereo frames per block.
         * Replace it only when the decoded block length changes. */
        if (count != reserved) {
            /* If release fails, return immediately to avoid a second
             * release attempt below. Clear the old size before reserving
             * stereo output. */
            if (reserved && release_channel() < 0) return -1;
            reserved = 0;
            if (sceAudioSRCChReserve(count, rate, 2) < 0) break;
            reserved = count;
        }
        /* Submit each block at full channel gain (0x8000). The PSP's +/-
         * buttons still control system volume. This blocking call paces the
         * worker at the output rate. On error, leave the loop for cleanup. */
        if (sceAudioSRCOutputBlocking(PSP_AUDIO_VOLUME_MAX, samples) < 0) break;
        /* Count a block only after successful output. Integer division
         * drops the fractional second between UI updates. */
        frames += count;
        seconds = frames / rate;
        state = PLAYBACK_PLAYING;
    }
    /* Every break and normal loop exit reaches here. A release error
     * overrides even a clean end of stream. */
    if (reserved && release_channel() < 0) return -1;
    return result;
}
```

</details>

### [`release_channel`](../src/audio/mp3_player.c#L111)

The final audio block can still be queued. A bounded wait prevents a busy channel from breaking the next song.

<details>
<summary>Read the full function</summary>

```c
static int release_channel(void) {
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

### [`mp3_toggle_pause`](../src/audio/mp3_player.c#L337)

Only a running stream can be paused. The worker checks the flag before decoding the next block.

<details>
<summary>Read the full function</summary>

```c
void mp3_toggle_pause(void) {
    /* Pause is a separate request flag. Ignore toggles while opening, idle,
     * finished or failed so a later track cannot inherit them. */
    if (state == PLAYBACK_PLAYING) paused = !paused;
}
```

</details>

### [`mp3_stop`](../src/audio/mp3_player.c#L269)

Wait for the worker to finish using its buffers before resetting the UI. The same path handles track replacement and exit.

<details>
<summary>Read the full function</summary>

```c
void mp3_stop(void) {
    /* An ID can still need cleanup after natural playback has finished.
     * Even without an ID, reset the counter and pause flag. */
    if (worker >= 0) {
        stopping = 1;
        /* A request is not completion. Join before deleting the PSP
         * thread ID or allowing the next request to overwrite path. */
        sceKernelWaitThreadEnd(worker, NULL);
        sceKernelDeleteThread(worker);
        worker = -1;
    }
    state = PLAYBACK_IDLE;
    seconds = 0;
    paused = 0;
}
```

</details>

### [`mp3_state`](../src/audio/mp3_player.c#L347)

Pause is derived from the worker state and the UI request. This means a
pause indicator may appear while the last accepted block is still draining.

<details>
<summary>Read the full function</summary>

```c
PlaybackState mp3_state(void) {
    /* Keep one snapshot of state. A completion or error takes precedence
     * over a pause request that has yet to be cleared. */
    PlaybackState current = state;
    return current == PLAYBACK_PLAYING && paused ? PLAYBACK_PAUSED : current;
}
```

</details>

### [`mp3_seconds`](../src/audio/mp3_player.c#L358)

This counts frames submitted to audio output, so the displayed time can lead the speakers slightly.

<details>
<summary>Read the full function</summary>

```c
unsigned int mp3_seconds(void) {
    /* This counter measures submitted audio. Buffered samples may still be
     * waiting to reach the speakers. */
    return seconds;
}
```

</details>

### [`mp3_name`](../src/audio/mp3_player.c#L369)

The strip shows a filename obtained from the last path. The larger Now Playing
screen can instead show the embedded title. Neither caller owns the string.

<details>
<summary>Read the full function</summary>

```c
const char *mp3_name(void) {
    /* strrchr finds the final slash. Advance past it only on a match. Both
     * return paths point inside the same static array. */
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

### [`home_screen_render`](../src/screens/home_screen.c#L29)

The background always uses RGB565. The optional menu panel uses RGBA4444
for its alpha. Without a background, the [four fallback letters](functions/block-font.md#block_font_draw_home)
are drawn at the same coordinates. Playback controls go on top.

<details>
<summary>Read the full function</summary>

```c
void home_screen_render(void) {
	/* Ask theme state for the already loaded home background texture. */
	const ThemeTexture *background = getHomeBackgroundTexture();
	const ThemeTexture *menuBackground = getHomeMenuBackgroundTexture();

	/* The two theme slots have fixed file formats. Expand the 16-bit
	 * background into the display buffer or draw HOME when it is absent. */
	if (background) {
		framebuffer_blit_rgb565(0, 0, PSP_SCREEN_WIDTH, PSP_SCREEN_HEIGHT,
		                        background->stride, background->pixels);
	} else {
		framebuffer_clear(framebuffer_rgb(255, 255, 255));
		block_font_draw_home(framebuffer_rgb(0, 0, 0));
	}

	/* Blend the optional RGBA4444 panel using its padded row stride. */
	if (menuBackground) {
		framebuffer_blit_rgba4444_alpha(HOME_MENU_X, HOME_MENU_Y, HOME_MENU_WIDTH,
		                                HOME_MENU_HEIGHT, menuBackground->stride,
		                                menuBackground->pixels);
	}

	/* The current theme panel stays visible behind the listening controls. */
	framebuffer_fill_rect(157, 89, 294, 162, 0xfff9f8f7);
	framebuffer_text(172, 105, "PSPlayer", 0xff443327);
	framebuffer_fill_rect(158, 128, 292, 29, 0xffd87316);
	framebuffer_text(172, 139, "X  Browse music", 0xffffffff);
	/* Use one state snapshot for both status and hints. Idle hides the
	 * filename even when Stop has preserved a queue selection. */
	PlaybackState status = mp3_state();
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

### [`framebuffer_init`](../src/lib/graphics/framebuffer.c#L70)

Initialize the SDK font while keeping the existing display buffers.

<details>
<summary>Read the full function</summary>

```c
void framebuffer_init(void) {
	/* Start from known draw/display buffers in VRAM. */
	drawFramebuffer = PSP_VRAM_FRAMEBUFFER_0;
	displayFramebuffer = PSP_VRAM_FRAMEBUFFER_1;

	/* Use the SDK's small bitmap font without changing display ownership. */
	pspDebugScreenInitEx(drawFramebuffer, PSP_DISPLAY_PIXEL_FORMAT_8888, 0);
	/* With the font background off, unpainted glyph pixels keep the theme
	 * color already in the buffer. */
	pspDebugScreenEnableBackColor(0);

	/* Clear both buffers before either one is shown or drawn into. */
	framebuffer_clear_full_buffer(drawFramebuffer, framebuffer_rgb(0, 0, 0));
	framebuffer_clear_full_buffer(displayFramebuffer, framebuffer_rgb(0, 0, 0));

	/* Configure the LCD for the visible PSP resolution. */
	sceDisplaySetMode(PSP_DISPLAY_MODE_LCD, PSP_SCREEN_WIDTH, PSP_SCREEN_HEIGHT);

	/* Point the display at the front buffer while rendering uses the back buffer. */
	sceDisplaySetFrameBuf(
		displayFramebuffer,
		PSP_FRAMEBUFFER_WIDTH,
		PSP_DISPLAY_PIXEL_FORMAT_8888,
		PSP_DISPLAY_SETBUF_IMMEDIATE
	);
}
```

</details>

### [`framebuffer_text`](../src/lib/graphics/framebuffer.c#L452)

Point the font renderer at the back buffer on each call because swapping changes its address.

<details>
<summary>Read the full function</summary>

```c
void framebuffer_text(int x, int y, const char *text, unsigned int color) {
	/* A swap changes which VRAM address is safe to draw into. Retarget
	 * the SDK font before emitting the first glyph of each line. */
	pspDebugScreenSetBase((u32 *)drawFramebuffer);
	/* Both the string terminator and the right edge stop the loop. Each
	 * glyph needs eight columns but the next starts seven pixels later. */
	for (; *text && x + 8 <= PSP_SCREEN_WIDTH; x += 7, ++text) {
		pspDebugScreenPutChar(x, y, color, (unsigned char)*text);
	}
}
```

</details>

### [`framebuffer_swap_buffers`](../src/lib/graphics/framebuffer.c#L101)

Wait for the queued display change before writing to the previous front buffer.

<details>
<summary>Read the full function</summary>

```c
void framebuffer_swap_buffers(void) {
	/* A temporary pointer preserves the old display address during the
	 * exchange. No image bytes need to move. */
	unsigned int *nextDrawFramebuffer;

	/* Queue the finished frame for the next vertical blank. */
	sceDisplaySetFrameBuf(
		drawFramebuffer,
		PSP_FRAMEBUFFER_WIDTH,
		PSP_DISPLAY_PIXEL_FORMAT_8888,
		PSP_DISPLAY_SETBUF_NEXTFRAME
	);

	/* The LCD still reads the old buffer until the queued change takes effect. */
	sceDisplayWaitVblankStart();

	/* Reuse the old display buffer as the next draw target. */
	nextDrawFramebuffer = displayFramebuffer;
	displayFramebuffer = drawFramebuffer;
	drawFramebuffer = nextDrawFramebuffer;
}
```

</details>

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
