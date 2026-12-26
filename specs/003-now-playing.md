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
| Cross | Save the full filename and ask the PSP to start the audio thread. The screen can show Loading while that thread opens the song. | Main thread |
| First output | Tell main the PSP has accepted the first piece of sound. Main can now show Playing. | Audio thread |
| One second passes | Draw the new time if the current screen shows a clock. Home can keep its old picture. | Main thread |
| End | Try to advance once per update while Finished. The demo has no next item, so Cross replays the selection. | Main loop and queue |

A file that opens can still fail to decode. The UI distinguishes **Ready**
from **Playing** because these are separate steps. See the
[control table](../README.md#try-it-in-ppsspp) and
[test recording](../tests/fixtures/README.md).

## Startup and input

Expand each function to read the implementation. The name above each
excerpt links to the same function in the source file.

### [`main`](../src/main.c#L169)

Read the while loop as one turn of the player. Check the buttons, find out
what the audio and file threads finished, then decide whether the picture
needs to change. The PSP can play many blocks of sound while the same
picture stays on the LCD.

Order matters. Suppose the listener presses Stop just as a song ends. We
handle Stop first. That way a late message about the song ending cannot
start the next song against the listener's wishes.

<details>
<summary>Read the full function</summary>

Before the first frame, main sets up [button sampling](functions/startup.md#button-sampling).
It [reads settings](functions/settings.md#initsettingsstate) once so the
[theme loader](functions/theme.md#initthemestate) knows which folder to open.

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

```c
int main(void) {
	/* is_running starts at 1. START changes it to 0. The PSP can also ask us
	 * to quit through a separate function, called a callback. */
	int is_running = 1;

	/* Listen for system exit requests even while startup is in progress. */
	psp_setup_callbacks();
	/* Zero uses the PSP's usual controller timing. Screens receive
	 * actions derived from buttons and the D-pad. Digital mode leaves out
	 * the stick coordinates that no control uses. */
	sceCtrlSetSamplingCycle(0);
	sceCtrlSetSamplingMode(PSP_CTRL_MODE_DIGITAL);

	/* Prepare the screen, choose a theme name, then load its pictures.
	 * A missing settings file still leaves us with the default name. */
	framebuffer_init();
	initSettingsState();
	initThemeState();

	/* If the background file thread starts, give it one job before choosing
	 * a screen. Look for the optional demo. Keep preparing at 1 until that
	 * thread has an answer. */
	int preparing = file_worker_start();
	/* A missing worker cannot send a reply. Skip the request in that case
	 * so the loop can reach Home. */
	if (preparing) file_worker_track("demo/track.mp3");
	/* Start at 1 so the first screen appears even if nobody touches a
	 * button. Later a new press and a change of song time can both set this
	 * to 1 in the same turn. We still draw only once. */
	int redraw = 1;
	/* Each trip handles one controller reading and any replies that have
	 * arrived. The loop continues only while we want to run AND the PSP has
	 * not requested exit. The ! turns an exit request into a false
	 * condition. */
	while (is_running && !psp_exit_requested()) {
		/* During startup use the first file reply to choose Home or Now
		 * Playing. file_worker_poll() checks once and returns immediately, so a
		 * slow file cannot stop us reading START. */
		if (preparing) {
			const FileResult *demo = file_worker_poll();
			/* NULL means that the worker has no answer yet. Leave
			 * preparing set so the next frame tries again. */
			if (demo) {
				/* demo is an address. The expression demo->opened reads the
				 * opened field at that address. A reply saying the song was
				 * missing is still an answer. Keep Home in that case, then
				 * clear preparing for either outcome. */
				if (demo->opened) {
					folder_queue_prepare_demo(&demo->track);
					app_state.active_screen = AUDIO_PLAYER;
				}
				preparing = 0;
			}
		}
		/* The & here means "address of". The button handler can set our redraw
		 * variable directly. Its separate return value tells us whether START
		 * was pressed. */
		is_running = update_current_screen(&redraw, preparing);
		/* START also works while we check for the demo. Break goes to
		 * the cleanup calls after the loop, skipping the rest of this turn. */
		if (!is_running) break;
		/* While the first file is still being checked, wait for the next
		 * display refresh. continue goes straight back to the while condition.
		 * We can check START again without trying to draw a screen too early. */
		if (preparing) {
			/* Keep START responsive while waiting for startup file I/O. */
			sceDisplayWaitVblankStart();
			continue;
		}
		/* Apply audio events after input. An explicit Stop or Skip wins
		 * over completion of the old song in the same frame. */
		mp3_update();
		PlaybackState status = mp3_state();
		/* First check whether the song finished by itself. Only then does &&
		 * call folder_queue_skip(1). If another song exists, read its new state
		 * immediately so its title never appears beside Finished. */
		if (status == PLAYBACK_FINISHED && folder_queue_skip(1)) {
			status = mp3_state();
			redraw = 1;
		}

		/* Apply file results after selection changes. A newer request
		 * invalidates old work before it can reach the visible state. */
		const FileResult *files = file_worker_poll();
		/* files is NULL when there is no reply. C checks the left side of &&
		 * first, so it only looks inside a real reply. A folder address means
		 * the worker has finished listing a directory. */
		if (files && files->folder) {
			file_browser_accept(files->folder);
			/* Remember the listing while away from Files, but redraw it
			 * only when its rows are visible. */
			if (app_state.active_screen == FILE_BROWSER) redraw = 1;
		} else if (files) {
			/* The remaining kind of reply describes a song. Assignment copies the
			 * letters of the title and artist into app_state. For the picture it
			 * copies just an address. The actual picture stays in the file
			 * thread's memory. Save the reply now because the next poll can reuse
			 * it. */
			app_state.track = files->track;
			/* A title arriving in the background should not wake a screen
			 * that never displays it. */
			if (app_state.active_screen == AUDIO_PLAYER) redraw = 1;
		}

		/* Zero keeps invisible timer ticks from triggering a redraw. */
		unsigned int elapsed = 0;
		/* Home never displays a timer. Files hides it while idle or in
		 * error. Now Playing also shows progress when paused or finished. */
		if (app_state.active_screen == AUDIO_PLAYER ||
		    (app_state.active_screen == FILE_BROWSER &&
		     status != PLAYBACK_IDLE && status != PLAYBACK_ERROR)) {
			elapsed = mp3_seconds();
		}
		/* Use one reading for the whole screen. If the sound thread counts
		 * another second while we draw, we will notice on the next trip. This
		 * keeps the clock and the progress bar in agreement. */
		if (status != app_state.playback || elapsed != app_state.elapsed) {
			app_state.playback = status;
			app_state.elapsed = elapsed;
			redraw = 1;
		}
		/* Two things must be true before drawing. Something changed, and the
		 * current screen has enough information to draw safely. Files has to
		 * wait for complete rows or an error message. Leave redraw set while it
		 * waits. */
		if (redraw && (app_state.active_screen != FILE_BROWSER || file_browser_ready())) {
			/* Draw into the image the LCD is not showing. Swap the two images only
			 * once the new one is complete. Clear redraw so an unchanged screen
			 * takes no drawing work next time. */
			framebuffer_begin_frame();
			render_current_screen();
			framebuffer_swap_buffers();
			redraw = 0;
		} else {
			/* Let the PSP sleep until the LCD starts its next refresh. Otherwise
			 * we would keep asking the same questions as fast as the processor
			 * could run. */
			sceDisplayWaitVblankStart();
		}
	}

	/* We have left the loop, so there are no more button presses to handle.
	 * Give each background thread a short time to stop using its files and
	 * memory before exiting. */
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

### [`folder_queue_prepare_demo`](../src/audio/folder_queue.c#L62)

The worker already opened demo/track.mp3 and read its details. Fill row zero
with that name, then set the listener's position to 1 of 1. Nothing calls
the audio thread yet. That is why Ready is silent until Cross.

<details>
<summary>Read the full function</summary>

```c
void folder_queue_prepare_demo(const TrackInfo *info) {
    /* This is the first list we create. C set the unused fields of these
     * long-lived arrays to zero before main() ran. In particular there
     * are no directory rows before this one song. */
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

### [`update_current_screen`](../src/main.c#L58)

Cross opens Files on Home and selects a song in Files. If we acted on every
reading of a held button, one long press could do both. We remember which
buttons were already down and pass along only the ones that just went down.

There are two answers to give main(). The return value says whether to keep
running. Writing 1 through the redraw pointer says that something visible
changed. A press can change the screen and still let the program keep
running.

<details>
<summary>Read the full function</summary>

The [input reader](functions/controls.md#controls_read) remembers the last
good reading across screen changes and picks the actions for this turn.
The return after dispatching Now Playing input prevents one Square
press from invoking both Stop in the player and Pause in the browser.
The function returns whether the application should continue. Its pointer
parameter lets the caller keep a pending redraw while input adds another
reason to draw. Ignored input leaves that flag untouched.
The [device poll](003-device-status.md#now_playing_poll) receives the
current position of HOLD so the label stays visible until release.

```c
static int update_current_screen(int *redraw, int preparing) {
	/* Keep the actions and HOLD position only for this turn. */
	InputSample input;
	/* On failure neither field is ready. Try again on the next turn. */
	if (!controls_read(&input)) return 1;

	/* A single number can contain several actions, one per bit. */
	unsigned int actions = input.actions;
	/* Allow exit even before the first screen is ready. */
	if (actions & ACTION_EXIT) return 0;
	/* We still read the controller above so holding Cross through startup
	 * cannot accidentally start the demo when it appears. */
	if (preparing) return 1;

	/* Now Playing owns the device indicators as well as its commands. */
	if (app_state.active_screen == AUDIO_PLAYER) {
		/* HOLD and the headphone jack can change on a turn with no action.
		 * Set the flag through main's pointer so its next draw includes them. */
		if (now_playing_poll(input.hold)) *redraw = 1;
		/* A change in volume must never swallow a simultaneous command.
		 * Skip the handler only when there is nothing to do. */
		if (actions && now_playing_update(actions)) *redraw = 1;
		/* Finish here so a Play action cannot also pause in the browser. */
		return 1;
	}

	/* Home and Files have no device indicators. With no action there is
	 * nothing left to check here. Main still checks for playback changes. */
	if (!actions) return 1;
	/* A shoulder request reaches us only when a song is selected. End
	 * this turn before the newly opened player can interpret the request. */
	if (actions & ACTION_SHOW_PLAYER) {
		app_state.active_screen = AUDIO_PLAYER;
		*redraw = 1;
		return 1;
	}

	/* Outside Now Playing, Pause affects an existing song only. It can
	 * arrive together with another command, such as moving down a row. */
	if (actions & ACTION_PLAY_PAUSE) mp3_toggle_pause();
	/* The input reader gives us at most one of Stop, Previous and Next.
	 * Main will see Stop in the playback state it reads later this turn. */
	if (actions & ACTION_STOP) mp3_stop();
	else if (actions & (ACTION_PREVIOUS | ACTION_NEXT)) {
		/* The queue uses -1 for the song before this one and +1 for the
		 * song after it. */
		int direction = (actions & ACTION_PREVIOUS) ? -1 : 1;
		/* A rejected skip at either end leaves the picture unchanged. */
		if (folder_queue_skip(direction)) *redraw = 1;
	}

	/* Files alone owns the highlight. Let it apply movement before Confirm. */
	if (app_state.active_screen == FILE_BROWSER) {
		/* Only a visible change, such as a different row, needs a frame. */
		if (file_browser_screen_update(actions)) *redraw = 1;
	} else if (actions & ACTION_CONFIRM) {
		/* Confirm on Home opens the list. File selection waits for a new
		 * action after the browser has received its rows. */
		file_browser_open();
		app_state.active_screen = FILE_BROWSER;
		*redraw = 1;
	}
	/* Navigation and playback both leave the app running. */
	return 1;
}
```

</details>

### [`now_playing_update`](../src/screens/now_playing.c#L94)

Cross means Pause while playing, Resume while paused and Play or Replay when
stopped or finished. A second Cross while the file is still opening should
not start the whole job again. Square stops. Left and Right choose
neighbors. Circle or a shoulder button takes you to Files.

If Square and Cross arrive together, the [input reader](functions/controls.md#controls_read)
sends only Stop. The screen never receives a second request to start over.

<details>
<summary>Read the full function</summary>

The Play/Pause action resumes an existing paused worker,
starts a prepared song or retries after an error. During Loading it does
nothing. Returning to Files calls the [browser](002-folder-playback.md)
without rebuilding a populated list. The handler reports navigation and
successful skips. A blocked skip returns zero. Main observes pause, replay
and stop through the playback sample taken after input.

```c
int now_playing_update(InputAction action) {
    /* Back returns to browsing without stopping the song. Other actions
     * stay on this screen and operate on the current selection. */
    if (action == ACTION_BACK) {
        /* Restore the browser's previous rows or load the initial list when
         * the app started directly in the demo. */
        file_browser_resume();
        app_state.active_screen = FILE_BROWSER;
        /* The browser replaces the whole screen, even with no rows. */
        return 1;
    } else if (action == ACTION_STOP) {
        /* Square stops the current attempt but leaves the folder selection
         * available for replay. */
        mp3_stop();
    } else if (action == ACTION_PLAY_PAUSE) {
        /* Cross has different meanings depending on whether a worker already
         * owns the selected song. */
        PlaybackState state = mp3_state();
        /* Playing and Paused share one toggle that preserves position. */
        if (state == PLAYBACK_PLAYING || state == PLAYBACK_PAUSED) mp3_toggle_pause();
        /* Loading already has a pending request. Ignore Cross until it
         * completes. All remaining states can replay the saved selection. */
        else if (state != PLAYBACK_LOADING) folder_queue_play();
    } else if (action == ACTION_PREVIOUS) {
        /* Left asks for the preceding track. The queue returns zero at the
         * beginning so the screen stays put.
         * A signed step of -1 or +1 lets the queue enforce both boundaries. */
        return folder_queue_skip(-1);
    } else if (action == ACTION_NEXT) {
        /* Right uses the same boundary rule at the far end of the folder.
         * A rejected skip at the end leaves the display unchanged. */
        return folder_queue_skip(1);
    }
    /* A command like Pause does not need to repaint here. Main compares
     * the old and new playback states after handling input, so the same
     * change will still get a frame. */
    return 0;
}
```

</details>

### [`folder_queue_play`](../src/audio/folder_queue.c#L116)

Stop leaves the position unchanged, so Cross can use the same name again.
Pass zero to play_track() to keep the current title and cover. Position zero
is different. It means there is no song to replay.

<details>
<summary>Read the full function</summary>

The queue retains the directory, names and position across Stop.
[play_track](002-folder-playback.md#play_track) rebuilds the path and calls
[mp3_play](playback-review.md#mp3_play), which resolves app-relative paths
before starting a worker. When replacing a song, the UI keeps the most
recent path until the retiring worker releases the decoder. Pause retains
the current decoder.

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

### [`track_info_defaults`](../src/audio/track_info.c#L163)

Erase the previous song's details first. Otherwise a song without an artist
could appear to be by the previous singer. Looking for the last slash gives
us both a short title and a folder name without reading the Memory Stick.

<details>
<summary>Read the full function</summary>

```c
void track_info_defaults(TrackInfo *info, const char *folder, const char *path) {
    /* Install fallback strings before opening the file. A failed read
     * must never leave the old song's artist, duration or cover visible. */
    memset(info, 0, sizeof(*info));
    /* strrchr finds the last slash. For Piano/01.mp3, name points at the
     * slash and name + 1 points at the digit 0 at the start of 01.mp3. If
     * there is no slash, the question mark selects the original path
     * instead. */
    const char *name = strrchr(path, '/');
    snprintf(info->title, sizeof(info->title), "%s", name ? name + 1 : path);
    const char *album = strrchr(folder, '/');
    snprintf(info->album, sizeof(info->album), "%s", album ? album + 1 : folder);
}
```

</details>

### [`track_info_load`](../src/audio/track_info.c#L193)

A playable MP3 can have no tag, no picture or both. Begin with the same
labels the screen can already show. Read any useful text, close this copy of
the song and then look for artwork. Only failure to open the MP3 makes the
function return zero.

<details>
<summary>Read the full function</summary>

```c
int track_info_load(TrackInfo *info, const char *folder, const char *path,
                    const atomic_uint *cancelled) {
    track_info_defaults(info, folder, path);
    /* Open a separate read stream so seeking here cannot disturb audio.
     * Failure leaves the defaults in place and skips the cover lookup. */
    FILE *file = fopen(path, "rb");
    /* A NULL handle cannot be read or closed. Return zero to the startup
     * probe with the path-based defaults intact. */
    if (!file) return 0;
    read_tags(info, file);
    fclose(file);
    /* A new selection can arrive during tag parsing. Pass the same
     * cancellation word into the decoder so it can also stop between
     * rows. Main discards the entire result when that flag is set. */
    info->cover = cover_load(folder, cancelled);
    /* Opening the track is enough for success even when artwork is missing. */
    return 1;
}
```

</details>

### [`read_tags`](../src/audio/track_info.c#L67)

An ID3 tag is a group of small records called frames. Here a frame means a
named piece of information, such as the title. Each starts with a ten-byte
header that tells us its name and how much data follows.

Imagine reading a title with five bytes of data. If its header starts at
byte 10, the data begins at 20 and the next header begins at 25. Follow pos
through the loop to see those two moves. We move past a frame even if we
cannot display its contents, so the following artist or album can still be
read.

<details>
<summary>Read the full function</summary>

The scratch buffer is static and holds the first 4,096 bytes of the file,
including the ten-byte header. The parser handles plain ID3v2.3 and v2.4
text frames. It stops at a partial frame, skips unsupported encodings and
substitutes a question mark for each byte outside printable ASCII. A large
picture before a title can therefore leave the filename visible.

```c
static void read_tags(TrackInfo *info, FILE *file) {
    /* Keep just the first 4,096 bytes in reusable memory. A field that
     * starts farther into a large tag will be missing here. The audio
     * decoder can still skip the entire tag to reach the music. */
    static unsigned char tag[4096];
    /* Only the bytes returned by fread belong to this track. Require a full
     * header, ID3 signature and supported major version before indexing it. */
    size_t bytes = fread(tag, 1, sizeof(tag), file);
    /* Test the length first. A short read must never reach the version byte
     * at tag[3]. Only ID3v2.3 and v2.4 use the frame layouts below. */
    if (bytes < 10 || memcmp(tag, "ID3", 3) || (tag[3] != 3 && tag[3] != 4)) return;
    /* The mask 0xc0 picks out the two top bits of the tag's flags. Either
     * flag changes the way we would have to read the tag. Keep the
     * filename as the title instead of guessing where a field begins. */
    if (tag[5] & 0xc0) return;
    /* end is the first byte outside the tag. Clamp it to the bytes actually
     * read so a large tag cannot expose stale scratch data. */
    size_t end = 10 + read_size(tag + 6, 7);
    /* Clamp to this read. Bytes beyond it can still hold the previous
     * track's tag because the scratch array is static. */
    if (end > bytes) end = bytes;
    /* pos starts after the ten-byte tag header. There is no increment in
     * the for statement because each frame has a different byte length.
     * Stop when another complete frame header cannot fit. */
    for (size_t pos = 10; pos + 10 <= end;) {
        /* frame points at this field's four-letter name. The next four
         * bytes hold the length. Version 4 gives us seven useful bits per
         * byte and version 3 gives us eight. Move pos past all ten header
         * bytes. */
        const unsigned char *frame = tag + pos;
        unsigned int size = read_size(frame + 4, tag[3] == 4 ? 7 : 8);
        pos += 10;
        /* A size of zero can mark unused space. A size larger than the
         * bytes remaining means we do not have the complete field. Stop
         * here in either case to avoid reading outside the array. */
        if (!size || size > end - pos) break;
        /* Keep data pointing at the field while moving pos on to the next
         * header. A continue below jumps straight back to the loop test.
         * Without this move we could read the same unsupported field
         * forever. */
        const unsigned char *data = tag + pos;
        pos += size;
        /* We need at least an encoding byte and one character. Skip
         * special frame formats and text in unsupported encodings. The
         * size test comes before data[0] so C never reads a missing byte.
         * Values 0 and 3 indicate Latin-1 and UTF-8. */
        if (frame[9] || size < 2 || (data[0] != 0 && data[0] != 3)) continue;
        /* text is temporary space for this one field. n counts how many
         * bytes have already been placed in it. Keep one place for the
         * zero that ends a C string. */
        char text[96];
        unsigned int n = 0;
        /* n counts accepted characters. The source starts one byte later
         * because data[0] describes the encoding. Stop at the terminator
         * or either limit. */
        while (n + 1 < size && n + 1 < sizeof(text) && data[n + 1]) {
            /* Keep bytes 32 through 126, the printable ASCII range. Show
             * a question mark for any other byte. A single accented
             * letter stored in several bytes may therefore show up as
             * several question marks. The ++ moves to the next output
             * position after writing this one. */
            unsigned char ch = data[n + 1];
            text[n++] = ch >= 32 && ch < 127 ? ch : '?';
        }
        /* Reserve the last byte for a terminator. Each destination in
         * TrackInfo has the same 96-byte capacity as this scratch string. */
        text[n] = 0;
        /* Empty fields preserve defaults. Compare exactly four bytes
         * because these frame IDs have no C string terminator. */
        if (!n) continue;
        /* TIT2 means song title. memcmp returns zero when the four bytes
         * match, so ! turns a match into true. We use four bytes exactly
         * because no zero separates the name from its length. */
        if (!memcmp(frame, "TIT2", 4)) strcpy(info->title, text);
        /* TPE1 names the performing artist. */
        else if (!memcmp(frame, "TPE1", 4)) strcpy(info->artist, text);
        /* TALB supplies an album label in place of the folder name. */
        else if (!memcmp(frame, "TALB", 4)) strcpy(info->album, text);
        /* TLEN stores milliseconds as decimal text. The demo's 94200
         * becomes 94 whole seconds, displayed as 01:34. */
        else if (!memcmp(frame, "TLEN", 4)) info->duration = strtoul(text, NULL, 10) / 1000;
    }
}
```

</details>

### [`read_size`](../src/audio/track_info.c#L32)

Some tag versions use seven bits of each byte for a number and others use
all eight. Take the four bytes 0, 0, 1, 0. With seven bits per step they
mean 128. With eight bits they mean 256. Choosing the wrong rule would land
us in the middle of the next piece of text.

<details>
<summary>Read the full function</summary>

```c
static unsigned int read_size(const unsigned char *bytes, int bits) {
    /* Start at zero. We know the length occupies exactly four bytes, so i
     * takes the values 0 through 3. Each turn makes space for one more
     * group of bits on the right of the answer. */
    unsigned int value = 0;
    for (int i = 0; i < 4; ++i) {
        /* This validation applies only to seven-bit groups. An eight-bit
         * frame length can legitimately contain 0x80. */
        if (bits == 7 && bytes[i] > 127) return 0;
        /* The shift multiplies value by 128 or 256. The vertical bar puts
         * the new byte into the space the shift just cleared. */
        value = (value << bits) | bytes[i];
    }
    /* The complete value is a byte count. The frame reader treats zero as
     * the end of usable data. */
    return value;
}
```

</details>

The worker passes the same cancellation flag from the request through
the [row decoders](006-artwork.md#cover_load). Follow that walkthrough for
the complete JPEG and PNG functions, a worked crop and the texture lifetime.

## Drawing the screen

### [`render_current_screen`](../src/main.c#L132)

Suppose Cross just changed active_screen from HOME to FILE_BROWSER. The
switch now calls only the file browser. Its drawing goes into a second image
in memory while the LCD keeps showing Home. Main shows the new image after
the whole screen is ready.

<details>
<summary>Read the full function</summary>

```c
static void render_current_screen(void) {
	/* C starts at the matching case and keeps running down the page until
	 * break. Without the break after HOME we would also draw Files on top of
	 * it. The default gives us a usable screen even if the saved number is
	 * wrong. */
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

### [`now_playing_render`](../src/screens/now_playing.c#L256)

Follow the calls from top to bottom as if looking at the screen. The heading
says what is happening now. The button label says what Cross will do next.
For example, when the heading says Playing the button should say Pause.

The main loop has already gathered the information for this frame. All the
drawing calls use those same values so a song change cannot put the new
title next to the old artist.

<details>
<summary>Read the full function</summary>

The screen borrows `app_state.track` and reads main's playback sample.
Its clock and bar use `app_state.elapsed` even if another block of audio
finishes while the GE is drawing. The
header and button label reflect that state. The title is drawn twice one
pixel apart for weight. The UI shows 35 bytes per line even though the
metadata record has space for 95 plus the terminating zero.
The [status row](003-device-status.md#draw_device_status) reads the
latest cached device snapshot just below the playback controls.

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
    /* The graphics chip draws one thin rectangle per turn. Start at row 0
     * and finish at 29. Each row lowers c by two, so the top is lighter
     * than the bottom. Small differences in red, green and blue give the
     * strip a cool tint. */
    for (int y = 0; y < 30; ++y) {
        unsigned int c = 251 - 2 * y;
        framebuffer_fill_rect(0, y, 480, 1, framebuffer_rgb(c, c + 1, c + 4));
    }
    framebuffer_fill_rect(0, 30, 480, 1, 0xff9c938b);
    framebuffer_text(15, 11, states[state], BLUE);
    framebuffer_text(201, 11, "Now Playing", INK);
    /* Keep the right edge fixed as the song count grows. Each letter
     * advances seven pixels, so a six-character label starts 42 pixels to
     * the left of 465. */
    snprintf(text, sizeof(text), "%d of %d", app_state.queue.position, app_state.queue.count);
    framebuffer_text(465 - 7 * (int)strlen(text), 11, text, INK);

    draw_cover(track);
    snprintf(text, sizeof(text), "%.35s", track->title);
    /* The PSP font advances seven pixels per byte. Limit each
     * line to 35 bytes and offset a second title pass by one pixel for weight. */
    framebuffer_text(208, 72, text, INK);
    framebuffer_text(209, 72, text, INK);
    /* A zero in the first byte means an empty artist. Use a display-only fallback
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
    /* Pick the words that describe the next press. The first matching
     * question mark wins. Loading also shows Play, but the button handler
     * ignores that press until opening finishes. */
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

### [`draw_cover`](../src/screens/now_playing.c#L148)

The photo starts at LCD position (19, 47). The shadow and border extend past
that square. Drawing them first lets us put the photograph on top. While a
cover is loading or if the folder has none, fill exactly the same space so
the rest of the layout stays still.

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
        /* Pending, missing and unusable artwork all use this same fallback. No
         * file lookup runs during rendering. */
        framebuffer_fill_rect(COVER_X, COVER_Y, COVER_SIZE, COVER_SIZE, 0xffe8e4df);
        framebuffer_text(77, 127, "PSPlayer", GRAY);
    }
}
```

</details>

### [`draw_progress`](../src/screens/now_playing.c#L176)

The audio thread knows how many seconds it has sent to the PSP. The total
length is a separate piece of text inside some MP3s. We can always show
elapsed time. We can only calculate a fraction when the total is known. That
is why you can see a moving clock beside an empty bar.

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
    /* A missing duration means unknown length. Show dashes so the user can
     * distinguish it from a zero-second recording. */
    else strcpy(text, "--:--");
    framebuffer_text(423, 231, text, GRAY);
    /* The one-pixel border at each end leaves 348 pixels to fill. At 47
     * of 94 seconds we fill 174. Read the outer question mark first.
     * Unknown length gives zero. Otherwise the inner question mark caps
     * the bar at 348 if the song outlasts its tag. Multiply before
     * dividing so integer division does not turn 47/94 into zero. */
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
