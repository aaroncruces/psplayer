# 003 · Now Playing and the one-song demo

**Start here.** The demo opens with one track selected and the speakers
silent. Pressing Cross starts the audio worker. The screen then shows progress
without reopening the song or cover on each frame.

This records the existing prototype. The [first release](first-release.md)
also calls for features that are still pending, including saved playback
position, embedded artwork and a persistent cover cache.

## Two requests for one song

Press Right on song 2 of a folder. You can see the number change to 3
before the title changes. Sound and labels take different paths.

```mermaid
flowchart TB
    choice["Right • choose song 3"] --> queue["Queue builds the filename"]
    queue --> audio["Audio thread • native MP3 decoder"]
    queue --> reader["File thread • read tags and find folder art"]
    audio --> output["Stereo samples to the PSP"]
    audio -->|"state and elapsed seconds"| main["Main updates app_state"]
    reader -->|"latest completed reply"| main
    main --> browse["Browse • queue filename and clock"]
    main --> player["Now Playing • title, artist, album and cover"]
```

[play_track](002-folder-playback.md#play_track) keeps the previous
labels together until [file_worker_poll](005-file-worker.md#file_worker_poll)
returns the new record. Clearing it on every skip caused a one-frame
flash of the filename, “Unknown artist” and the placeholder. On a
folder change, the old cover must be released before the file thread
can write new colors. A rejected file request falls back to the new
filename immediately because there will be no reply.

See the [Now Playing layout](#now_playing_render),
[Browse row positions](002-folder-playback.md#file_browser_screen_render)
and [how one frame reaches the LCD](functions/framebuffer.md#one-frame-from-pause-to-the-lcd).

## Follow one button press

| Moment | What changes | Owner |
| --- | --- | --- |
| Boot | If `demo/track.mp3` opens, prepare a one-song queue and show Now Playing. Otherwise request the music root and show Browse. | File worker reads, main selects |
| Ready | The title, artist, album, length and thumbnail can already be visible. No audio thread exists yet. | Queue and track information |
| Cross | Save the full filename and ask the PSP to start the audio thread. The screen can show Loading while that thread opens the song. | Main thread |
| First output | Tell main the PSP has accepted the first piece of sound. Main can now show Playing. | Audio thread |
| One second passes | Draw the new time if the current screen shows a clock. | Main thread |
| End | Try to advance once per update while Finished. The demo has no next item, so Cross replays the selection. | Main loop and queue |

A file that opens can still fail to decode. The UI distinguishes **Ready**
from **Playing** because these are separate steps. See the
[control table](../README.md#try-it-in-ppsspp) and
[test recording](../tests/fixtures/README.md).

## Startup and input

Expand each function to read the implementation. The name above each
excerpt links to the same function in the source file.

### [`main`](../src/main.c#L146)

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
It [reads settings](functions/settings.md#initsettingsstate) once.
The player no longer opens legacy background files.

Main starts the [file worker](005-file-worker.md) and requests the demo.
SELECT can end startup while the probe runs. Once the first screen is known,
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
status and displayed second used by the screens. Browse hides the clock
while idle or in error.
[Begin a list](functions/framebuffer.md#framebuffer_begin_frame) only
when a frame is due. After drawing, [present it](functions/framebuffer.md#framebuffer_swap_buffers)
before allowing another track to replace the cover pixels.

```c
int main(void) {
	/* is_running starts at 1. SELECT changes it to 0. The PSP can also ask us
	 * to quit through a separate function, called a callback. */
	int is_running = 1;

	/* Listen for system exit requests even while startup is in progress. */
	psp_setup_callbacks();
	/* Zero uses the PSP's usual controller timing. Screens receive
	 * actions derived from buttons and the D-pad. Digital mode leaves out
	 * the stick coordinates that no control uses. */
	sceCtrlSetSamplingCycle(0);
	sceCtrlSetSamplingMode(PSP_CTRL_MODE_DIGITAL);

	/* Both screens share the same resources. Initialization prepares
	 * the font and loads Classic once before either screen draws.
	 *
	 *    Main RAM                         VRAM
	 *    32 KiB font                      A and B, 272 KiB each
	 *    32 KiB command list              including both icon sheets
	 *    32 KiB icon copy ── upload ────→ 16 KiB keys + 16 KiB symbols
	 *          ↓
	 *    free the temporary copy before opening the demo or Browse
	 *
	 * Missing icons leave short key labels. The player still opens. */
	framebuffer_init();
	initSettingsState();

	/* If the background file thread starts, give it one job before choosing
	 * a screen. Look for the optional demo. Keep preparing at 1 until that
	 * thread has an answer. */
	int preparing = file_worker_start();
	/* Only a queued probe can give us a reply. Skip the wait if the
	 * worker could not start or could not save the path. */
	if (preparing) preparing = file_worker_track("demo/track.mp3");
	/* Browse reports a failed scan if the reader itself is unavailable. */
	if (!preparing) {
		file_browser_open();
	}
	/* Start at 1 so the first screen appears even if nobody touches a
	 * button. Later a new press and a change of song time can both set this
	 * to 1 in the same turn. We still draw only once. */
	int redraw = 1;
	/* Each trip handles one controller reading and any replies that have
	 * arrived. The loop continues only while we want to run AND the PSP has
	 * not requested exit. The ! turns an exit request into a false
	 * condition. */
	while (is_running && !psp_exit_requested()) {
		/* During startup use the first file reply to choose Browse or Now
		 * Playing. file_worker_poll() checks once and returns immediately, so a
		 * slow file cannot stop us reading SELECT. */
		if (preparing) {
			const FileResult *demo = file_worker_poll();
			/* NULL means that the worker has no answer yet. Leave
			 * preparing set so the next frame tries again. */
			if (demo) {
				/* A demo starts paused on Ready. Copy its details now,
				 * before the next worker reply reuses this storage. */
				if (demo->opened) {
					folder_queue_prepare_demo(&demo->track);
					app_state.active_screen = AUDIO_PLAYER;
				} else {
					/* Normal launch. Ask for the music root immediately.
					 * The drawing check below waits for rows or an error
					 * so no intermediate screen or extra press is needed. */
					file_browser_open();
				}
				preparing = 0;
			}
		}
		/* The & here means "address of". The button handler can set our redraw
		 * variable directly. Its separate return value tells us whether SELECT
		 * was pressed. */
		is_running = update_current_screen(&redraw, preparing);
		/* SELECT also works while we check for the demo. Break goes to
		 * the cleanup calls after the loop, skipping the rest of this turn. */
		if (!is_running) break;
		/* While the first file is still being checked, wait for the next
		 * display refresh. continue goes straight back to the while condition.
		 * We can check SELECT again without trying to draw a screen too early. */
		if (preparing) {
			/* Keep SELECT responsive while waiting for startup file I/O. */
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
			/* A song reply replaces all the labels in one assignment. On a
			 * skip within an album, this is the first time the new labels
			 * become visible. The next poll can reuse the reply.
			 *
			 *    FileResult.track             app_state.track
			 *    title, artist, album ─copy─→ title, artist, album
			 *    duration             ─copy─→ duration
			 *    cover address        ─copy─→ cover address
			 *          └──────────→ one RGB565 page ←─────┘
			 *
			 * The file worker owns the pixels. A missing cover copies
			 * a NULL address, which asks Now Playing for a placeholder. */
			app_state.track = files->track;
			/* A title arriving in the background should not wake a screen
			 * that never displays it. */
			if (app_state.active_screen == AUDIO_PLAYER) redraw = 1;
		}

		/* Zero keeps invisible timer ticks from triggering a redraw. */
		unsigned int elapsed = 0;
		/* Browse hides the clock while idle or in error. Now Playing
		 * also shows progress when paused or finished. */
		if (app_state.active_screen == AUDIO_PLAYER ||
		    (status != PLAYBACK_IDLE && status != PLAYBACK_ERROR)) {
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
			/* Follow a press of Pause through these three calls.
			 *
			 *   begin     CPU starts a list in RAM
			 *   render    CPU adds rectangles and text → GE draws Paused
			 *   swap      wait for GE → queue switch → wait for VBlank
			 *                                                  ↓
			 *                                      LCD now shows Paused
			 *
			 * The CPU never copies a whole canvas to VRAM. The GE draws
			 * there directly. Clear redraw so a quiet turn can sleep. */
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
	/* Finish the last drawing commands before returning to the system. */
	framebuffer_shutdown();
	sceKernelExitGame();
	/* Normal completion if the system exit call returns to us. */
	return 0;
}
```

</details>

### [`folder_queue_prepare_demo`](../src/audio/folder_queue.c#L72)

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

### [`update_current_screen`](../src/main.c#L56)

Cross opens an album or selects a song inside it. If we acted on every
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

	/* Browse has no device indicators. With no action there is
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

	/* Now Playing returned above. Only a visible change in Browse, such
	 * as moving to another row, needs a frame here. */
	if (file_browser_screen_update(actions)) *redraw = 1;
	/* Navigation and playback both leave the app running. */
	return 1;
}
```

</details>

### [`now_playing_update`](../src/screens/now_playing.c#L96)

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

### [`folder_queue_play`](../src/audio/folder_queue.c#L148)

Stop leaves the position unchanged, so Cross can use the same name again.
Pass `REPLAY_TRACK` to keep the current title and cover. Position zero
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
    play_track(REPLAY_TRACK);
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
| TPE1, then TPE2 | Performing artist, then album artist | Unknown artist |
| TALB | Album | Folder name |
| TLEN | Whole seconds converted from milliseconds | Empty progress bar and `--:--` |
| `cover.jpg`, `cover.jpeg`, then `cover.png` | Square RGB565 thumbnail | PSPlayer placeholder |

### [`track_info_defaults`](../src/audio/track_info.c#L203)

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

### [`track_info_load`](../src/audio/track_info.c#L233)

A playable MP3 can have no tag, no picture or both. The worker starts
its own record with the filename and folder. A skip leaves the visible
record untouched during this read. Close the MP3 before looking for
artwork. Only failure to open the MP3 makes the function return zero.
Even then, main can use the filename from this reply.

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
    read_tags(info, file, cancelled);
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

### [`decode_label`](../src/audio/track_info.c#L65)

Take the nine bytes `01 FF FE 45 00 76 00 65 00`. The first three
tell us to read the low byte of each UTF-16 pair first. The remaining
pairs give 69, 118 and 101 in decimal. The letters are E, v and e.
A single zero inside each pair belongs to the letter. A pair of zeros
ends the label. A missing order mark leaves the fallback untouched.

The label is for the current screen font. Characters outside printable
ASCII still appear as question marks. This does not change the source tag.

<details>
<summary>Read the full function</summary>

```c
static void decode_label(char *text, size_t capacity, const unsigned char *data, size_t size) {
    /* Start empty so a broken field cannot erase the filename or folder
     * fallback. IDs 0 and 3 mean Latin-1 and UTF-8, 1 and 2 mean UTF-16. */
    text[0] = 0;
    unsigned int encoding = data[0];
    /* A new encoding needs its own rules. Never guess at the byte order. */
    if (encoding > 3) return;

    size_t pos = 1;
    int little = 0;
    /* Encoding 1 stores a two-byte order mark. Encoding 2 always puts
     * the high byte first and starts the letters right after the ID. */
    if (encoding == 1) {
        /* Without both bytes the mark cannot tell us how to read a pair. */
        if (size < 3) return;
        little = data[1] == 0xff && data[2] == 0xfe;
        /* FE FF is the only other valid order mark. */
        if (!little && !(data[1] == 0xfe && data[2] == 0xff)) return;
        pos += 2;
    }

    /* Encodings 1 and 2 use two bytes at a time. Start with zero letters. */
    size_t step = encoding == 1 || encoding == 2 ? 2 : 1;
    size_t n = 0;
    /* Move pos forward by step even when skipping part of a character.
     * Stop before an incomplete pair or when only the terminator fits. */
    for (; pos + step <= size && n + 1 < capacity; pos += step) {
        unsigned int ch = data[pos];
        /* Multiply the high byte by 256 to move it above the low byte.
         * Combining them by hand also works at odd addresses on the PSP. */
        if (step == 2) {
            ch = little ? ch | (data[pos + 1] << 8) : (ch << 8) | data[pos + 1];
            /* A second UTF-16 surrogate belongs to the same symbol as
             * the first. One question mark is enough for the pair. */
            if (ch >= 0xdc00 && ch <= 0xdfff) continue;
        } else if (encoding == 3 && (ch & 0xc0) == 0x80) {
            /* UTF-8 continuation bytes start with binary 10. The first
             * byte already produced a placeholder for this character. */
            continue;
        }
        /* Some tags contain multiple names. Display the first one only. */
        if (!ch) break;
        /* The current font supports printable ASCII. Keep one visible
         * placeholder for other characters until a wider font is ready. */
        text[n++] = ch >= 32 && ch <= 126 ? (char)ch : '?';
    }
    /* All paths that produce text leave room for this final zero. */
    text[n] = 0;
}
```

</details>

### [`read_tags`](../src/audio/track_info.c#L128)

An ID3 tag is a group of small records called frames. Here a frame means a
named piece of information, such as the title. Each starts with a ten-byte
header that tells us its name and how much data follows.

A picture frame with 220,467 bytes would hide every later field from the
former 4 KiB reader. The worker now reads the ten-byte frame header and
skips that many bytes in its own file. For text, it reads at most 384
bytes and [converts the label](#decode_label). It stops after 128 frames,
when the tag ends, on a short read or if the listener changes songs.
TPE2 is useful when the track has no TPE1. If a TPE1 turns up later, it
takes priority over the album artist.

Try `bash tests/check-track-tags.sh`. The [test](../tests/check-track-tags.sh)
gives a private copy of the demo a large picture frame, an incorrect album
artist and the original text in both orders of UTF-16. PPSSPP must draw
the same Ready screen as the original ID3v2.4 demo and start playback.
The cover still comes from the folder. The embedded frame is skipped.

<details>
<summary>Read the full function</summary>

```c
static void read_tags(TrackInfo *info, FILE *file, const atomic_uint *cancelled) {
    /* The tag and its frame headers are both ten bytes. Keep the version
     * and remaining byte count before reusing this space for a frame. */
    unsigned char header[10];
    /* Missing tags and unsupported versions leave the initial labels alone.
     * The two high flag bits signal altered bytes or an extended header
     * that this reader does not interpret. */
    if (fread(header, 1, sizeof(header), file) != sizeof(header) ||
        memcmp(header, "ID3", 3) || (header[3] != 3 && header[3] != 4) ||
        (header[5] & 0xc0)) return;
    int bits = header[3] == 4 ? 7 : 8;
    unsigned int left = read_size(header + 6, 7);

    /* Only inspect complete headers. Limit the number of reads even if a
     * corrupt tag claims millions of tiny frames. Each turn consumes one
     * header and its payload, or ends the scan on a short read. */
    for (int i = 0; i < 128 && left >= sizeof(header); ++i) {
        /* A new selection makes any more file work for this song useless. */
        if (atomic_load_explicit(cancelled, memory_order_relaxed)) break;
        /* Stop on a read failure or the zero padding after the last frame. */
        if (fread(header, 1, sizeof(header), file) != sizeof(header) || !header[0]) break;
        left -= sizeof(header);
        unsigned int size = read_size(header + 4, bits);
        /* Check before subtracting. A malformed length must never wrap
         * the unsigned counter around or carry us past the tag. */
        if (!size || size > left) break;
        left -= size;

        /* Frame names occupy exactly four bytes with no terminating zero.
         * Skip pictures and special formats such as compressed text. */
        char text[sizeof(info->title)];
        unsigned char data[4 * sizeof(text)];
        size_t take = 0;
        /* Four bytes per character cover the longest UTF-8 spelling.
         * Read only what could contribute to a label on the LCD. */
        if (header[0] == 'T' && !header[9]) {
            take = size < sizeof(data) ? size : sizeof(data);
            /* Never display text from a partial file read. */
            if (fread(data, 1, take, file) != take) break;
        }
        /* Move beyond the unread tail, including the whole picture if we
         * took zero bytes. A failed seek leaves no reliable next header. */
        if (size > take && fseek(file, (long)(size - take), SEEK_CUR)) break;
        /* Non-text frames are now behind us. Read the next header. */
        if (!take) continue;
        decode_label(text, sizeof(text), data, take);
        /* An empty field should not erase a useful fallback. */
        if (!text[0]) continue;

        /* All three labels have the same capacity as text. A zero result
         * from memcmp means that all four frame-name bytes matched. */
        if (!memcmp(header, "TIT2", 4)) strcpy(info->title, text);
        /* Prefer the track artist even when the album artist came first. */
        else if (!memcmp(header, "TPE1", 4)) strcpy(info->artist, text);
        /* Some albums only name the band or album artist in TPE2. */
        else if (!memcmp(header, "TPE2", 4) && !info->artist[0]) strcpy(info->artist, text);
        /* An album name replaces the folder name on Now Playing. */
        else if (!memcmp(header, "TALB", 4)) strcpy(info->album, text);
        /* TLEN uses decimal milliseconds. 94200 means 94 whole seconds. */
        else if (!memcmp(header, "TLEN", 4)) info->duration = strtoul(text, NULL, 10) / 1000;
    }
}
```

</details>

### [`read_size`](../src/audio/track_info.c#L34)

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

### [`render_current_screen`](../src/main.c#L121)

When a shoulder press opens Now Playing, call its renderer once.
Otherwise draw Browse after the worker has supplied its list or an
error message. Both screens finish drawing before the buffers swap.

<details>
<summary>Read the full function</summary>

```c
static void render_current_screen(void) {
	/* Use the same screen choice that handled the buttons this turn. */
	if (app_state.active_screen == AUDIO_PLAYER) {
		now_playing_render();
	} else {
		/* The first normal frame is the music list itself. */
		file_browser_screen_render();
	}
}
```

</details>

### [`now_playing_render`](../src/screens/now_playing.c#L299)

Follow the calls from top to bottom as if looking at the screen. The heading
reports the current state. The blue button names the next available
action. Try Right while a song is playing. The header can change to
Loading for a moment. Cross will be available again when the song
starts or fails to open. The label stays on Pause while we wait.

The action table uses names from PlaybackState as array indexes. For
example, `[PLAYBACK_LOADING] = "Pause"` makes the same five letters
appear during Loading and Playing. With the same text width, both the
key and the caption stay put. This uses the playback state main already
sampled. There is no second state to update on a rapid skip.

| Header | Button | Cross center x | Label x |
| --- | --- | ---: | ---: |
| Ready or Cannot play | Play | 316 | 332 |
| Loading or Playing | Pause | 313 | 329 |
| Paused | Resume | 309 | 325 |
| Finished | Replay | 309 | 325 |

Press Cross and follow the icons. The header changes from a blue play
triangle to pause bars. The physical Cross key stays on the blue button
while its label changes to Resume. The left and right keys sit beside the
previous and next symbols. The graphics chip reads the keys and the blue
symbols from [different framebuffer margins](functions/framebuffer.md#framebuffer_icon).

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
    /* Map the drawing calls below to a single 480 × 272 frame.
     * Numbers down the left are y coordinates. The gaps are intentional.
     *
     *     0 ┌───────────────────────────────────────────────────┐
     *       │  Playing             Now Playing          2 of 8  │
     *    30 ├───────────────────────────────────────────────────┤
     *    47 │  ┌──────────────────┐    text begins at x = 208   │
     *    72 │  │                  │    Title                    │
     *    95 │  │   168 × 168      │    Artist                   │
     *   114 │  │   at (19,47)     │    Album                    │
     *   159 │  │                  │    Prev   [ X Pause ]  Next │
     *   209 │  │                  │    Output    HOLD    Volume │
     *   215 │  └──────────────────┘                             │
     *   230 │  00:47   [==============              ]    01:34  │
     *   250 ├───────────────────────────────────────────────────┤
     *   261 │  Files                Stop                   Exit │
     *   271 └───────────────────────────────────────────────────┘
     *
     * Clear first. Later draws can cover earlier ones, just as the
     * Cross key and its label cover part of the blue rectangle. */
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
    /* Show what the player is doing in the header. For example, while
     * the song plays the header shows Play and the Cross key says Pause. */
    static const ThemeIcon symbols[] = {
        ICON_STOP, ICON_PLAY, ICON_PLAY, ICON_PAUSE, ICON_REPLAY, ICON_STOP
    };
    framebuffer_icon(symbols[state], 20, 15);
    framebuffer_text(36, 11, states[state], BLUE);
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
    /* Pair each physical direction with its playback action. The center
     * button stays blue, with the same Cross key used to open a song. */
    framebuffer_icon(ICON_LEFT, 218, 174);
    framebuffer_icon(ICON_RIGHT, 448, 174);
    framebuffer_icon(ICON_PREVIOUS, 245, 174);
    framebuffer_icon(ICON_NEXT, 421, 174);
    framebuffer_fill_rect(279, 159, 108, 30, BLUE);
    framebuffer_fill_rect(280, 160, 106, 1, 0xfff6bc71);
    /* A skip goes through Playing → Loading → Playing. Using Play in
     * the middle would move Cross three pixels right for a frame and
     * then back again. Keep Pause in both states, including repeated
     * skips. The header still reports Loading until sound starts.
     *
     * Each line below pairs a state with the next available action.
     * Stop returns to Idle. A failed open allows a retry with Play. */
    static const char *const actions[] = {
        [PLAYBACK_IDLE]     = "Play",
        [PLAYBACK_LOADING]  = "Pause",
        [PLAYBACK_PLAYING]  = "Pause",
        [PLAYBACK_PAUSED]   = "Resume",
        [PLAYBACK_FINISHED] = "Replay",
        [PLAYBACK_ERROR]    = "Play"
    };
    const char *action = actions[state];
    /* Center the pair at x = 333, allowing 26 pixels for the key and gap. */
    int left = 333 - (26 + 7 * (int)strlen(action)) / 2;
    /* For Pause, 26 + 5 × 7 = 61 pixels. Integer division gives a
     * left edge of 333 - 30 = 303. The label starts at 329.
     *
     *   279             313       329                 387
     *    ┌───────────────┬─────────┬───────────────────┐
     *    │               X         Pause               │
     *    └─────────────────────────────────────────────┘
     *                    ↑         ↑
     *               icon center   first letter
     *
     * Resume has an extra letter. Recompute both positions together. */
    framebuffer_icon(ICON_CROSS, left + 10, 174);
    framebuffer_text(left + 26, 170, action, WHITE);
    draw_device_status();
    draw_progress(track->duration, app_state.elapsed);
    framebuffer_fill_rect(0, 250, 480, 22, 0xfff3f0ed);
    /* A 20-pixel cell centered at 261 stays inside the 22-pixel footer. */
    framebuffer_icon(ICON_CIRCLE, 23, 261);
    framebuffer_icon(ICON_SQUARE, 218, 261);
    framebuffer_icon(ICON_SELECT, 417, 261);
    framebuffer_text(38, 257, "Files", GRAY);
    framebuffer_text(233, 257, "Stop", GRAY);
    framebuffer_text(439, 257, "Exit", GRAY);
}
```

</details>

### [`draw_cover`](../src/screens/now_playing.c#L150)

The photo starts at LCD position (19, 47). The shadow and border extend past
that square. Drawing them first lets us put the photograph on top. While a
cover is loading or if the folder has none, fill exactly the same space so
the rest of the layout stays still.

<details>
<summary>Read the full function</summary>

```c
static void draw_cover(const TrackInfo *track) {
    /* The three layers share a corner area. Draw the largest first.
     * Each end below is just outside the rectangle.
     *
     *   layer         start       size        end
     *   shadow       (18,47)    172 × 172   (190,219)
     *     border     (18,46)    170 × 170   (188,216)
     *       picture  (19,47)    168 × 168   (187,215)
     *
     * At x = 187 you see the right border. At x = 188 and 189 the
     * shadow is still visible. The placeholder fits the picture area. */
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

### [`draw_progress`](../src/screens/now_playing.c#L188)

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
    /* Inside the border we paint the entire track gray, then cover
     * the played part with blue. The last fill lightens its top 3 rows.
     *
     *    00:47    66                240                414    01:34
     *             ┌──────────────────┬──────────────────┐
     *             │ 174 blue pixels  │ 174 gray pixels  │
     *             └──────────────────┴──────────────────┘
     *
     * For an unknown duration, both blue fills have zero width.
     * The renderer skips them and leaves the whole bar gray. */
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
