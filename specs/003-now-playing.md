# 003 · Now Playing and the one-song demo

## Return to the last song

Play song 2 and switch tabs. Each screen draws the same [tab bar](#tab_bar_render).
Moving the highlight leaves the playing album alone. Stop resets the timer
and keeps the song. With no selection, pressing R shows **No song selected**
and pressing L takes you back. Playback buttons have no effect on that view.

Exit with SELECT at 05:00. On the next launch the album is scanned again.
A new file above your song can move it to position 3. The filename still
matches, so the cursor and song count follow it. The player opens the saved
tab silently. Press Cross on that song or in Now Playing to resume near 05:00.

```mermaid
flowchart TD
    A[Start without a demo] --> B{Complete bookmark?}
    B -->|No| E[Browse at music root]
    B -->|Yes| C{Same album and filename?}
    C -->|No| E
    C -->|Yes| D[Pin album and load tags and cover]
    D --> F[Show saved tab in silence]
    F -->|Cross| G[Start native decoder near saved time]
    G --> H[Keep song and clock in RAM]
    H -->|Normal exit| I[Write store/session.bin once]
```

The file has three version bytes `PS1`, one tab letter `P` or `B`, four
bytes of whole seconds, the original path and a final zero. The largest
record uses 1,288 bytes. It lives beside the game settings. A PSPLink run
writes under the PC's `tmp/store/`. An installed game uses its application
folder. Forced power loss cannot save the current position.

[Resuming](playback-review.md#resume_start) reads packet headers up to
the target only on Play, using the decoder's existing input space. The wait
can grow with the amount of music skipped. A known shorter duration clears
the bookmark time before drawing. For an unknown length the decoder checks
the stream. If starting inside the song fails, the worker makes one
[recovery attempt](playback-review.md#recover_position) from the beginning,
discarding samples silently until the saved second. This can take longer.
A failed start preserves the requested time for a retry.
Unsupported packet headers start at zero. Stop or a natural end
at the last song also gives a fresh start.

## Demo

**Start here.** The demo opens with one track selected and the speakers
silent. Pressing Cross starts the audio worker. The screen then shows progress
without reopening the song or cover on each frame.

This records the existing prototype. The [first release](first-release.md)
also calls for features that are still pending, including embedded artwork and a persistent cover cache.

## Two requests for one song

Press Right on song 2 of a folder. You can see the number change to 3
before the title changes. Sound and labels take different paths.

```mermaid
flowchart TB
    choice["Right • choose song 3"] --> queue["Queue builds the filename"]
    queue --> audio["Audio thread • MP3, AAC, ATRAC, FLAC, WMA or WAV"]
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
| Boot | If `demo/track.mp3` opens, prepare a one-song queue and show Now Playing. Otherwise check for a saved song and fall back to Browse. | File worker reads, main selects |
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

### [`session_scan`](../src/state/session.c#L51)

The file begins with the tab and time, followed by a path. Temporarily replacing the last slash with a zero lets the file worker take a copy of just the directory. The slash goes back before the next operation. An incomplete file never reaches the worker.

<details>
<summary>Read the full function</summary>

```c
int session_scan(void) {
    /* The first launch normally has no file. No template is needed. */
    FILE *file = fopen(BOOKMARK, "rb");
    /* No file means there is nothing to restore or close. */
    if (!file) return 0;
    /* Reading one byte more than we can use catches oversized records
     * without seeking. Close before inspecting any of the bytes. */
    size_t bytes = fread(record, 1, sizeof(record), file);
    int failed = ferror(file);
    fclose(file);
    /* The shortest possible record needs a header, a name and a zero.
     * Reject extra bytes after any earlier zero as well as missing ends. */
    if (failed || bytes < 10 || bytes == sizeof(record) ||
        memcmp(record, "PS1", 3) || (record[3] != 'P' && record[3] != 'B') ||
        memchr(song, 0, bytes - 8) != record + bytes - 1) return 0;

    /* sizeof counts the root's final zero. That extra byte compares
     * the slash in the longer string too, keeping MUSIC2 out. */
    if (strncmp(song, MUSIC_ROOT "/", sizeof(MUSIC_ROOT)) &&
        strncmp(song, PSP_MUSIC_ROOT "/", sizeof(PSP_MUSIC_ROOT)) &&
        strncmp(song, "MUSIC/", sizeof("MUSIC"))) return 0;
    /* All three roots contain a slash. The scanner skips hidden names,
     * so rejecting a dot immediately after any slash also blocks '..'.
     * Only the already checked device prefix may contain a colon. */
    if (strstr(song, "/.") || strstr(song, "//") || strchr(song, '\\') ||
        strchr(strchr(song, '/'), ':')) return 0;
    char *slash = strrchr(song, '/');
    /* An empty or oversized final name cannot match any browser row. */
    if (!slash[1] || strlen(slash + 1) >= TRACK_NAME_SIZE) return 0;
    /* Temporarily end the path at the last slash. The file worker copies
     * the directory, so we can immediately put the full path back. */
    *slash = 0;
    int queued = file_worker_scan(folder_queue_scan_target(), song);
    *slash = '/';
    /* A rejected path leaves no work to wait for. */
    return queued;
}
```

</details>

### [`session_restore`](../src/state/session.c#L99)

Suppose the album gained a track called Added.mp3. Find the exact old name in its new row and share that listing between the cursor and the queue. With no match, both remain empty and main asks for the music root.

<details>
<summary>Read the full function</summary>

```c
int session_restore(const MusicFolder *album) {
    /* session_scan checked the slash. Compare exactly the bytes before
     * it so a directory named Piano cannot match PianoLive. */
    const char *slash = strrchr(song, '/');
    size_t length = slash - song;
    /* Reject a failed scan or a fallback to another root. */
    if (album->notice || strlen(album->path) != length ||
        memcmp(album->path, song, length)) return 0;
    /* Start after all directories. Advance one row per mismatch until
     * we reach the first exact name or run out of songs. */
    for (int row = album->directories; row < album->count; ++row) {
        /* Skip other songs even when they occupy the old row. */
        if (strcmp(album->entries[row].name, slash + 1)) continue;
        /* Ask for metadata first. A failed request must leave the queue
         * empty. A completed scan always supplies a queue-owned list. */
        if (!file_worker_track(song) || !folder_queue_select(album, row)) return 0;
        file_browser_accept(album, row);
        app_state.active_screen = record[3] == 'P' ? AUDIO_PLAYER : FILE_BROWSER;
        /* The PSP stores the low byte first. Copy into an unsigned
         * integer rather than treating a byte pointer as an integer
         * pointer. Ignore times beyond a day to keep sample counts safe
         * for normal music and avoid a long scan of a corrupt bookmark. */
        unsigned int seconds;
        memcpy(&seconds, record + 4, sizeof(seconds));
        app_state.resume_seconds = seconds < 86400 ? seconds : 0;
        remembered = 1;
        /* Main waits for the labels so the filename never flashes first. */
        return 1;
    }
    /* Removed or renamed song. Let main open the root instead. */
    return 0;
}
```

</details>

### [`session_remember`](../src/state/session.c#L139)

The decoder accepted the first audio block, so main can copy the playing path. Failed opens never reach this point. This call changes only RAM, even when a new song starts automatically.

<details>
<summary>Read the full function</summary>

```c
void session_remember(void) {
    /* The queue constructs the full original name even if the listener
     * has navigated elsewhere. Ignore an empty queue or the test demo. */
    folder_queue_path(song);
    remembered = song[0] && strcmp(song, "demo/track.mp3");
}
```

</details>

### [`session_save`](../src/state/session.c#L153)

Exit at 05:00. The clock supplies 300, stored as 2C 01 00 00 because 44 + 256 = 300. A completed or stopped song keeps its name and starts at zero. Nothing is written if there is no confirmed selection.

<details>
<summary>Read the full function</summary>

```c
void session_save(void) {
    /* Avoid creating a file on a first visit with no music played. */
    if (!remembered) return;
    memcpy(record, "PS1", 3);
    record[3] = app_state.active_screen == AUDIO_PLAYER ? 'P' : 'B';
    /* A running or paused song keeps the last clock the listener saw.
     * Reopening and quitting without pressing Play preserves the original
     * time even on Browse, where the idle clock is hidden. Stop clears
     * resume_seconds. Finished should also replay from the beginning. */
    unsigned int seconds = app_state.resume_seconds;
    /* Only a live or paused worker has a useful running clock. */
    if (app_state.playback == PLAYBACK_PLAYING || app_state.playback == PLAYBACK_PAUSED) {
        seconds = app_state.elapsed;
    }
    memcpy(record + 4, &seconds, sizeof(seconds));
    /* Settings already created store. A read-only installation can
     * still play and exit normally even if this open fails. */
    FILE *file = fopen(BOOKMARK, "wb");
    /* Return to shutdown if the application directory is read-only. */
    if (!file) return;
    /* Eight header bytes plus the name and its terminating zero. Always
     * close, even on a short write. The next launch rejects a cut record. */
    fwrite(record, 1, 8 + strlen(song) + 1, file);
    fclose(file);
}
```

</details>

### [`main`](../src/main.c#L233)

At startup [pcm_init](playback-review.md#pcm_init) saves the decoder
location without opening it. Read the while loop as one turn of the player.
First handle [sleep and
wake](#service_sleep) so an interrupted song keeps its place before we
read any errors from the old audio thread. Then check the buttons, find out
what the audio and file threads finished, then decide whether the picture
needs to change. The PSP can play many blocks of sound while the same
picture stays on the LCD. On [HOLD](003-device-status.md#listening-with-hold),
one final black picture is enough. The next visible draw reads current
song information even when a whole track passed with the screen dark.

Order matters. Suppose the listener presses Stop just as a song ends. We
handle Stop first. That way a late message about the song ending cannot
start the next song against the listener's wishes.

<details>
<summary>Read the full function</summary>

Before the first frame, main sets up [button sampling](functions/startup.md#button-sampling).
It [reads settings](functions/settings.md#initsettingsstate) once.
The [theme loader](functions/framebuffer.md#load_theme) uploads three
icon sheets and retains 469 KiB of tab artwork in main RAM. The first
screen then [selects its own pages](functions/framebuffer.md#select_backgrounds)
before drawing its labels. A direct demo launch skips the Browse transfer.

Main starts the [file worker](005-file-worker.md) and requests the demo.
On a miss it checks the saved album and requests its track details.
SELECT can end startup during any of these requests. Once the first screen is known,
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
	/* Remember where the game lives before passing work to threads
	 * without a starting directory. FLAC code stays on disk for now. */
	pcm_init();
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
	 *    32 KiB command list              including two margin sheets
	 *    16 KiB buttons ──── upload ────→ margin A, then free RAM copy
	 *    16 KiB symbols ──── upload ────→ margin B, then free RAM copy
	 *     8 KiB formats ──── upload ────→ after page B, then free RAM copy
	 *    Browse 152 KiB ──── when shown → shared page A, 256 KiB
	 *    Player 317 KiB ──── when shown → same A and page B, 64 KiB
	 *    Keep both sources and 40 bytes of colors until shutdown.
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
		/* Sleep wins over an error or Finished from the old decoder.
		 * While waiting, check for exit again before touching any file. */
		if (service_sleep(&redraw)) continue;
		/* Only one startup request is outstanding at a time.
		 *
		 *    demo probe ── found ─────────────────→ demo Ready
		 *         ↓ missing
		 *    saved album scan → saved song details → restored tab
		 *         ↓ missing or stale
		 *    ordinary Browse at the music root
		 *
		 * Keep polling once per turn so SELECT works during a slow scan. */
		if (preparing) {
			const FileResult *reply = file_worker_poll();
			/* No answer yet. Keep waiting without submitting the same work twice. */
			if (reply) {
				/* Only a successful scan or selection queues another job. */
				preparing = 0;
				/* The folder reply belongs to the saved album. A match
				 * queues its metadata without asking the decoder to play. */
				if (reply->folder) {
					preparing = session_restore(reply->folder);
				} else if (app_state.queue.count) {
					/* A pinned queue identifies the reply to that metadata
					 * request. Even an unreadable tag supplies filename defaults. */
					app_state.track = reply->track;
					/* A shorter file may have replaced the original song.
					 * Never show 05:00 beside a known length of 01:34.
					 * Zero means unknown, so the decoder checks on Play. */
					if (app_state.track.duration &&
					    app_state.resume_seconds >= app_state.track.duration) {
						app_state.resume_seconds = 0;
					}
				} else if (reply->opened) {
					/* The standalone demo keeps its own silent launch path. */
					folder_queue_prepare_demo(&reply->track);
					app_state.active_screen = AUDIO_PLAYER;
				} else {
					/* Only a missing demo leads us to the exit bookmark. */
					preparing = session_scan();
				}
				/* No further job and no selection means a new or stale
				 * installation. Start the ordinary root scan exactly once. */
				if (!preparing && !app_state.queue.count) file_browser_open();
			}
		}
		/* The & here means "address of". The button handler can set our redraw
		 * variable directly. Its separate return value tells us whether SELECT
		 * was pressed. */
		/* Keep the old phase for this turn so the screen goes black once,
		 * even if the next hour of music changes the clock 3,600 times. */
		HoldPhase previous = app_state.hold;
		is_running = update_current_screen(&redraw, preparing);
		/* SELECT also works while we check for the demo. Break goes to
		 * the cleanup calls after the loop, skipping the rest of this turn. */
		if (!is_running) break;
		/* Send one black picture, then leave the panel under system control.
		 * The visible clear covers [0,480) × [0,272), leaving both
		 * hidden icon sheets untouched for the first frame on unlock. */
		if (app_state.hold == HOLD_DARK && previous != HOLD_DARK) {
			framebuffer_begin_frame();
			framebuffer_clear(0xff000000);
			framebuffer_swap_buffers();
		}
		/* While the first file is still being checked, wait for the next
		 * display refresh. continue goes straight back to the while condition.
		 * We can check SELECT again without trying to draw a screen too early. */
		if (preparing) {
			/* While dark we need only a short sleep between input reads.
			 * A pending library scan must not depend on an active LCD. */
			if (app_state.hold == HOLD_DARK) sceKernelDelayThread(33000);
			/* Otherwise follow the normal display rate during startup. */
			else sceDisplayWaitVblankStart();
			continue;
		}
		/* Apply audio events after input. An explicit Stop or Skip wins
		 * over completion of the old song in the same frame. */
		/* Remember that this was a new request even if the decoder
		 * started so quickly that Loading never appeared on screen. */
		int opening = mp3_state() == PLAYBACK_LOADING;
		mp3_update();
		PlaybackState status = mp3_state();
		/* Remember only a confirmed start. A failed or cancelled open
		 * must not replace the last song we actually heard. */
		if (opening && (status == PLAYBACK_PLAYING || status == PLAYBACK_FINISHED)) {
			/* A successful start hands timing to the audio worker.
			 * Until this point a failed attempt can still be retried. */
			app_state.resume_seconds = 0;
			session_remember();
		}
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
			file_browser_accept(files->folder, 0);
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
			/* Before the first Play the saved clock belongs to the
			 * selection. Once sound starts the audio worker owns it. */
			elapsed = (status == PLAYBACK_IDLE || status == PLAYBACK_ERROR)
				? app_state.resume_seconds : mp3_seconds();
		}
		/* Use one reading for the whole screen. If the sound thread counts
		 * another second while we draw, we will notice on the next trip. This
		 * keeps the clock and the progress bar in agreement. */
		if (status != app_state.playback || elapsed != app_state.elapsed) {
			/* One tick per playing second keeps an unattended album going.
			 * Reset only automatic suspend. A display tick could wake the
			 * backlight. Paused and stopped songs allow ordinary sleep. */
			if (app_state.hold != HOLD_OPEN && status == PLAYBACK_PLAYING) {
				scePowerTick(PSP_POWER_TICK_SUSPEND);
			}
			app_state.playback = status;
			app_state.elapsed = elapsed;
			redraw = 1;
		}
		/* Draw changes only while visible and once the current screen has
		 * complete rows or an error. Keep redraw set while waiting. */
		if (app_state.hold == HOLD_DARK) {
			/* Keep processing song changes above, but sleep between switch
			 * checks. About 30 checks a second keeps unlock responsive.
			 * Leave redraw pending so the next visible frame is current. */
			sceKernelDelayThread(33000);
		} else if (redraw && (app_state.active_screen != FILE_BROWSER || file_browser_ready())) {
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
			/* Blend black over just the visible area. A top byte of 0x70
			 * covers 112/255 of each color. The firmware retains control
			 * of the physical backlight and the listener’s brightness setting. */
			if (app_state.hold == HOLD_DIM) {
				framebuffer_fill_rect(0, 0, PSP_SCREEN_WIDTH, PSP_SCREEN_HEIGHT, 0x70000000);
			}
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
	/* The last displayed clock and tab survive worker cleanup. This is
	 * the only save in a run, including an exit requested by the PSP. */
	session_save();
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

### [`service_sleep`](../src/main.c#L68)

At 00:25, save 25 in RAM and ask the old audio worker to stop. Its last message belongs to the cancelled stream. Wake opens that same file once if it was playing. A paused song keeps the saved second until Cross. If the Memory Stick is unavailable, the retry still has the bookmark.

<details>
<summary>Read the full function</summary>

```c
static int service_sleep(int *redraw) {
	/* Only the main thread uses these values. Zero means there is no
	 * interrupted session. A second sleep notice must not erase the time. */
	static int waiting;
	static int play_again;
	static unsigned int began; /* Low 32 bits of the clock in microseconds. */
	unsigned int events = psp_take_power_events();
	/* The usual path needs no clock query or audio operation. */
	if (!waiting && !(events & PLAYER_SLEEP)) return 0;

	/* The first sleep notice owns the bookmark. Main has not collected
	 * a failure from the outgoing worker yet, so its clock is still valid. */
	if (!waiting) {
		PlaybackState state = mp3_state();
		play_again = state == PLAYBACK_PLAYING || state == PLAYBACK_LOADING;
		/* Paused also has an open file. Keep its time, but leave the
		 * queue ready for Cross rather than playing without permission. */
		if (play_again || state == PLAYBACK_PAUSED) {
			app_state.resume_seconds = mp3_seconds();
			/* Stop wakes a paused worker. The wait is bounded to 500 ms.
			 * A slow worker keeps ownership until normal cleanup finishes. */
			mp3_shutdown();
		}
		began = sceKernelGetSystemTimeLow();
		waiting = 1;
	}
	/* Wait in short sleeps so an exit request can still reach main. If
	 * firmware omits the wake notice, two seconds of running clock time
	 * prevent the player from staying stuck here indefinitely. */
	if (!(events & PLAYER_WAKE) && sceKernelGetSystemTimeLow() - began < 2000000u) {
		sceKernelDelayThread(20000);
		return 1;
	}
	/* A second wake notification without another sleep is harmless.
	 * Give the Memory Stick time to come back before asking for the file. */
	waiting = 0;
	sceKernelDelayThread(500000);
	/* A real failure leaves the bookmark intact for a manual retry.
	 * Keep a paused song silent and never start audio on the way out. */
	if (play_again && !psp_exit_requested()) folder_queue_play();
	/* The screen may have lost its picture. Redraw even a paused tab. */
	*redraw = 1;
	return 0;
}
```

</details>

### [`update_current_screen`](../src/main.c#L128)

Cross opens an album or selects a song inside it. If we acted on every
reading of a held button, one long press could do both. We remember which
buttons were already down and pass along only the ones that just went down.

The switch gets checked before either tab. Changing the lock phase
asks for a fresh picture even when a paused song has no clock changes.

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

	/* The switch belongs to both tabs. Skip the clock read during normal
	 * use. The first unlocked reading also comes here to cancel the timer. */
	if (input.hold || app_state.hold != HOLD_OPEN) {
		HoldPhase next = controls_hold_phase(app_state.hold, input.hold,
		                                    sceKernelGetSystemTimeLow());
		/* Even a paused tab needs one fresh picture on lock or unlock. */
		if (next != app_state.hold) *redraw = 1;
		app_state.hold = next;
		/* Nothing is visible. Leave device labels until we wake up. */
		if (next == HOLD_DARK) return 1;
	}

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
	/* Either shoulder opens the player, even with no song. Finish
	 * this turn here so the same press cannot immediately go back. */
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
	if (actions & ACTION_STOP) {
		/* A deliberate Stop also clears a pending restart position. */
		app_state.resume_seconds = 0;
		mp3_stop();
	} else if (actions & (ACTION_PREVIOUS | ACTION_NEXT)) {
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

### [`now_playing_update`](../src/screens/now_playing.c#L104)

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
    } else if (!app_state.queue.count) {
        /* No path exists for Play or Skip. Back has already been handled
         * so an empty player cannot trap the listener or start a worker. */
        return 0;
    } else if (action == ACTION_STOP) {
        /* Square stops the current attempt but leaves the folder selection
         * available for replay. */
        /* A stopped song always replays from the beginning. */
        app_state.resume_seconds = 0;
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

### [`folder_queue_play`](../src/audio/folder_queue.c#L166)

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

### [`track_info_defaults`](../src/audio/track_info.c#L326)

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

### [`read_credits`](../src/audio/track_info.c#L207)

A WAV artist begins with IART. A FLAC artist begins with artist=. Both feed the same text conversion, keeping the filename if the field is empty.

<details>
<summary>Read the full function</summary>

```c
static void read_credits(TrackInfo *info, FILE *file, unsigned int left) {
    int wav = info->format == AUDIO_WAV;
    unsigned char field[8];
    unsigned int count = 128; /* Bound work on damaged files with many tiny labels. */
    /* WAV needs a four-byte INFO signature. FLAC starts with the length
     * of the encoder's name, which is not a credit for the artist. */
    if (left < 4 || fread(field, 1, 4, file) != 4) return;
    left -= 4;
    if (wav) {
        /* LIST can describe other things, including timing cues. */
        if (memcmp(field, "INFO", 4)) return;
    } else {
        /* FLAC records the byte count before the encoder name. */
        unsigned int vendor = audio_little_word(field);
        /* Skip the vendor name and read the number of comments. Check
         * the space before subtracting to avoid an unsigned wrap. */
        if (left < 4 || vendor > left - 4 || fseek(file, vendor, SEEK_CUR) ||
            fread(field, 1, 4, file) != 4) return;
        left -= vendor + 4;
        /* Respect a short list without increasing the work limit. */
        if (audio_little_word(field) < count) count = audio_little_word(field);
    }
    /* A WAV item begins with four letters and its size. A FLAC item
     * has just the size. Consume both header and payload every turn. */
    unsigned int prefix = wav ? 8 : 4;
    for (unsigned int i = 0; i < count && left >= prefix; ++i) {
        /* No complete size means no reliable address for the next item. */
        if (fread(field, 1, prefix, file) != prefix) return;
        left -= prefix;
        unsigned int bytes = audio_little_word(field + prefix - 4);
        /* WAV rounds odd payloads up to an even number of bytes. */
        if (bytes > left || (wav && bytes == left && (bytes & 1))) return;
        unsigned int span = bytes + (wav && (bytes & 1));
        left -= span;
        /* Leave the first byte available for the encoding marker and
         * the last for a zero, even if the tag is unusually long. */
        unsigned char data[4 * sizeof(info->title) + 2];
        unsigned int take = bytes < sizeof(data) - 2 ? bytes : sizeof(data) - 2;
        /* A partial label or a failed skip makes the next size unreliable.
         * Keep the credits we have already read and stop here. */
        if (fread(data + 1, 1, take, file) != take ||
            (span > take && fseek(file, span - take, SEEK_CUR))) return;
        data[1 + take] = 0;
        /* Pair the three names for each format. All destination arrays
         * have the same capacity. Unknown keys leave every label intact. */
        static const char *const keys[][2] = {
            {"title=", "INAM"}, {"artist=", "IART"}, {"album=", "IPRD"}
        };
        char *labels[] = {info->title, info->artist, info->album};
        /* Try each of the three keys once, stopping on a match. */
        for (int k = 0; k < 3; ++k) {
            const char *key = keys[k][wav];
            unsigned int offset = wav ? 0 : strlen(key);
            /* FLAC keys ignore case. WAV stores the four letters separately. */
            if (wav ? memcmp(field, key, 4) : strncasecmp((char *)data + 1, key, offset)) continue;
            /* Skip empty text so it cannot hide the fallback filename. */
            if (take > offset && data[offset + 1]) {
                /* Replace the equals sign or the spare byte with ID3's
                 * UTF-8 marker. The first actual letter stays in place. */
                data[offset] = 3;
                decode_label(labels[k], sizeof(info->title), data + offset, take - offset + 1);
            }
            /* One item can fill only one destination. */
            break;
        }
    }
}
```

</details>

### [`find_credits`](../src/audio/track_info.c#L285)

Jump over complete sections to reach the list of credits. A recording can have none, in which case the filename remains useful.

<details>
<summary>Read the full function</summary>

```c
static void find_credits(TrackInfo *info, FILE *file) {
    int wav = info->format == AUDIO_WAV;
    unsigned char header[8];
    unsigned int width = wav ? 8 : 4;
    /* audio_probe already checked RIFF/WAVE or fLaC. Step over it. */
    if (fseek(file, wav ? 12 : 4, SEEK_SET)) return;
    /* Read one section at a time until sound starts, credits are found,
     * or the work limit prevents a long scan through malformed metadata. */
    for (int i = 0; i < 32; ++i) {
        /* Missing header bytes make the section length unknowable. */
        if (fread(header, 1, width, file) != width) return;
        /* FLAC writes a 24-bit size high byte first. In its first byte
         * the low seven bits name the section and bit seven means last. */
        unsigned int bytes = wav ? audio_little_word(header + 4) :
            (unsigned int)(header[1] << 16 | header[2] << 8 | header[3]);
        /* Leave room for padding in a signed PSP seek. */
        if (bytes >= INT32_MAX) return;
        /* FLAC type four and WAV LIST can carry our text. */
        if (wav ? !memcmp(header, "LIST", 4) : (header[0] & 127) == 4) {
            read_credits(info, file, bytes);
            return;
        }
        /* Never search through the sound itself for text. */
        if (wav ? !memcmp(header, "data", 4) : (header[0] & 128)) return;
        /* Include any WAV pad byte before the next section header. */
        if (fseek(file, bytes + (wav && (bytes & 1)), SEEK_CUR)) return;
    }
}
```

</details>

### [`track_info_load`](../src/audio/track_info.c#L356)

A playable MP3 can have no tag, no picture or both. The worker starts
its own record with the filename and folder. A skip leaves the visible
record untouched during this read. Read WAV INFO or FLAC comments on selection too. Close the song before
looking for artwork. Only failure to open the song makes the function return zero.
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
    /* Read speed from the actual file. A duration of 96,000 pairs at
     * 48,000 per second is two seconds. Unknown rates must skip division. */
    info->format = audio_format(path);
    /* Only the selected M4A or WMA needs the text fields. Read them alongside
     * speed and duration so a single pass through the header suffices. */
    AudioTags tags;
    int tagged = info->format == AUDIO_WMA || info->format == AUDIO_AAC;
    /* The file suffix cannot tell us which Sony format to draw. */
    AtracLayout layout;
    int atrac = info->format == AUDIO_AT3 || info->format == AUDIO_AT1;
    AudioHeader header = atrac ? audio_atrac(file, &layout) :
                         info->format == AUDIO_AAC ? m4a_header(file, &tags, NULL) :
                         info->format == AUDIO_WMA ? audio_wma(file, &tags) :
                         audio_probe(file, info->format);
    /* Only a complete probe initializes the packet description. */
    if (header.rate && atrac) info->format = layout.format;
    info->rate = header.rate;
    /* Preserve zero for a missing rate. A missing count also yields zero. */
    if (header.rate) {
        /* M4A, ATRAC and ASF durations include fractions of a second. Show 58.8 as
         * 00:59, matching the listening test and the nearest clock tick. */
        unsigned int rounding = (tagged || atrac) ? header.rate / 2 : 0;
        info->duration = (header.frames + rounding) / header.rate;
    }
    /* OMA can use lowercase ea3 in place of the ID3 signature. The other readers can look up
     * credits after audio_probe has verified their file signatures. */
    if (info->format == AUDIO_MP3 || info->format == AUDIO_ADTS ||
        info->format == AUDIO_AT3 || info->format == AUDIO_AT3PLUS) {
        /* Keep the filename if we cannot rewind to the ID3 header. */
        if (!fseek(file, 0, SEEK_SET)) read_tags(info, file, cancelled);
    } else if (header.rate && tagged) {
        /* Keep the filename and folder when either label is missing.
         * The artist starts empty so the screen can supply its fallback. */
        if (tags.title[0]) strcpy(info->title, tags.title);
        /* An empty artist keeps the Unknown artist label. */
        if (tags.artist[0]) strcpy(info->artist, tags.artist);
        /* Without an album tag the folder name still identifies this record. */
        if (tags.album[0]) strcpy(info->album, tags.album);
    } else if (header.rate && !atrac) {
        /* MiniDisc keeps the filename. Some encoders put a generic
         * test label in every AEA file, hiding the real title. */
        /* A recognized WAV or FLAC can still have no credits at all. */
        find_credits(info, file);
    }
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

### [`decode_label`](../src/audio/track_info.c#L69)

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

### [`read_tags`](../src/audio/track_info.c#L132)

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
        (memcmp(header, "ID3", 3) && memcmp(header, "ea3", 3)) || (header[3] != 3 && header[3] != 4) ||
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

### [`read_size`](../src/audio/track_info.c#L38)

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

### [`render_current_screen`](../src/main.c#L208)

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

### [`tab_bar_render`](../src/screens/tab_bar.c#L36)

Press R on an empty Browse list. The labels stay at x = 99 and 321. The active half moves by 240 pixels, and the first background request replaces the shared pages before any labels are drawn. Missing files use the same coordinates.

<details>
<summary>Read the full function</summary>

```c
int tab_bar_render(void) {
    /* Both headers occupy the top left. The first background call
     * selects the tab's sources and its installed or default palette. */
    int player = app_state.active_screen == AUDIO_PLAYER;
    ThemeBackground bar = player ? BACKGROUND_NOW_PLAYING_HEADER : BACKGROUND_BROWSE_TABS;
    int themed = framebuffer_background(bar, 0, 0);
    /* Share the same two label colors on both screens so the active
     * blue always matches the underline in Classic. */
    unsigned int accent = theme_colors[COLOR_BROWSE_ACCENT];
    unsigned int ink = theme_colors[COLOR_BROWSE_INK];
    /* Without a complete page, erase the previous frame before drawing
     * the inactive gray strip and the white, underlined active half. */
    if (!themed) {
        /* The active half starts at zero for Browse or halfway across
         * the 480-pixel LCD for Now Playing. */
        int left = player ? 240 : 0;
        framebuffer_clear(0xffffffff);
        framebuffer_fill_rect(0, 0, 480, 27, framebuffer_rgb(231, 234, 238));
        framebuffer_fill_rect(left, 0, 240, 25, 0xffffffff);
        framebuffer_fill_rect(left, 25, 240, 2, accent);
    }
    /* The two labels start nine rows down. Centering the shoulder
     * cells at y = 13 keeps all twenty icon rows inside the bar. */
    framebuffer_text(99, 9, "Browse", player ? ink : accent);
    framebuffer_text(321, 9, "Now Playing", player ? accent : ink);
    framebuffer_icon(ICON_L, 431, 13);
    framebuffer_icon(ICON_R, 460, 13);
    /* Callers can now draw the body without clearing these labels. */
    return themed;
}
```

</details>

### [`now_playing_render`](../src/screens/now_playing.c#L324)

Follow the calls from top to bottom as if looking at the screen. The line above the title
reports the current state. The blue button names the next available
action. Try Right while a song is playing. The status can change to
Loading for a moment. Cross will be available again when the song
starts or fails to open. The label stays on Pause while we wait.

The action table uses names from PlaybackState as array indexes. For
example, `[PLAYBACK_LOADING] = "Pause"` makes the same five letters
appear during Loading and Playing. With the same text width, both the
key and the caption stay put. This uses the playback state main already
sampled. There is no second state to update on a rapid skip.

| Status | Button | Cross center x | Label x |
| --- | --- | ---: | ---: |
| Ready or Cannot play at 00:00 | Play | 316 | 332 |
| Loading or Playing | Pause | 313 | 329 |
| Paused, Ready or Cannot play with saved time | Resume | 309 | 325 |
| Finished | Replay | 309 | 325 |

Follow the first three draws in Classic. The shared tabs cover
rows 0 through 26. Four lines of padding follow, the body ends at row 249
and the footer finishes at row 271. The [second page](theme-design.md#backgrounds-by-tab-and-region)
holds both the header and the center button behind Cross. A missing page uses
the original fills so each live label still has a background.

Press Cross and follow the icons. The symbol above the title changes from a blue play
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
status line and button label reflect that state. The title is drawn twice one
pixel apart for weight. The UI shows 35 bytes per line even though the
metadata record has space for 95 plus the terminating zero.
The [status row](003-device-status.md#draw_device_status) reads the
latest cached device snapshot just below the playback controls.

```c
void now_playing_render(void) {
    /* Both screens use the same tab positions and L/R hints. The bar
     * also selects this tab's palette before we read any colors. */
    int themed = tab_bar_render();
    /* Only an empty queue means no song. A stopped song still has its
     * title, artwork and Play action. Avoid drawing an invented 0 of 0,
     * timers, controls or a cover when there has been no selection. */
    if (!app_state.queue.count) {
        /* The player header ends before y = 31. Fill all 241 remaining
         * rows to hide old list entries. Sixteen letters at a seven-pixel
         * advance span 112 pixels, leaving (480 - 112) / 2 = 184 at left. */
        framebuffer_fill_rect(0, 31, 480, 241, theme_colors[COLOR_PLAYER_EMPTY]);
        framebuffer_text(184, 147, "No song selected", INK);
        return;
    }
    /* Map the drawing calls below to a single 480 × 272 frame.
     * Numbers down the left are y coordinates. The gaps are intentional.
     *
     *     0 ┌───────────────────────────────────────────────────┐
     *       │       Browse         │     Now Playing       L R  │
     *    30 ├───────────────────────────────────────────────────┤
     *    47 │  ┌──────────────────┐    Playing         2 of 8   │
     *    72 │  │                  │    Title                    │
     *    95 │  │   168 × 168      │    Artist                   │
     *   114 │  │   at (19,47)     │    Album                    │
     *   132 │  │                  │    ! 48k FLAC                │
     *   159 │  │                  │    Prev   [ X Pause ]  Next │
     *   209 │  │                  │    Output    HOLD    Volume │
     *   215 │  └──────────────────┘                             │
     *   230 │  00:47   [==============              ]    01:34  │
     *   250 ├───────────────────────────────────────────────────┤
     *   261 │  Browse               Stop                   Exit │
     *   271 └───────────────────────────────────────────────────┘
     *
     * Paint the three opaque bands first. Later draws overlap them. The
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
    /* The three opaque bands replace every pixel of the previous
     * screen, including an old cover. Each end below is excluded.
     *
     *   texture rows       LCD rows      contents
     *   B   0..30           [0,31)       tabs and four rows of padding
     *   A   0..218         [31,250)      frame, empty cover and body
     *   A 219..240        [250,272)      control hints background
     */
    /* The header requests both pages together. Only use the body
     * and footer when the whole set is available. Otherwise recreate
     * all bands so stale Browse rows can never show through. */
    if (themed) {
        framebuffer_background(BACKGROUND_NOW_PLAYING_BODY, 0, 31);
        framebuffer_background(BACKGROUND_NOW_PLAYING_FOOTER, 0, 250);
    } else {
        /* The shared bar already supplied a clean white screen.
         * Add the rule between the metadata and controls, then the footer. */
        framebuffer_fill_rect(208, 142, 250, 1, 0xffe9e5e1);
        framebuffer_fill_rect(0, 250, 480, 22, 0xfff3f0ed);
    }
    /* Keep playback state above the song title, leaving the top bar
     * identical on both tabs. State also indexes the labels above. */
    static const ThemeIcon symbols[] = {
        ICON_STOP, ICON_PLAY, ICON_PLAY, ICON_PAUSE, ICON_REPLAY, ICON_STOP
    };
    framebuffer_icon(symbols[state], 218, 50);
    framebuffer_text(234, 46, states[state], ACCENT);
    /* Keep the right edge fixed as the song count grows. Each letter
     * advances seven pixels, so a six-character label starts 42 pixels to
     * the left of 458. */
    snprintf(text, sizeof(text), "%d of %d", app_state.queue.position, app_state.queue.count);
    framebuffer_text(458 - 7 * (int)strlen(text), 46, text, INK);

    draw_cover(track, themed);
    snprintf(text, sizeof(text), "%.35s", track->title);
    /* The PSP font advances seven pixels per byte. Limit each
     * line to 35 bytes and offset a second title pass by one pixel for weight. */
    framebuffer_text(208, 72, text, INK);
    framebuffer_text(209, 72, text, INK);
    /* A zero in the first byte means an empty artist. Use a display-only fallback
     * without changing the stored tag. */
    snprintf(text, sizeof(text), "%.35s", track->artist[0] ? track->artist : "Unknown artist");
    framebuffer_text(208, 95, text, ACCENT);
    snprintf(text, sizeof(text), "%.35s", track->album);
    framebuffer_text(208, 114, text, GRAY);
    /* A 10-pixel strip occupies [127,137) above the rule on line 142.
     * Start at 208 with the CPU alert for FLAC or ATRAC1. For WAV and
     * native codecs move the two labels left by the unused chip and its gap. */
    int badges_x = (track->format == AUDIO_FLAC || track->format == AUDIO_AT1) ? 208 : 194;
    song_badges(track->format, track->rate, 0, badges_x, 132);
    /* Pair each physical direction with its playback action. The center
     * button stays blue, with the same Cross key used to open a song. */
    framebuffer_icon(ICON_LEFT, 218, 174);
    framebuffer_icon(ICON_RIGHT, 448, 174);
    framebuffer_icon(ICON_PREVIOUS, 245, 174);
    framebuffer_icon(ICON_NEXT, 421, 174);
    /* The 108 × 30 button stays fixed even as its caption changes.
     * Without its picture, draw the blue face and top highlight. */
    if (!framebuffer_background(BACKGROUND_PLAYBACK_BUTTON, 279, 159)) {
        framebuffer_fill_rect(279, 159, 108, 30, ACCENT);
        framebuffer_fill_rect(280, 160, 106, 1, 0xfff6bc71);
    }
    /* A skip goes through Playing → Loading → Playing. Using Play in
     * the middle would move Cross three pixels right for a frame and
     * then back again. Keep Pause in both states, including repeated
     * skips. The status above the title still reports Loading until sound starts.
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
    /* A restored song is silent like Ready, but Cross continues from
     * the displayed time. Square clears that time and brings back Play. */
    const char *action = (state == PLAYBACK_IDLE || state == PLAYBACK_ERROR) && app_state.resume_seconds
        ? "Resume" : actions[state];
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
    framebuffer_text(left + 26, 170, action, BUTTON_TEXT);
    draw_device_status();
    draw_progress(track->duration, app_state.elapsed);
    /* A 20-pixel cell centered at 261 stays inside the 22-pixel footer. */
    framebuffer_icon(ICON_CIRCLE, 23, 261);
    framebuffer_icon(ICON_SQUARE, 218, 261);
    framebuffer_icon(ICON_SELECT, 417, 261);
    framebuffer_text(38, 257, "Browse", GRAY);
    framebuffer_text(233, 257, "Stop", GRAY);
    framebuffer_text(439, 257, "Exit", GRAY);
}
```

</details>

### [`song_badges`](../src/screens/song_badges.c#L27)

Try FLAC at 48 kHz. The first slot warns about CPU decoding, the middle shows 48k and the last shows FLAC. Highlighting the row picks a separate image for each slot.

The first Browse row begins at y = 51. Add ten to find its center.
A 10-pixel badge centered there occupies rows 56 through 65. Now
Playing puts the group below the album name. Without a chip, moving
the group left by 14 pixels puts the rate at x = 194 + 14 = 208,
level with the album name. An unknown rate leaves an empty slot.

<details>
<summary>Read the full function</summary>

```c
void song_badges(AudioFormat format, unsigned int rate, int selected, int x, int y) {
    /* Horizontal pixels relative to x, right edges excluded.
     * [0,12) chip    [14,34) speed    [36,56) type
     *    +6               +24              +46
     * A cleared track must not inherit the last song's format. */
    if (format == AUDIO_UNKNOWN) return;
    /* An M4A may contain Apple Lossless. Only a verified AAC stream
     * earns the AAC badge. Likewise an OMA needs a verified ATRAC header. */
    if ((format == AUDIO_AAC || format == AUDIO_ADTS ||
         format == AUDIO_AT1 || format == AUDIO_AT3 || format == AUDIO_AT3PLUS) && !rate) return;
    /* FLAC and MiniDisc reconstruct sound on the CPU. Plain WAV needs no such step. */
    if (format == AUDIO_FLAC || format == AUDIO_AT1) {
        framebuffer_icon(selected ? ICON_CPU_SELECTED : ICON_CPU, x + 6, y);
    }
    /* An unreadable header or a different rate leaves these pixels clear. */
    if (rate == 44100) {
        framebuffer_icon(selected ? ICON_RATE_44100_SELECTED : ICON_RATE_44100, x + 24, y);
    } else if (rate == 48000) {
        /* 48k means 48,000 stereo pairs per second at the channel. */
        framebuffer_icon(selected ? ICON_RATE_48000_SELECTED : ICON_RATE_48000, x + 24, y);
    }
    /* Keep the two states in separate drawings even for a light theme. */
    static const ThemeIcon badges[][2] = {
        [AUDIO_MP3] = {ICON_MP3, ICON_MP3_SELECTED},
        [AUDIO_FLAC] = {ICON_FLAC, ICON_FLAC_SELECTED},
        [AUDIO_WAV] = {ICON_WAV, ICON_WAV_SELECTED},
        [AUDIO_ADTS] = {ICON_AAC, ICON_AAC_SELECTED},
        [AUDIO_AAC] = {ICON_AAC, ICON_AAC_SELECTED},
        [AUDIO_AT1] = {ICON_AT1, ICON_AT1_SELECTED},
        [AUDIO_AT3] = {ICON_AT3, ICON_AT3_SELECTED},
        [AUDIO_AT3PLUS] = {ICON_AT3PLUS, ICON_AT3PLUS_SELECTED},
        [AUDIO_WMA] = {ICON_WMA, ICON_WMA_SELECTED}
    };
    framebuffer_icon(badges[format][selected != 0], x + 46, y);
}
```

</details>

### [`draw_cover`](../src/screens/now_playing.c#L165)

The photo starts at LCD position (19, 47). The shadow and border extend past
that square. The body PNG includes both. Its first row on page A lands at y = 31,
so row 16 in the PNG sits behind row 47 of the cover. If the page is
unavailable, draw the same layers with rectangles. A missing cover
leaves the placeholder in that space.

<details>
<summary>Read the full function</summary>

```c
static void draw_cover(const TrackInfo *track, int themed) {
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
    /* The body PNG already includes this complete stack. Recreate it
     * only for a missing page, keeping the picture at exactly (19, 47). */
    if (!themed) {
        framebuffer_fill_rect(COVER_X - 1, COVER_Y, COVER_SIZE + 4, COVER_SIZE + 4, 0xffd7d2cc);
        framebuffer_fill_rect(COVER_X - 1, COVER_Y - 1, COVER_SIZE + 2, COVER_SIZE + 2, 0xff908377);
        framebuffer_fill_rect(COVER_X, COVER_Y, COVER_SIZE, COVER_SIZE, 0xffe8e4df);
    }
    /* Sample only the visible square, skipping the rest of each row.
     * A missing pointer selects a text placeholder. */
    if (track->cover) {
        framebuffer_draw_region(COVER_X, COVER_Y, track->cover);
    } else {
        /* Pending, missing and unusable artwork all use this same fallback. No
         * file lookup runs during rendering. */
        framebuffer_text(77, 127, "PSPlayer", GRAY);
    }
}
```

</details>

### [`draw_progress`](../src/screens/now_playing.c#L205)

The audio thread knows how many seconds it has sent to the PSP. The total
length is a separate piece of text inside some MP3s. We can always show
elapsed time. We can only calculate a fraction when the total is known. That
is why you can see a moving clock beside an empty bar. The 350 × 10
track includes a one-pixel border. The 348-pixel fill begins at x = 66.
At halfway, 174 pixels of the interior still show the original PNG.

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
    /* Restore the gray track and its one-pixel border if the PNG
     * is absent. The moving fill has the same origin in either case. */
    if (!framebuffer_background(BACKGROUND_PROGRESS_TRACK, 65, 230)) {
        framebuffer_fill_rect(65, 230, 350, 10, 0xffb9aea6);
        framebuffer_fill_rect(66, 231, 348, 8, 0xffe7e4e1);
    }
    framebuffer_fill_rect(66, 231, width, 8, ACCENT);
    framebuffer_fill_rect(66, 231, width, 3, theme_colors[COLOR_PROGRESS_LIGHT]);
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
