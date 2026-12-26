# 003 · Now Playing and the one-song demo

**Start here.** The demo opens with one track selected and the speakers
silent. Pressing Cross starts the audio worker. The screen then shows progress
without reopening the song or cover on each frame.

This records the existing prototype. The [first release](first-release.md)
also calls for features that are still pending, including saved playback
position, embedded artwork and a persistent cover cache.

## Follow one button press

| Moment | What changes | Owner |
| --- | --- | --- |
| Boot | If `demo/track.mp3` opens, prepare a one-song queue and show Now Playing. Otherwise open Home. | File worker reads, main selects |
| Ready | The title, artist, album, length and thumbnail can already be visible. No audio thread exists yet. | Queue and track information |
| Cross | Copy the resolved path and start the decoder. | Main thread |
| First output | Report Playing after the PSP audio API accepts a block. | Audio worker |
| One second passes | Present one frame if the current screen shows a clock. Home keeps its frame. | Main thread |
| End | Try to advance once per update while Finished. The demo has no next item, so Cross replays the selection. | Main loop and queue |

A file that opens can still fail to decode. The UI distinguishes **Ready**
from **Playing** because these are separate steps. See the
[control table](../README.md#try-it-in-ppsspp) and
[test recording](../tests/fixtures/README.md).

## Startup and input

Expand each function to read the implementation. The name above each
excerpt links to the same function in the source file.

### [`main`](../src/main.c#L130)

Main starts the [file worker](005-file-worker.md) and requests the demo.
START can end startup while the probe runs. Once the first screen is known,
main samples its controls before drawing. During playback the UI accepts
file results after input and automatic queue changes, so a newer selection
can reject obsolete tags before they are displayed.
It writes the selected screen directly to [app_state](functions/startup.md#shared-application-state).
Inside the loop, main handles input, [applies audio events](playback-review.md#mp3_update)
and then tries automatic advance. For example,
pressing Stop as a song ends resets the player to Idle, preventing the queue
from starting another song. The `redraw` flag collects requests until presentation.
A cursor change and a clock tick in the same iteration still cost one draw.
[The shared record](functions/startup.md#shared-application-state) holds the
status and displayed second used by the screens. A clock change on Home
cannot request a frame because Home shows no clock.
[Begin a list](functions/framebuffer.md#framebuffer_begin_frame) only
when a frame is due. After drawing, [present it](functions/framebuffer.md#framebuffer_swap_buffers)
before allowing another track to replace the cover pixels.

<details>
<summary>Read the full function</summary>

```c
int main(void) {
	/* Only the UI changes this flag. The callback has a separate exit flag. */
	int is_running = 1;

	/* Initialize PSP/platform services before app state starts using them. */
	psp_setup_callbacks();
	init_sampling_analog();
	framebuffer_init();
	init_store();
	initSettingsState();
	initThemeState();

	/* Probe the optional album on the file worker. A missing worker
	 * leaves Home available and Files can report an open failure. */
	int preparing = file_worker_start();
	if (preparing) file_worker_track("demo/track.mp3");
	/* One flag coalesces input, status and time changes. Start with a
	 * request so even a silent launch presents its first frame. */
	int redraw = 1;
	/* Poll system exit at the frame boundary. START can also end this
	 * iteration immediately, before any more audio or drawing requests. */
	while (is_running && !psp_exit_requested()) {
		/* Decide the first screen before sampling its device indicators.
		 * Missing demo files leave Home and the empty queue intact. */
		if (preparing) {
			const FileResult *demo = file_worker_poll();
			if (demo) {
				if (demo->opened) {
					folder_queue_prepare_demo(&demo->track);
					app_state.active_screen = AUDIO_PLAYER;
				}
				preparing = 0;
			}
		}
		is_running = update_current_screen(&redraw, preparing);
		if (!is_running) break;
		if (preparing) {
			/* Keep START responsive while waiting for startup file I/O. */
			sceDisplayWaitVblankStart();
			continue;
		}
		/* Apply audio events after input. An explicit Stop or Skip wins
		 * over completion of the old song in the same frame. */
		mp3_update();
		PlaybackState status = mp3_state();
		if (status == PLAYBACK_FINISHED && folder_queue_skip(1)) {
			status = mp3_state();
			redraw = 1;
		}

		/* Apply file results after selection changes. A newer request
		 * invalidates old work before it can reach the visible state. */
		const FileResult *files = file_worker_poll();
		if (files && files->folder) {
			file_browser_accept(files->folder);
			if (app_state.active_screen == FILE_BROWSER) redraw = 1;
		} else if (files) {
			/* Only Now Playing shows tags and the cover. The other screens
			 * use the filename and need no extra frame for metadata. */
			app_state.track = files->track;
			if (app_state.active_screen == AUDIO_PLAYER) redraw = 1;
		}

		/* Home never displays a timer. Files hides it while idle or in
		 * error. Now Playing also shows progress when paused or finished. */
		unsigned int elapsed = 0;
		if (app_state.active_screen == AUDIO_PLAYER ||
		    (app_state.active_screen == FILE_BROWSER &&
		     status != PLAYBACK_IDLE && status != PLAYBACK_ERROR)) {
			elapsed = mp3_seconds();
		}
		/* Render from this exact sample. A worker update during drawing
		 * will be detected on the next pass through the loop. */
		if (status != app_state.playback || elapsed != app_state.elapsed) {
			app_state.playback = status;
			app_state.elapsed = elapsed;
			redraw = 1;
		}
		/* Keep the pending redraw until all visible rows belong to the UI.
		 * The idle branch yields a frame even when scanning a slow folder. */
		if (redraw && (app_state.active_screen != FILE_BROWSER || file_browser_ready())) {
			/* Every screen paints the full visible area. The previous
			 * front buffer can keep its older image until the next change. */
			framebuffer_begin_frame();
			render_current_screen();
			framebuffer_swap_buffers();
			redraw = 0;
		} else {
			/* Yield until the next display refresh instead of polling
			 * continuously. */
			sceDisplayWaitVblankStart();
		}
	}

	/* Only final shutdown waits for workers, with a deadline for each. */
	mp3_shutdown();
	file_worker_shutdown();
	/* End GPU use before freeing the textures it sampled. */
	framebuffer_shutdown();
	freeThemeState();
	sceKernelExitGame();
	/* Normal completion if the system exit call returns to us. */
	return 0;
}
```

</details>

### [`folder_queue_prepare_demo`](../src/audio/folder_queue.c#L43)

Only a successful startup file result installs this one-song listing.
The UI copies the record before the next poll. A missing demo leaves
the initial empty selection on Home.

<details>
<summary>Read the full function</summary>

```c
void folder_queue_prepare_demo(const TrackInfo *info) {
    /* Startup precedes all scans. Static initialization leaves zero
     * directories and a single playable row at index zero. */
    MusicFolder *demo = &folders[0];
    strcpy(demo->path, "demo");
    strcpy(demo->entries[0].name, "track.mp3");
    demo->count = 1;
    order = demo;
    app_state.track = *info;
    app_state.queue = (QueueSelection){.position = 1, .count = 1};
}
```

</details>

### [`update_current_screen`](../src/main.c#L40)

The expression `pad.Buttons & ~previous` keeps only buttons that just went
down. The return after dispatching Now Playing input prevents one Square
press from invoking both Stop in the player and Pause in the browser.
The function returns whether the application should continue. Its pointer
parameter lets the caller keep a pending redraw while input adds another
reason to draw. Ignored input leaves that flag untouched.
The [device poll](003-device-status.md#now_playing_poll) receives the
complete sample so a held switch remains visible across updates.

<details>
<summary>Read the full function</summary>

```c
static int update_current_screen(int *redraw, int preparing) {
	/* A static local starts at zero and keeps the last successful button
	 * mask between calls. The pad structure holds just this sample. */
	static unsigned int previous;
	SceCtrlData pad;
	/* A failed or empty read leaves pad unusable. Keep running and preserve
	 * the previous mask until a valid sample arrives. */
	if (sceCtrlReadBufferPositive(&pad, 1) <= 0) return 1;
	/* The bitwise complement ~previous masks out buttons already held. */
	unsigned int pressed = pad.Buttons & ~previous;
	previous = pad.Buttons;
	/* START wins over every screen action. Zero asks main to leave its
	 * loop. */
	if (pressed & PSP_CTRL_START) return 0;
	/* Only exit is meaningful before the first screen is known. */
	if (preparing) return 1;
	/* Now Playing gives Cross and Square different meanings. Returning
	 * here prevents either action leaking through to the browser. */
	if (app_state.active_screen == AUDIO_PLAYER) {
		/* Poll devices even without a press. Combine simultaneous changes
		 * into one request without skipping the input handler. */
		if (now_playing_poll(pad.Buttons)) *redraw = 1;
		if (pressed && now_playing_update(pressed)) *redraw = 1;
		return 1;
	}
	/* Other screens have no device indicators. With no rising edge the
	 * only possible update is playback, checked separately by main. */
	if (!pressed) return 1;
	/* A shoulder button needs a selection to show. Consume the whole sample
	 * on a transition so the new screen gets no extra action. */
	if ((pressed & (PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER)) && app_state.queue.count) {
		app_state.active_screen = AUDIO_PLAYER;
		*redraw = 1;
		return 1;
	}
	/* Square is independent. In the next chain, Stop wins over Previous,
	 * which in turn wins over Next when buttons arrive together. */
	if (pressed & PSP_CTRL_SQUARE) mp3_toggle_pause();
	if (pressed & PSP_CTRL_TRIANGLE) mp3_stop();
	else if (pressed & (PSP_CTRL_LEFT | PSP_CTRL_RIGHT)) {
		/* A successful skip can replace the title without changing status.
		 * At either end, the queue returns zero and we keep the old frame. */
		int direction = (pressed & PSP_CTRL_LEFT) ? -1 : 1;
		if (folder_queue_skip(direction)) *redraw = 1;
	}
	/* Files handles its own Cross action. From Home, Cross opens the list
	 * and changes screens without selecting a row. */
	if (app_state.active_screen == FILE_BROWSER) {
		if (file_browser_screen_update(pressed)) *redraw = 1;
	} else if (pressed & PSP_CTRL_CROSS) {
		file_browser_open();
		app_state.active_screen = FILE_BROWSER;
		*redraw = 1;
	}
	/* A handled press and a quiet frame both allow the loop to continue. */
	return 1;
}
```

</details>

### [`now_playing_update`](../src/screens/now_playing.c#L64)

The first matching branch wins. Cross resumes an existing paused worker,
starts a prepared song or retries after an error. During Loading it does
nothing. Returning to Files calls the [browser](002-folder-playback.md)
without rebuilding a populated list. The handler reports navigation and
successful skips. A blocked skip returns zero. Main observes pause, replay
and stop through the playback sample taken after input.

<details>
<summary>Read the full function</summary>

```c
int now_playing_update(unsigned int pressed) {
    /* The first matching action wins if two buttons rise together.
     * The main loop returns after this call so Square cannot also pause. */
    if (pressed & (PSP_CTRL_CIRCLE | PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER)) {
        /* Restore the browser's previous rows or load the initial list when
         * the app started directly in the demo. */
        file_browser_resume();
        app_state.active_screen = FILE_BROWSER;
        /* The browser replaces the whole screen, even with no rows. */
        return 1;
    } else if (pressed & PSP_CTRL_SQUARE) {
        /* Stop releases playback but keeps the selection for another Cross. */
        mp3_stop();
    } else if (pressed & PSP_CTRL_CROSS) {
        /* Cross preserves position while playing or paused. During loading
         * ignore it to avoid restarting a worker that has just launched.
         * All other states start the selection from the beginning. */
        PlaybackState state = mp3_state();
        if (state == PLAYBACK_PLAYING || state == PLAYBACK_PAUSED) mp3_toggle_pause();
        else if (state != PLAYBACK_LOADING) folder_queue_play();
    } else if (pressed & PSP_CTRL_LEFT) {
        /* A signed step of -1 or +1 lets the queue enforce both boundaries. */
        return folder_queue_skip(-1);
    } else if (pressed & PSP_CTRL_RIGHT) {
        /* A rejected skip at the end leaves the display unchanged. */
        return folder_queue_skip(1);
    }
    /* Main compares playback after input. A pause, stop or replay can
     * change the status without changing the selected song. */
    return 0;
}
```

</details>

### [`folder_queue_play`](../src/audio/folder_queue.c#L80)

The queue retains the directory, names and position across Stop.
[play_track](002-folder-playback.md#play_track) rebuilds the path and calls
[mp3_play](playback-review.md#mp3_play), which resolves app-relative paths
before starting a worker. When replacing a song, the UI keeps the most
recent path until the retiring worker releases the decoder. Pause retains
the current decoder.

<details>
<summary>Read the full function</summary>

```c
void folder_queue_play(void) {
    /* Position zero means no selection. Avoid indexing before row zero. */
    if (app_state.queue.position == 0) return;
    play_track(0);
}
```

</details>

## Reading one song

The [file worker](005-file-worker.md) opens the file to read tags. The decoder uses its own handle and
skips the whole ID3 tag before decoding audio. These independent positions
let metadata parsing stop early without moving the audio stream.

| Source | Display | Missing or unsupported value |
| --- | --- | --- |
| TIT2 | Song title | Filename |
| TPE1 | Artist | Unknown artist |
| TALB | Album | Folder name |
| TLEN | Whole seconds converted from milliseconds | Empty progress bar and `--:--` |
| `cover.jpg` then `cover.png` | Square RGB565 thumbnail | PSPlayer placeholder |

### [`track_info_defaults`](../src/audio/track_info.c#L227)

This routine uses no file access. Both the immediate UI view and the
unpublished worker result begin with the same fallback text. Clearing
the entire record also removes the old borrowed cover pointer.

<details>
<summary>Read the full function</summary>

```c
void track_info_defaults(TrackInfo *info, const char *folder, const char *path) {
    /* Install fallback strings before opening the file. A failed read
     * must never leave the old song's artist, duration or cover visible. */
    memset(info, 0, sizeof(*info));
    /* name and album point at the last slash in each path. If a slash is
     * absent, use the entire input as the fallback label. */
    const char *name = strrchr(path, '/');
    snprintf(info->title, sizeof(info->title), "%s", name ? name + 1 : path);
    const char *album = strrchr(folder, '/');
    snprintf(info->album, sizeof(info->album), "%s", album ? album + 1 : folder);
}
```

</details>

### [`track_info_load`](../src/audio/track_info.c#L246)

The worker reads into its own result slot. Opening the file is enough
for success even if no tags or cover exist. The main thread decides
whether the result still describes the selected song.

<details>
<summary>Read the full function</summary>

```c
int track_info_load(TrackInfo *info, const char *folder, const char *path) {
    track_info_defaults(info, folder, path);
    /* Open a separate read stream so seeking here cannot disturb audio.
     * Failure leaves the defaults in place and skips the cover lookup. */
    FILE *file = fopen(path, "rb");
    if (!file) return 0;
    read_tags(info, file);
    fclose(file);
    info->cover = load_cover(folder);
    /* Opening the track is enough for success even when artwork is missing. */
    return 1;
}
```

</details>

### [`read_tags`](../src/audio/track_info.c#L164)

The scratch buffer is static and holds the first 4,096 bytes of the file,
including the ten-byte header. The parser handles plain ID3v2.3 and v2.4
text frames. It stops at a partial frame, skips unsupported encodings and
substitutes a question mark for each byte outside printable ASCII. A large
picture before a title can therefore leave the filename visible.

<details>
<summary>Read the full function</summary>

```c
static void read_tags(TrackInfo *info, FILE *file) {
    /* Only inspect the first 4 KiB. Larger tags still play through stream_start. */
    static unsigned char tag[4096];
    /* Only the bytes returned by fread belong to this track. Require a full
     * header, ID3 signature and supported major version before indexing it. */
    size_t bytes = fread(tag, 1, sizeof(tag), file);
    if (bytes < 10 || memcmp(tag, "ID3", 3) || (tag[3] != 3 && tag[3] != 4)) return;
    /* Unsynchronisation and extended headers require extra parsing.
     * In either case use the filename rather than guessing frame offsets. */
    if (tag[5] & 0xc0) return;
    /* end is the first byte outside the tag. Clamp it to the bytes actually
     * read so a large tag cannot expose stale scratch data. */
    size_t end = 10 + read_size(tag + 6, 7);
    if (end > bytes) end = bytes;
    /* pos skips the tag header. Each iteration needs a complete frame
     * header, then advances by the variable payload length inside the loop. */
    for (size_t pos = 10; pos + 10 <= end;) {
        /* frame points at the four-byte field name. Only version 4 frame
         * sizes use seven bits per byte. Version 3 uses all eight. */
        const unsigned char *frame = tag + pos;
        unsigned int size = read_size(frame + 4, tag[3] == 4 ? 7 : 8);
        pos += 10;
        /* pos now points past the ten-byte frame header. Subtraction
         * lets us check an untrusted size before adding it to pos. */
        if (!size || size > end - pos) break;
        /* Keep a pointer to this payload and advance pos first. A later
         * continue will therefore begin at the next frame. */
        const unsigned char *data = tag + pos;
        pos += size;
        /* Byte zero selects the text encoding. Only printable ASCII
         * bytes survive the Latin-1 and UTF-8 paths. A multibyte character
         * can produce several question marks. Skip flagged formats. */
        if (frame[9] || size < 2 || (data[0] != 0 && data[0] != 3)) continue;
        /* n counts copied bytes. Skip the encoding marker, stop at a zero
         * byte or either buffer limit, and leave room for the final zero. */
        char text[96];
        unsigned int n = 0;
        while (n + 1 < size && n + 1 < sizeof(text) && data[n + 1]) {
            /* Replace a nonprintable byte with one visible question mark. */
            unsigned char ch = data[n + 1];
            text[n++] = ch >= 32 && ch < 127 ? ch : '?';
        }
        /* Reserve the last byte for a terminator. Each destination in
         * TrackInfo has the same 96-byte capacity as this scratch string. */
        text[n] = 0;
        /* Empty fields preserve defaults. Compare exactly four bytes
         * because these frame IDs have no C string terminator. */
        if (!n) continue;
        if (!memcmp(frame, "TIT2", 4)) strcpy(info->title, text);
        else if (!memcmp(frame, "TPE1", 4)) strcpy(info->artist, text);
        else if (!memcmp(frame, "TALB", 4)) strcpy(info->album, text);
        /* TLEN stores milliseconds as decimal text. The demo's 94200
         * becomes 94 whole seconds, displayed as 01:34. */
        else if (!memcmp(frame, "TLEN", 4)) info->duration = strtoul(text, NULL, 10) / 1000;
    }
}
```

</details>

### [`read_size`](../src/audio/track_info.c#L143)

ID3 stores some lengths in four groups of seven bits. For example,
`00 00 08 00` denotes 1,024 bytes in the demo's tag header. The same
bytes would mean 2,048 for a v2.3 frame length. The high-bit check prevents
a malformed seven-bit group from extending the scan.

<details>
<summary>Read the full function</summary>

```c
static unsigned int read_size(const unsigned char *bytes, int bits) {
    /* Append four groups in file order. In seven-bit mode, 128 and above
     * set a forbidden bit, so return the parser's stop value. */
    unsigned int value = 0;
    for (int i = 0; i < 4; ++i) {
        if (bits == 7 && bytes[i] > 127) return 0;
        value = (value << bits) | bytes[i];
    }
    /* The complete value is a byte count. The frame reader treats zero as
     * the end of usable data. */
    return value;
}
```

</details>

### [`load_cover`](../src/audio/track_info.c#L81)

The UI checks the folder key before opening any image. On a miss, the
loop tries `cover.jpg` first. A missing, corrupt or oversized JPEG lets
the loop try `cover.png`. A successful decode ends the loop immediately.
The input limit is 512 pixels on each axis. If both attempts fail, the
empty key lets the next selection try again and the screen shows a placeholder.

The demo's 250 × 250 image becomes a 168 × 168 thumbnail. A rectangular
image is cropped around its center. The loader reads only the sampled
pixels from the decoded buffer, calls [cover_pixel](#cover_pixel) for
each one and then frees that buffer. A 256 × 256 RGB565 page costs 131,072 bytes.
The visible 168 × 168 crop occupies 56,448 bytes within that page.
The loader writes back the populated rows to RAM for the GE. An edit to an already loaded cover becomes visible after switching
folders or restarting the app. Embedded pictures and the
[disk cache](architecture.md#album-artwork-cache) are still pending.

<details>
<summary>Read the full function</summary>

```c
static const TextureRegion *load_cover(const char *folder) {
    /* strcmp returns zero on a match. Clear a mismatched key before
     * decoding so failure cannot attach the old pixels to the new folder. */
    if (!strcmp(folder, cover_folder)) return &cover_region;
    cover_folder[0] = 0;
    /* The order preserves existing JPEG covers. The names are constant
     * across calls, while the temporary path belongs to this selection. */
    static const char *const names[] = {"cover.jpg", "cover.png"};
    char path[MP3_PATH_SIZE];
    /* A successful decode sets the dimensions in pixels and channel count.
     * Keep the native byte layout so RGB covers need no extra alpha byte. */
    int width, height, channels;
    unsigned char *image = NULL;
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
        /* snprintf counts bytes excluding the terminating zero. Skip errors
         * and truncated paths so we never open a partial filename. */
        int length = snprintf(path, sizeof(path), "%s/%s", folder, names[i]);
        if (length < 0 || (size_t)length >= sizeof(path)) continue;

        /* Missing, invalid and oversized files leave image NULL. Stop at
         * the first success so only one decoded image needs storage. */
        image = stbi_load(path, &width, &height, &channels, STBI_default);
        if (image) break;
    }
    /* Leave the key empty and let the screen draw its placeholder. */
    if (!image) return NULL;

    /* Sample a centered square. A 400 by 300 cover drops 50 columns on
     * each side. Integer division picks one source pixel per output pixel. */
    int side = width < height ? width : height;
    /* y and x count destination pixels. Compute the source row once per
     * output row, then map each column within the same crop. */
    for (int y = 0; y < COVER_SIZE; ++y) {
        int row = (height - side) / 2 + y * side / COVER_SIZE;
        for (int x = 0; x < COVER_SIZE; ++x) {
            int col = (width - side) / 2 + x * side / COVER_SIZE;
            /* Convert the source pixel index to a byte offset using the
             * decoded layout. Only sampled pixels need conversion. */
            const unsigned char *p = image + channels * (row * width + col);
            /* Skip texture padding between adjacent visible rows. */
            pixels[y * COVER_TEXTURE_SIZE + x] = cover_pixel(p, channels);
        }
    }
    /* The static thumbnail now holds every output pixel. Free the temporary
     * image before marking this folder reusable and lending out the pixels. */
    stbi_image_free(image);
    /* The GE reads RAM directly. Write back only the populated rows,
     * once per successful conversion, before publishing the folder key. */
    sceKernelDcacheWritebackRange(pixels, COVER_TEXTURE_SIZE * COVER_SIZE * sizeof(*pixels));
    snprintf(cover_folder, sizeof(cover_folder), "%s", folder);
    return &cover_region;
}
```

</details>

### [`cover_pixel`](../src/audio/track_info.c#L50)

The decoder reports the number of bytes per pixel. For a grayscale PNG,
one byte supplies all three colors. A second byte supplies opacity. For
color images, the first three bytes hold red, green and blue and an
optional fourth byte supplies opacity. Keeping this layout saves one byte
per RGB pixel compared with expanding every cover to RGBA.

The PSP thumbnail has no space for opacity, so the conversion blends
transparent pixels with white once during selection. For example, red
with opacity 128 becomes (255, 127, 127). Packing into five red bits,
six green bits and five blue bits loses some precision. When the screen
expands those values it shows (255, 125, 123), the pink pixel checked by
the [folder artwork test](003-playback-tests.md#folder-artwork).

<details>
<summary>Read the full function</summary>

```c
static unsigned short cover_pixel(const unsigned char *p, int channels) {
    /* Gray images store brightness in byte zero. Repeat it for all three
     * colors. Only RGB and RGBA have separate green and blue bytes. */
    unsigned int red = p[0];
    unsigned int green = channels >= STBI_rgb ? p[1] : red;
    unsigned int blue = channels >= STBI_rgb ? p[2] : red;

    /* Only gray-alpha and RGBA store opacity in the last byte. RGB565 has
     * no alpha bits, so blend with the white Now Playing background once.
     * Alpha 0 gives white and 255 keeps the color. Add 127 to round the
     * division by 255 to the nearest integer. */
    if (channels == STBI_grey_alpha || channels == STBI_rgb_alpha) {
        unsigned int alpha = p[channels - 1];
        red = 255 - ((255 - red) * alpha + 127) / 255;
        green = 255 - ((255 - green) * alpha + 127) / 255;
        blue = 255 - ((255 - blue) * alpha + 127) / 255;
    }

    /* Keep the high bits of each channel. Red occupies bits 0..4,
     * green 5..10 and blue 11..15 in the PSP's RGB565 layout. */
    return (red >> 3) | ((green >> 2) << 5) | ((blue >> 3) << 11);
}
```

</details>

## Drawing the screen

### [`render_current_screen`](../src/main.c#L103)

One screen draws each frame. The main loop owns the swap, so no screen can present a half-drawn frame through this dispatch.

<details>
<summary>Read the full function</summary>

```c
static void render_current_screen(void) {
	/* Each break ends this dispatch after one renderer. Falling through
	 * would let the next screen paint over the first. */
	switch (app_state.active_screen) {
		case HOME:
			home_screen_render();
			break;
		case FILE_BROWSER:
			file_browser_screen_render();
			break;
		case AUDIO_PLAYER:
			now_playing_render();
			break;
		default:
			/* Draw HOME as a visual fallback if state somehow becomes invalid. */
			home_screen_render();
			break;
	}
}
```

</details>

### [`now_playing_render`](../src/screens/now_playing.c#L180)

The screen borrows `app_state.track` and reads main's playback sample.
Its clock and bar use `app_state.elapsed` even if another block of audio
finishes while the GE is drawing. The
header and button label reflect that state. The title is drawn twice one
pixel apart for weight. The UI shows 35 bytes per line even though the
metadata record has space for 95 plus the terminating zero.
The [status row](003-device-status.md#draw_device_status) reads the
latest cached device snapshot just below the playback controls.

<details>
<summary>Read the full function</summary>

```c
void now_playing_render(void) {
    /* Borrow the selected record and the playback sample that triggered
     * this frame. The audio thread can continue while we draw. */
    const TrackInfo *track = &app_state.track;
    PlaybackState state = app_state.playback;
    /* Indexed by PlaybackState. Keep the order in sync with mp3_player.h
     * and the browser's status strip if a new state is added. */
    const char *states[] = {"Ready", "Loading", "Playing", "Paused", "Finished", "Cannot play"};
    /* Reuse the same terminated buffer for the queue position and each text
     * field after drawing the preceding string. */
    char text[48];
    framebuffer_clear(WHITE);
    /* Paint 30 horizontal strips. The base intensity c decreases by two per
     * row and the small channel offsets give the header a cool tint. */
    for (int y = 0; y < 30; ++y) {
        unsigned int c = 251 - 2 * y;
        framebuffer_fill_rect(0, y, 480, 1, framebuffer_rgb(c, c + 1, c + 4));
    }
    framebuffer_fill_rect(0, 30, 480, 1, 0xff9c938b);
    framebuffer_text(15, 11, states[state], BLUE);
    framebuffer_text(201, 11, "Now Playing", INK);
    /* Align the end of the queue label at x = 465 by subtracting its full
     * width, seven pixels per byte. */
    snprintf(text, sizeof(text), "%d of %d", app_state.queue.position, app_state.queue.count);
    framebuffer_text(465 - 7 * (int)strlen(text), 11, text, INK);

    draw_cover(track);
    snprintf(text, sizeof(text), "%.35s", track->title);
    /* The SDK bitmap font advances seven pixels per byte. Limit each
     * line to 35 bytes and offset a second title pass by one pixel for weight. */
    framebuffer_text(208, 72, text, INK);
    framebuffer_text(209, 72, text, INK);
    /* A zero first byte marks an empty artist. Use a display-only fallback
     * without changing the stored tag. */
    snprintf(text, sizeof(text), "%.35s", track->artist[0] ? track->artist : "Unknown artist");
    framebuffer_text(208, 95, text, BLUE);
    snprintf(text, sizeof(text), "%.35s", track->album);
    framebuffer_text(208, 114, text, GRAY);
    framebuffer_fill_rect(208, 142, 250, 1, 0xffe9e5e1);
    framebuffer_text(208, 170, "< Prev", GRAY);
    framebuffer_text(416, 170, "Next >", GRAY);
    framebuffer_fill_rect(279, 159, 108, 30, BLUE);
    framebuffer_fill_rect(280, 160, 106, 1, 0xfff6bc71);
    /* Point at a literal for the current action. The default label covers
     * Ready, Loading and Error, although input ignores Cross while loading. */
    const char *action = state == PLAYBACK_PLAYING ? "X  Pause" :
                         state == PLAYBACK_PAUSED ? "X  Resume" :
                         state == PLAYBACK_FINISHED ? "X  Replay" : "X  Play";
    /* Subtract half the text width to center the action at x = 333. */
    framebuffer_text(333 - 7 * (int)strlen(action) / 2, 170, action, WHITE);
    draw_device_status();
    draw_progress(track->duration, app_state.elapsed);
    framebuffer_fill_rect(0, 250, 480, 22, 0xfff3f0ed);
    framebuffer_text(18, 257, "O  Files", GRAY);
    framebuffer_text(198, 257, "Square  Stop", GRAY);
    framebuffer_text(383, 257, "START  Exit", GRAY);
}
```

</details>

### [`draw_cover`](../src/screens/now_playing.c#L107)

The border and shadow sit behind the image. The loader defines a
168 × 168 region on a 256-wide texture. Rows start 512 bytes apart.
The screen places that region at (19, 47). The destination has its
own 512-pixel stride with four bytes per pixel.

<details>
<summary>Read the full function</summary>

```c
static void draw_cover(const TrackInfo *track) {
    /* Paint the larger shadow first, then a narrower border behind the
     * square image. All dimensions here are screen pixels. */
    framebuffer_fill_rect(COVER_X - 1, COVER_Y, COVER_SIZE + 4, COVER_SIZE + 4, 0xffd7d2cc);
    framebuffer_fill_rect(COVER_X - 1, COVER_Y - 1, COVER_SIZE + 2, COVER_SIZE + 2, 0xff908377);
    /* Sample only the visible square, skipping the rest of each row.
     * A missing pointer selects a text placeholder. */
    if (track->cover) {
        framebuffer_draw_region(COVER_X, COVER_Y, track->cover);
    } else {
        framebuffer_fill_rect(COVER_X, COVER_Y, COVER_SIZE, COVER_SIZE, 0xffe8e4df);
        framebuffer_text(77, 127, "PSPlayer", GRAY);
    }
}
```

</details>

### [`draw_progress`](../src/screens/now_playing.c#L127)

The sample has a TLEN value of 94,200 ms. At 47 elapsed seconds the
348-pixel bar is half full. Integer division gives whole seconds. A
missing duration still allows elapsed time to advance, and a duration
shorter than the audio cannot overflow the bar.

<details>
<summary>Read the full function</summary>

```c
static void draw_progress(unsigned int duration, unsigned int elapsed) {
    /* Format one time at a time into a local string. Division gives minutes
     * and the remainder gives seconds from 00 through 59. */
    char text[24];
    snprintf(text, sizeof(text), "%02u:%02u", elapsed / 60, elapsed % 60);
    framebuffer_text(19, 231, text, INK);
    /* A zero duration means the tag supplied no usable length. The elapsed
     * clock still works and the total becomes a placeholder. */
    if (duration) snprintf(text, sizeof(text), "%02u:%02u", duration / 60, duration % 60);
    else strcpy(text, "--:--");
    framebuffer_text(423, 231, text, GRAY);
    /* The 350-pixel outline leaves 348 pixels inside. At 47 of 94
     * seconds the fill is 174 pixels. Guard zero and cap late audio at
     * the right edge because the metadata is only an estimate. */
    int width = duration ? (elapsed >= duration ? 348 : (int)(348 * elapsed / duration)) : 0;
    framebuffer_fill_rect(65, 230, 350, 10, 0xffb9aea6);
    framebuffer_fill_rect(66, 231, 348, 8, 0xffe7e4e1);
    framebuffer_fill_rect(66, 231, width, 8, BLUE);
    framebuffer_fill_rect(66, 231, width, 3, 0xffec933b);
}
```

</details>

## What was checked

The [PPSSPP demo](003-playback-tests.md#one-song-demo) showed Ready,
Playing and Finished with the album cover in separate JPEG and PNG runs.
The audio API received stereo data in both runs. The
[artwork tests](003-playback-tests.md#folder-artwork) also checked decoder
fallback and transparency. On the [PSP-3000](003-playback-tests.md#psp-3000-listening-check),
the first run stalled at 00:05. The retry reached 01:34 with audible piano,
stable PNG artwork, working pause and resume, and a clean exit with START.
