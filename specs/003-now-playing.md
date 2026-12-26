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
| Boot | If `demo/track.mp3` opens, prepare a one-song queue and show Now Playing. Otherwise open Home. | Main thread |
| Ready | The title, artist, album, length and thumbnail can already be visible. No audio thread exists yet. | Queue and track information |
| Cross | Copy the resolved path and start the decoder. | Main thread |
| First output | Report Playing after the PSP audio API accepts a block. | Audio worker |
| One second passes | Redraw both buffers over two refreshes using the updated elapsed time. | Main thread |
| End | Try to advance once per update while Finished. The demo has no next item, so Cross replays the selection. | Main loop and queue |

A file that opens can still fail to decode. The UI distinguishes **Ready**
from **Playing** because these are separate steps. See the
[control table](../README.md#try-it-in-ppsspp) and
[test recording](../tests/fixtures/README.md).

## Startup and input

Expand each function to read the implementation. The name above each
excerpt links to the same function in the source file.

### [`main`](../src/main.c#L120)

The main thread initializes services before checking for the optional demo.
Inside the loop, input is processed before automatic advance. For example,
pressing Stop as a song ends resets the player to Idle, preventing the queue
from starting another song. The redraw counter covers both video buffers.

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

	/* The conditional picks Now Playing only if the demo file opened. This
	 * prepares the display without starting the decoder. */
	setActiveScreen(folder_queue_prepare_demo() ? AUDIO_PLAYER : HOME);
	/* One swap exchanges the display and draw targets. Two draws put the
	 * change in both buffers. During steady playback a new elapsed second
	 * triggers a refresh while input is still sampled every frame. */
	int redraw = 2;
	/* Cache the previous status and whole seconds for change detection. The
	 * two initial draws also cover a completely idle startup. */
	PlaybackState last_state = PLAYBACK_IDLE;
	unsigned int last_time = 0;
	/* Poll system exit at the frame boundary. START can also end this
	 * iteration immediately, before any more audio or drawing requests. */
	while (is_running && !psp_exit_requested()) {
		is_running = update_current_screen(&redraw);
		if (!is_running) break;
		/* Stop and explicit selections take priority over automatic advance. */
		if (mp3_state() == PLAYBACK_FINISHED && folder_queue_skip(1)) redraw = 2;
		/* Sample status and seconds after any skip. Either can change while
		 * no button is pressed, even during the same second. */
		PlaybackState status = mp3_state();
		unsigned int elapsed = mp3_seconds();
		if (status != last_state || elapsed != last_time) {
			redraw = 2;
			last_state = status;
			last_time = elapsed;
		}
		/* Count down once per presented buffer. The swap already waits for
		 * vertical blank, so only an idle iteration needs its own wait. */
		if (redraw) {
			render_current_screen();
			framebuffer_swap_buffers();
			--redraw;
		} else {
			/* Yield until the next display refresh instead of polling
			 * continuously. */
			sceDisplayWaitVblankStart();
		}
	}

	/* Release app-owned state before returning to the PSP shell. */
	mp3_stop();
	freeThemeState();
	sceKernelExitGame();
	/* Normal completion if the system exit call returns to us. */
	return 0;
}
```

</details>

### [`folder_queue_prepare_demo`](../src/audio/folder_queue.c#L34)

The literal path is relative to the application. A successful open fills
the queue without requesting playback. The screen displays position one
even if the original album's ID3 track number is six.

<details>
<summary>Read the full function</summary>

```c
int folder_queue_prepare_demo(void) {
    /* Return before changing the queue if the file cannot be opened.
     * Missing artwork alone still allows the one-track selection. */
    if (!track_info_load("demo", "demo/track.mp3")) return 0;
    strcpy(directory, "demo");
    strcpy(tracks[0], "track.mp3");
    strcpy(path, "demo/track.mp3");
    /* The first array slot is zero, while the listener will see track one.
     * Success here means ready for input. */
    current = 0;
    length = 1;
    return 1;
}
```

</details>

### [`update_current_screen`](../src/main.c#L38)

The expression `pad.Buttons & ~previous` keeps only buttons that just went
down. The return after dispatching Now Playing input prevents one Square
press from invoking both Stop in the player and Pause in the browser.
The [device poll](003-device-status.md#now_playing_poll) receives the
complete sample so a held switch remains visible across updates.

<details>
<summary>Read the full function</summary>

```c
static int update_current_screen(int *redraw) {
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
	/* A new press can change the UI even if playback time stays the same. */
	if (pressed) *redraw = 2;

	/* START wins over every screen action. Zero asks main to leave its
	 * loop. */
	if (pressed & PSP_CTRL_START) return 0;
	/* Now Playing gives Cross and Square different meanings. Returning
	 * here prevents either action leaking through to the browser. */
	if (getActiveScreen() == AUDIO_PLAYER) {
		/* The jack, HOLD and volume can change without a new game button.
		 * Refresh both buffers even when the song is paused. */
		if (now_playing_poll(pad.Buttons)) *redraw = 2;
		now_playing_update(pressed);
		return 1;
	}
	/* A shoulder button needs a selection to show. Consume the whole sample
	 * on a transition so the new screen gets no extra action. */
	if ((pressed & (PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER)) && folder_queue_count()) {
		setActiveScreen(AUDIO_PLAYER);
		return 1;
	}
	/* Square is independent. In the next chain, Stop wins over Previous,
	 * which in turn wins over Next when buttons arrive together. */
	if (pressed & PSP_CTRL_SQUARE) mp3_toggle_pause();
	if (pressed & PSP_CTRL_TRIANGLE) mp3_stop();
	else if (pressed & PSP_CTRL_LEFT) folder_queue_skip(-1);
	else if (pressed & PSP_CTRL_RIGHT) folder_queue_skip(1);
	/* Files handles its own Cross action. From Home, Cross opens the list
	 * and changes screens without selecting a row. */
	if (getActiveScreen() == FILE_BROWSER) {
		file_browser_screen_update(pressed);
	} else if (pressed & PSP_CTRL_CROSS) {
		file_browser_open();
		setActiveScreen(FILE_BROWSER);
	}
	/* A handled press and a quiet frame both allow the loop to continue. */
	return 1;
}
```

</details>

### [`now_playing_update`](../src/screens/now_playing.c#L63)

The first matching branch wins. Cross resumes an existing paused worker,
starts a prepared song or retries after an error. During Loading it does
nothing. Returning to Files calls the [browser](002-folder-playback.md)
without rebuilding a populated list.

<details>
<summary>Read the full function</summary>

```c
void now_playing_update(unsigned int pressed) {
    /* The first matching action wins if two buttons rise together.
     * The main loop returns after this call so Square cannot also pause. */
    if (pressed & (PSP_CTRL_CIRCLE | PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER)) {
        /* Restore the browser's previous rows or load the initial list when
         * the app started directly in the demo. */
        file_browser_resume();
        setActiveScreen(FILE_BROWSER);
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
        folder_queue_skip(-1);
    } else if (pressed & PSP_CTRL_RIGHT) {
        folder_queue_skip(1);
    }
}
```

</details>

### [`folder_queue_play`](../src/audio/folder_queue.c#L52)

The queue retains the path across Stop. Replay calls
[mp3_play](playback-review.md#mp3_play), which resolves app-relative paths
before creating a new PSP thread. Pause retains the current decoder instead.

<details>
<summary>Read the full function</summary>

```c
void folder_queue_play(void) {
    /* Before a selection the saved path is meaningless. Index zero is a
     * valid first track, so a simple truth test would skip it. */
    if (current >= 0) mp3_play(path);
}
```

</details>

## Reading one song

The UI opens the file to read tags. The decoder uses its own handle and
skips the whole ID3 tag before decoding audio. These independent positions
let metadata parsing stop early without moving the audio stream.

| Source | Display | Missing or unsupported value |
| --- | --- | --- |
| TIT2 | Song title | Filename |
| TPE1 | Artist | Unknown artist |
| TALB | Album | Folder name |
| TLEN | Whole seconds converted from milliseconds | Empty progress bar and `--:--` |
| `cover.jpg` then `cover.png` | Square RGB565 thumbnail | PSPlayer placeholder |

### [`track_info_load`](../src/audio/track_info.c#L219)

Clear the previous record and establish defaults before opening the file.
Opening it successfully is sufficient to return 1. Tag parsing and artwork
loading are optional. Both currently run synchronously during selection.

<details>
<summary>Read the full function</summary>

```c
int track_info_load(const char *folder, const char *path) {
    /* Install fallback strings before opening the file. A failed read
     * must never leave the old song's artist, duration or cover visible. */
    memset(&info, 0, sizeof(info));
    /* name and album point at the last slash in each path. If a slash is
     * absent, use the entire input as the fallback label. */
    const char *name = strrchr(path, '/');
    snprintf(info.title, sizeof(info.title), "%s", name ? name + 1 : path);
    const char *album = strrchr(folder, '/');
    snprintf(info.album, sizeof(info.album), "%s", album ? album + 1 : folder);
    /* Open a separate read stream so seeking here cannot disturb audio.
     * Failure leaves the defaults in place and skips the cover lookup. */
    FILE *file = fopen(path, "rb");
    if (!file) return 0;
    read_tags(file);
    fclose(file);
    info.cover = load_cover(folder);
    /* Opening the track is enough for success even when artwork is missing. */
    return 1;
}
```

</details>

### [`read_tags`](../src/audio/track_info.c#L155)

The scratch buffer is static and holds the first 4,096 bytes of the file,
including the ten-byte header. The parser handles plain ID3v2.3 and v2.4
text frames. It stops at a partial frame, skips unsupported encodings and
substitutes a question mark for each byte outside printable ASCII. A large
picture before a title can therefore leave the filename visible.

<details>
<summary>Read the full function</summary>

```c
static void read_tags(FILE *file) {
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
        if (!memcmp(frame, "TIT2", 4)) strcpy(info.title, text);
        else if (!memcmp(frame, "TPE1", 4)) strcpy(info.artist, text);
        else if (!memcmp(frame, "TALB", 4)) strcpy(info.album, text);
        /* TLEN stores milliseconds as decimal text. The demo's 94200
         * becomes 94 whole seconds, displayed as 01:34. */
        else if (!memcmp(frame, "TLEN", 4)) info.duration = strtoul(text, NULL, 10) / 1000;
    }
}
```

</details>

### [`read_size`](../src/audio/track_info.c#L135)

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

### [`load_cover`](../src/audio/track_info.c#L77)

The UI checks the folder key before opening any image. On a miss, the
loop tries `cover.jpg` first. A missing, corrupt or oversized JPEG lets
the loop try `cover.png`. A successful decode ends the loop immediately.
The input limit is 512 pixels on each axis. If both attempts fail, the
empty key lets the next selection try again and the screen shows a placeholder.

The demo's 250 × 250 image becomes a 168 × 168 thumbnail. A rectangular
image is cropped around its center. The loader reads only the sampled
pixels from the decoded buffer, calls [cover_pixel](#cover_pixel) for
each one and then frees that buffer. The shared thumbnail costs 56,448
bytes. An edit to an already loaded cover becomes visible after switching
folders or restarting the app. Embedded pictures and the
[disk cache](architecture.md#album-artwork-cache) are still pending.

<details>
<summary>Read the full function</summary>

```c
static const unsigned char *load_cover(const char *folder) {
    /* strcmp returns zero on a match. Clear a mismatched key before
     * decoding so failure cannot attach the old pixels to the new folder. */
    if (!strcmp(folder, cover_folder)) return (const unsigned char *)pixels;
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
            pixels[y * COVER_SIZE + x] = cover_pixel(p, channels);
        }
    }
    /* The static thumbnail now holds every output pixel. Free the temporary
     * image before marking this folder reusable and lending out the pixels. */
    stbi_image_free(image);
    snprintf(cover_folder, sizeof(cover_folder), "%s", folder);
    return (const unsigned char *)pixels;
}
```

</details>

### [`cover_pixel`](../src/audio/track_info.c#L46)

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

### [`track_info_get`](../src/audio/track_info.c#L246)

The pointer refers to static storage. The caller borrows the current
record and should read it again after each selection. Copying the struct
would still leave the copied cover pointer referring to shared pixels.

<details>
<summary>Read the full function</summary>

```c
const TrackInfo *track_info_get(void) {
    /* Return the address of the shared record so drawing needs no copy. */
    return &info;
}
```

</details>

## Drawing the screen

### [`render_current_screen`](../src/main.c#L93)

One screen draws each frame. The main loop owns the swap, so no screen can present a half-drawn frame through this dispatch.

<details>
<summary>Read the full function</summary>

```c
static void render_current_screen(void) {
	/* Each break ends this dispatch after one renderer. Falling through
	 * would let the next screen paint over the first. */
	switch (getActiveScreen()) {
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

### [`now_playing_render`](../src/screens/now_playing.c#L169)

The screen borrows the latest metadata and reads the player state. The
header and button label reflect that state. The title is drawn twice one
pixel apart for weight. The UI shows 35 bytes per line even though the
metadata record has space for 95 plus the terminating zero.
The [status row](003-device-status.md#draw_device_status) reads the
latest cached device snapshot just below the playback controls.

<details>
<summary>Read the full function</summary>

```c
void now_playing_render(void) {
    /* Borrow one display record and read one state for this frame. The
     * record holds metadata while the worker supplies live progress. */
    const TrackInfo *track = track_info_get();
    PlaybackState state = mp3_state();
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
    snprintf(text, sizeof(text), "%d of %d", folder_queue_position(), folder_queue_count());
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
    draw_progress(track->duration, mp3_seconds());
    framebuffer_fill_rect(0, 250, 480, 22, 0xfff3f0ed);
    framebuffer_text(18, 257, "O  Files", GRAY);
    framebuffer_text(198, 257, "Square  Stop", GRAY);
    framebuffer_text(383, 257, "START  Exit", GRAY);
}
```

</details>

### [`draw_cover`](../src/screens/now_playing.c#L96)

The border and shadow sit behind the image. The source row is 168 pixels
wide, so the next row begins 336 bytes later. The framebuffer uses a
different stride of 512 pixels. Passing that destination stride as the
source stride would read beyond the thumbnail.

<details>
<summary>Read the full function</summary>

```c
static void draw_cover(const TrackInfo *track) {
    /* Paint the larger shadow first, then a narrower border behind the
     * square image. All dimensions here are screen pixels. */
    framebuffer_fill_rect(18, 47, COVER_SIZE + 4, COVER_SIZE + 4, 0xffd7d2cc);
    framebuffer_fill_rect(18, 46, COVER_SIZE + 2, COVER_SIZE + 2, 0xff908377);
    /* The thumbnail rows are tightly packed, so width, height and stride
     * all equal COVER_SIZE. A missing pointer selects a text placeholder. */
    if (track->cover) {
        framebuffer_blit_rgb565(19, 47, COVER_SIZE, COVER_SIZE, COVER_SIZE, track->cover);
    } else {
        framebuffer_fill_rect(19, 47, COVER_SIZE, COVER_SIZE, 0xffe8e4df);
        framebuffer_text(77, 127, "PSPlayer", GRAY);
    }
}
```

</details>

### [`draw_progress`](../src/screens/now_playing.c#L116)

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
