# 003 · Now Playing and the one-song demo

## Four-tab navigation

Press R once on Now Playing. [Playlist](playlist.md) opens the collection. Press R
again to see Browse and once more for [Settings](functions/settings.md#return-to-now-playing).
The next press takes you back to Now Playing. L follows the same path
backwards. Circle on Now Playing jumps directly to Browse.

L and R sit above their respective sides of the console. Each has 40
pixels at its end of the header. The remaining 400 pixels give every
tab 100 pixels. Notifications belong at the bottom. Look for Art beside
the clock in Browse and Playlist, above the Settings controls and beside the Menu prompt in Now Playing.

```mermaid
flowchart LR
    A[Now Playing] -->|R| P[Playlist]
    P -->|R| B[Browse]
    B -->|R| S[Settings]
    S -->|R| A
    A -. Circle .-> B
```

Try the wrap by hand. Starting at Settings, the [input reader](functions/controls.md#controls_read)
turns a fresh R press into one tab movement. [Main](#update_current_screen)
adds one to screen 3. Dividing 4 by 4 leaves remainder 0, which selects
Now Playing. L adds three instead so the result stays nonnegative even
when starting at zero. The [drawing function](#render_current_screen)
uses that same number for the screen and the [underline](#tab_bar_render).

Playlist keeps its own highlight. Opening an album leaves Browse and
the playing queue alone. Confirming a song starts or toggles playback.
Both lists display the same clock. Settings keeps its own menu cursor. Try [the emulator check](003-playback-tests.md#checktabs)
to follow the same song through all four screens.

## Idle return

Leave the cursor on song 3 while song 1 plays. With the default delay,
after five seconds without
input, Browse fades through black to Now Playing. Song 1 keeps playing.
Press Circle and song 3 is still highlighted. The same timer applies to
an open album, custom playlist or queue. Highlighting an album on
the Playlist root leaves the root visible. The [same check](playlist-menu.md#file_browser_idle_allowed)
keeps Browse open at the music root. Pause at four seconds and the list stays open indefinitely.
After Resume you get the full delay again. Ready, Loading, Stopped,
a natural ending and a decoder error also keep the current tab visible.

```mermaid
flowchart TD
    A[Browse or Playlist] --> P{Music playing?}
    P -->|No| C
    P -->|Yes| G{Inside a loaded list?}
    G -->|No| C
    G -->|Yes| B{Button, HOLD, menu or warning?}
    B -->|Yes| C[Start a new wait]
    C --> A
    B -->|Five seconds quiet| D[Fade out for 150 ms]
    D -->|New input| C
    D -->|Black| E[Switch to Now Playing]
    E --> F[Fade in for 150 ms]
```

The [input reader](functions/controls.md#controls_read) counts a held
key and its release as activity. It still issues just one action per
press. [Main](#update_current_screen) passes activity to
[app_state_idle](#app_state_idle) before acting on the key. During the
transition the GPU draws one black rectangle with changing opacity.
The artwork spinner and playback clock never restart the wait.
Leaving the playing state resets it, even if an album is still selected.

Settings, Now Playing and the [START menu](playlist-menu.md) stay put.
Time spent on the keyboard never counts toward the next wait. Sleep and HOLD restart the selected wait.
The [Display category](functions/settings.md#return-to-now-playing) changes
the waiting time. Off skips the clock check entirely. The animation itself
still takes 300 ms for every enabled choice.

## Return to the last song

Play song 2 and switch tabs. Each screen draws the same [tab bar](#tab_bar_render).
Moving the highlight leaves the playing album alone. Stop resets the timer
and keeps the song. Every launch opens Now Playing. With no selection
the first screen says **No song selected**. Press Circle to browse.
Playback buttons have no effect on the empty view.
With loop off, [finishing the last song](playlist.md#after-the-last-song) clears the
selection and the shortcut. A later normal exit retires the saved path.
[Repeat playlist](playlist-menu.md#shuffle-and-loop) wraps to song 1
and saves `loop=1`. Repeat song restarts the current row and saves `loop=one`.

Choose Exit twice at 05:00. [Settings → Playback](functions/settings.md#playback-on-startup)
controls what happens next. Opening without a playlist skips the bookmark.
Restarting the playlist selects its first playable song. The last-song
choice looks up the saved filename and, for repeated entries, the saved
position. If adding a file changes an album's order, the cursor follows the
song. Now Playing opens silently. Press Cross to hear the selected song
from 00:00. Only an ordinary pause keeps the live playback position.

```mermaid
flowchart TD
    A[Start without a demo] --> P{Open without a playlist?}
    P -->|Yes| E
    P -->|No| B{Complete bookmark?}
    B -->|No| E[Empty Now Playing with Browse ready at music root]
    B -->|Yes| Q{Restart playlist?}
    Q -->|Yes| R{First playable song in saved list?}
    R -->|Yes| D
    R -->|No| E
    Q -->|No| C{Same album and filename?}
    C -->|No| E
    C -->|Yes| D[Pin album and load tags and cover]
    D --> F[Show Now Playing in silence]
    F -->|Cross| G[Start at zero]
    G --> H[Keep song and clock in RAM]
    H -->|Normal exit| I[Write store/session.ini once]
    H -->|Last song ends| L[Clear the selection in memory]
    L -->|Exit with old bookmark| M[Keep only the session heading]
    F -->|Exit without playing| J{Imported or edited?}
    J -->|Yes| I
    J -->|No| K[Leave the file alone]
```

Open `store/session.ini` after that exit. The clock field stays at zero for older readers.

```ini
[session]
path=ms0:/MUSIC/Album/Test tone.mp3
seconds=0
```

Try changing `seconds=0` to `seconds=118`. The selected song should
still appear at **00:00**. Only a matching path can restore the row.

For a saved mix or an edited album order, the same file also holds a
[private queue](playlist-menu.md#now-playing-is-independent). Under
`[queue]`, `origin` names the source, `position` counts from 1 and keys
`item001`, `item002` and so on hold the full paths in playback order.
An explicit playlist save never changes which file the player reads
for the next session.

The installed game keeps the file under its own folder. PSPLink uses the
PC's `tmp/store/`. The filename keeps the exact bytes returned by the
filesystem. For a Japanese path from a Shift JIS card, use that encoding
in the editor. A font that shows question marks can still reopen the file.

When opening a saved queue, [session_scan](#session_scan) tries the INI first. Only a missing
INI permits a [one-time import](#read_old_session) from `session.bin`.
Both old tab letters work. A successful normal exit closes the written
INI before removing the old file. A failed import write leaves the binary
in place. A broken INI takes precedence over a stale binary.

Playback and browsing update RAM only. A silent Left or Right on
Now Playing changes the chosen song. Moving the Browse highlight
leaves it alone. A silent visit without edits
leaves an existing INI untouched. Exit after confirmed playback writes once,
even if you played a different song for exactly the same number of seconds.
A forced shutdown skips the save. A card failure during an ordinary
overwrite can leave a partial file.

### Earlier seek implementation

The decoder still accepts offsets internally. The queue, startup and wake
paths always pass zero. The notes below describe earlier offset tests.

[Resuming an MP3](playback-review.md#resume_start) uses the decoder's existing
16 KiB input area only after Play. On a constant-rate song with a usable
[Info record](playback-review.md#info_start), jump near the saved second and
verify ten silent packets and the first audible one. Otherwise walk the
headers in order. That scan can still take longer for a later bookmark.

Some packets need bytes from earlier ones. After jumping to 03:14 in Avant,
the first silent packet asks for 470 bytes from before the jump. The player
[prepares the missing history](playback-review.md#prime_history) only in RAM.
It keeps the compressed data for later packets. The music file and the
bookmark format stay unchanged. Protected packets keep their checksum and
original data. See the [timings on a PSP-3000](003-playback-tests.md#mp3-resume-delay).

## Demo

**Start here.** The demo opens with one track selected and the speakers
silent. Pressing Cross starts the audio worker. The screen then shows progress
without reopening the song or cover on each frame.

This records the existing prototype. The [first release](first-release.md)
also calls for features that are still pending, including embedded artwork. The [persistent folder cache](006-artwork.md) runs during startup.

## Two requests for one song

In Now Playing, press Right on song 2 of a folder. You can see the number change to 3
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
| End | Advance on natural completion. Repeat song replays the current row. Repeat playlist wraps at the end. Off clears the completed queue. | Main loop and queue |

A file that opens can still fail to decode. The UI distinguishes **Ready**
from **Playing** because these are separate steps. See the
[control table](../README.md#try-it-in-ppsspp) and
[test recording](../tests/fixtures/README.md).

## Startup and input

Expand each function to read the implementation. The name above each
excerpt links to the same function in the source file.

### [`session_scan`](../src/state/session.c#L139)

Opening without a playlist skips this read. Otherwise [read the text](#read_session_ini) or import the old bookmark if the text file is missing.
For `ms0:/MUSIC/Album/B.mp3`, temporarily replacing the last slash with
a zero lets the worker copy just `ms0:/MUSIC/Album`. Put the slash back
so the next step can look up B.mp3. A path like `ms0:/MUSIC/../PSP`
fails before the worker sees it.

<details>
<summary>Read the full function</summary>

```c
int session_scan(void) {
    /* No song is eligible for an exit save until the scan confirms it. */
    remembered = imported = played = had_bookmark = 0;
    /* Opening without a playlist skips even the playlist scan. Keep any previous
     * file on a quiet visit. If a new queue finishes, clear the old
     * entry so it cannot return when the preference changes again. */
    if (app_state.startup == START_EMPTY) {
        had_bookmark = 1;
        return 0;
    }
    int legacy = 0; /* Only mark an import after the old path passes validation. */
    FILE *file = fopen(BOOKMARK, "rb");
    /* Only a missing INI calls for migration. Leave an inaccessible
     * file alone, even if an older bookmark still exists. */
    if (!file && errno == ENOENT) {
        file = fopen(OLD_BOOKMARK, "rb");
        legacy = file != NULL;
    }
    /* A new installation has no listening history to restore. */
    if (!file) return 0;
    int valid = legacy ? read_old_session(file) : read_session_ini(file);
    char origin[MUSIC_PATH_SIZE]; /* Label retained for the Now Playing shortcut. */
    /* Keep one spare letter beyond "one" and its terminator, so a longer
     * value such as "ones" cannot be shortened into a valid setting. */
    char loop[5];
    saved_loop = REPEAT_OFF;
    /* Binary saves predate repeat. Missing or unknown words leave it off. */
    if (valid && !legacy && !fseek(file, 0, SEEK_SET) &&
        storeReadString(file, "session", "loop", loop, sizeof(loop))) {
        /* Keep reading the original playlist switch on older cards. */
        if (!strcmp(loop, "1")) saved_loop = REPEAT_PLAYLIST;
        /* Only this exact word can keep a single song playing indefinitely. */
        else if (!strcmp(loop, "one")) saved_loop = REPEAT_ONE;
    }
    saved_row = 0;
    /* Older saves have only a path and seconds. An optional queue
     * identifies which occurrence to choose if that path repeats. */
    if (valid && !legacy && !fseek(file, 0, SEEK_SET) &&
        storeReadString(file, "queue", "origin", origin, sizeof(origin))) {
        char number[4]; /* 128 plus the string terminator. */
        /* Three decimal digits cannot overflow the position counter. */
        if (!fseek(file, 0, SEEK_SET) &&
            storeReadString(file, "queue", "position", number, sizeof(number))) {
            /* Accumulate one digit per pass until the value ends. */
            for (int i = 0; number[i]; ++i) {
                /* Malformed positions fall back to the ordinary album. */
                if (number[i] < '0' || number[i] > '9') {
                    saved_row = 0;
                    break;
                }
                saved_row = saved_row * 10 + number[i] - '0';
            }
        }
    }
    fclose(file);
    /* A partial path or an extra line inside a name is never a song. */
    if (!valid || strpbrk(song, "\r\n")) return 0;

    /* All paths must be safe before starting any directory or queue scan. */
    if (!session_music_path(song)) return 0;
    char *slash = strrchr(song, '/');
    /* A stored path could reappear on restart after the final song. */
    had_bookmark = 1;
    imported = legacy;
    /* RAM_QUEUE reads only the fixed session file. The origin is a
     * label for this order and can never redirect the worker to a file. */
    if (saved_row > 0 && saved_row <= FOLDER_CAPACITY && origin[0])
        return file_worker_scan(folder_queue_scan_target(NULL), origin, RAM_QUEUE);
    /* Temporarily end the path at the last slash. The file worker copies
     * the directory, so we can immediately put the full path back. */
    *slash = 0;
    int queued = file_worker_scan(folder_queue_scan_target(NULL), song, BROWSE_FOLDER);
    *slash = '/';
    /* A rejected path leaves no work to wait for. */
    return queued;
}
```

</details>

### [`session_restore`](../src/state/session.c#L229)

Suppose Added.mp3 now sorts before B.mp3. Restart playlist takes the first song. Last song still selects B by name. Both begin at zero, even with a leftover time in the INI.

<details>
<summary>Read the full function</summary>

```c
int session_restore(const MusicFolder *album) {
    /* session_scan checked the slash. Compare exactly the bytes before
     * it so a directory named Piano cannot match PianoLive. */
    const char *slash = strrchr(song, '/');
    size_t length = slash - song;
    /* Match the complete path even for two albums containing 01.mp3.
     * On a private queue prefer the saved occurrence. If a missing song
     * shifted later entries, fall back to the first matching full path. */
    if (album->notice) return 0;
    int match = -1; /* No row found yet. Row zero is a legitimate match. */
    /* Inspect each playable row once, stopping at the desired occurrence. */
    for (int row = album->directories; row < album->count; ++row) {
        const char *parent = album->parents[row] ? album->parents[row] : album->path;
        /* The loop starts after all subfolders. Its first pass is song 1.
         * A folder scan can fall back to the music root when an album
         * disappears. Never pick an unrelated song there. A saved queue
         * already has its own order and may span several folders. */
        if (app_state.startup == START_FIRST) {
            /* Only a plain folder must match the old song's directory. */
            if (album->kind != RAM_QUEUE &&
                (strlen(parent) != length || memcmp(parent, song, length))) return 0;
            /* The old path has served its purpose. Reuse that storage
             * for the selected track, including its own parent directory.
             * A truncated path could name a different file, so reject it. */
            int size = snprintf(song, sizeof(song), "%s/%s", parent, album->entries[row].name);
            /* Leave the queue empty if the complete name did not fit. */
            if (size < 0 || (size_t)size >= sizeof(song)) return 0;
            match = row;
            /* No later occurrence can be the first playable song. */
            break;
        }
        /* A filename alone cannot identify a track from another album. */
        if (strlen(parent) != length || memcmp(parent, song, length) ||
            strcmp(album->entries[row].name, slash + 1)) continue;
        /* Keep the earliest fallback unless we found the exact saved row. */
        if (match < 0) match = row;
        /* A normal folder has unique filenames and needs no tie breaker. */
        if (album->kind != RAM_QUEUE || row + 1 == saved_row) {
            match = row;
            break;
        }
    }
    /* A missing track leaves both the speakers and the player empty. */
    if (match >= 0) {
        /* Ask for metadata first. A failed request must leave the queue
         * empty. A completed scan always supplies a queue-owned list. */
        if (!file_worker_track(song) || !folder_queue_select(album, match)) return 0;
        /* A mixed queue is never a directory. Browse will ask for
         * its own listing when the listener opens that tab. */
        if (album->kind == BROWSE_FOLDER) file_browser_accept(album, match);
        /* Only this successfully reopened queue owns the saved flag.
         * A missing folder must not turn looping on for the next album. */
        app_state.repeat = saved_loop;
        remembered = 1;
        /* Main waits for the labels so the filename never flashes first. */
        return 1;
    }
    /* Removed or renamed song. Let main open the root instead. */
    return 0;
}
```

</details>

### [`session_remember`](../src/state/session.c#L297)

A confirmed start copies the path. A silent selection also copies it.
For example, if a paused mix moves to song 3, the path saved on exit
must identify song 3 for the mix itself to be written.
After the last song, main calls again
with an empty queue. Now played is true but remembered is false. That
distinguishes an album that ended from a silent first launch. A failed
open never changes this decision.

<details>
<summary>Read the full function</summary>

```c
void session_remember(void) {
    /* Main also calls here after clearing a completed queue. Leave
     * played set even after removing a restored song before pressing Play.
     * This lets exit distinguish an intentionally cleared queue from a quiet
     * launch. If a new song fails to open, the old one stays forgotten. */
    if (!app_state.queue.count) {
        played = 1;
        remembered = 0;
        return;
    }
    /* The queue constructs the full original name even if the listener
     * has navigated elsewhere. Ignore the development demo. */
    folder_queue_path(song);
    remembered = song[0] && strcmp(song, "demo/track.mp3");
    /* Exit must record this path even if both songs stopped at 00:00. */
    played = remembered;
}
```

</details>

### [`session_save`](../src/state/session.c#L324)

Pause at 05:00 and exit from Browse. The saved path identifies the song and `seconds=0` keeps older readers compatible. A quiet launch without an edit leaves the file untouched. A finished queue still clears the bookmark.

<details>
<summary>Read the full function</summary>

```c
void session_save(void) {
    /* After the final song, replace an existing bookmark with an empty
     * section. A missing path opens the empty player and the INI keeps
     * any older binary save from taking priority. Opening without a playlist skipped
     * the read, so it assumes an old path might exist. In that mode a
     * new queue reaching its end also writes the empty heading. Stop
     * keeps remembered set for replay. */
    int clear = played && !remembered && had_bookmark;
    /* A line break in a real path would introduce unintended INI keys. */
    if (!clear && (!remembered || strpbrk(song, "\r\n"))) return;
    /* A visit without playback or edits leaves even a legacy clock
     * untouched. A pending binary import still needs its first text save. */
    if (!imported && !played) return;

    FILE *file = fopen(BOOKMARK, "wb");
    /* A read-only installation must still be able to close the player. */
    if (!file) return;
    /* The path is data for %s, so a percent sign in a title is literal.
     * Keep seconds=0 so older players can still read the same selection. */
    int written = clear ? fputs("[session]\n", file) : fprintf(file, "[session]\npath=%s\nseconds=0\n", song);
    const MusicFolder *queue = folder_queue_current();
    /* Write loop only for the queue that actually supplied this song.
     * Absence means off, so older bookmarks keep their original shape. */
    if (!clear && written >= 0 && queue && app_state.repeat != REPEAT_OFF) {
        char current[MP3_PATH_SIZE]; /* Full name distinguishes equal titles in different albums. */
        folder_queue_path(current);
        /* A failed change of album can leave an older confirmed bookmark. */
        if (!strcmp(current, song)) {
            /* Keep the old playlist value readable by existing installations. */
            const char *line = app_state.repeat == REPEAT_ONE ? "loop=one\n" : "loop=1\n";
            written = fputs(line, file);
        }
    }
    /* After a failed Play the last confirmed song might belong to
     * another list. Only attach rows for the song that actually started. */
    if (written >= 0 && !clear && queue &&
        (queue->kind == RAM_QUEUE || queue->kind == CUSTOM_LIST)) {
        char current[MP3_PATH_SIZE];
        folder_queue_path(current);
        /* Save only complete rows matching this bookmark. Keep repeat
         * positions, even when multiple entries have identical paths. */
        if (!strcmp(current, song)) {
            written = fprintf(file, "[queue]\norigin=%s\nposition=%d\n", queue->path, app_state.queue.position);
            /* Stream one numbered row at a time and stop on a short write.
             * Each private or custom row owns its real album directory. */
            for (int i = 0; written >= 0 && i < queue->count; ++i)
                written = fprintf(file, "item%03d=%s/%s\n", i + 1, queue->parents[i], queue->entries[i].name);
        }
    }
    /* Close even on a short write. During migration, remove an incomplete
     * new file so the old bookmark can be tried again next time. */
    if (fclose(file) != 0 || written < 0) {
        /* Only a migration started with no existing INI to preserve. */
        if (imported) remove(BOOKMARK);
        return;
    }
    /* A successful import leaves one live bookmark. If the card refuses
     * deletion, startup still gives the new INI priority. */
    if (imported) remove(OLD_BOOKMARK);
}
```

</details>

### [`main`](../src/main.c#L517)

Imagine pressing POWER immediately after the restored song appears.
Main starts with a short system lock while the [guard connects](volume-startup.md#psp_status_init).
The first usable screen begins the final half second of protection.
Later redraws never prolong it. The firmware owns the switch before main runs.

Try changing tabs while the Art dots move. The same main loop updates
the [dots in the footer](#render_art_status) on all four screens. A late picture reply changes only the address
of the cover, leaving a playing song's labels and time intact.

Before the first track, [connect the volume reader](volume-startup.md#psp_status_init).
Its user call stays valid until [the last screen update](volume-startup.md#psp_status_shutdown).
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
before drawing its labels. Browse images first transfer when the listener opens Browse.

Main starts the [file worker](005-file-worker.md) and requests the demo.
On a miss it checks the saved album and requests its track details.
The HOME callback can end startup during any of these requests. Once the first screen is known,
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
	/* is_running starts at 1. Exit changes it to 0. The PSP can also ask us
	 * to quit through a separate function, called a callback. */
	int is_running = 1;

	/* The PSP can deliver a locked press at unlock. Keep the lock
	 * only while connecting the callback and the guard that can ignore
	 * that press. A low or unknown battery must stay free to sleep. */
	int launch_lock = scePowerIsLowBattery() == 0 && scePowerLock(0) == 0;
	/* Read the small verification table before the first service asks
	 * for a PRX. Only the worker will write it after the startup scan. */
	package_begin();
	/* Connect the guard before starting the thread that reports POWER.
	 * An early switch message must never reach a half-loaded adapter. */
	psp_status_init();
	psp_setup_callbacks();
	/* Release our own lock even if the module was missing. Never ask
	 * the PSP to release another service's lock after a failed call. */
	if (launch_lock) scePowerUnlock(0);
	/* Remember the app folder before starting the workers. The startup
	 * guard now covers this, the display, settings and session restore. */
	pcm_init();
	int launching = 1; /* Clear once after the first usable frame. */
	/* Zero uses the PSP's usual controller timing. Screens receive
	 * actions derived from buttons and the D-pad. Digital mode leaves out
	 * the stick coordinates that no control uses. */
	sceCtrlSetSamplingCycle(0);
	sceCtrlSetSamplingMode(PSP_CTRL_MODE_DIGITAL);
	/* Install both button maps before any screen asks for a prompt.
	 * Only new presses use them. The HOLD latch remains a system bit. */
	controls_load();

	/* Check mandatory Classic before reading any theme preference.
	 * The repair screen can therefore never depend on Dark Mode. */
	char picture[96]; /* Kept alive while the repair screen borrows a name. */
	const char *problem = installation_problem(picture);
	/* A broken installation must not create settings or change the bookmark.
	 * Choose one complete design before uploading the first pixel. */
	if (!problem) {
		initSettingsState();
		theme_cache_select();
	}

	/* All screens share the same resources. Initialization prepares
	 * the font and loads one theme before any screen draws.
	 *
	 *    Main RAM                         VRAM
	 *    128 KiB shared font atlas        A and B, 272 KiB each
	 *    32 KiB command list              including two margin sheets
	 *    16 KiB buttons ──── upload ────→ margin A, then free RAM copy
	 *    16 KiB symbols ──── upload ────→ margin B, then free RAM copy
	 *    16 KiB formats ──── upload ────→ after page B, then free RAM copy
	 *    Menu 128 KiB ────── upload ────→ after badges, then free RAM copy
	 *    Browse 152 KiB ──── when shown → shared page A, 256 KiB
	 *    Player 317 KiB ──── when shown → same A and page B, 64 KiB
	 *    Keep both sources and 56 bytes of colors until shutdown.
	 *
	 * Short key labels keep Exit readable even without Classic. */
	framebuffer_init();
	/* System follows the PSP unless a previous exit saved an override.
	 * Load all labels before the first frame, including missing icons. */
	language_init();
	/* A partial install must not start the worker or save an empty queue
	 * over a real bookmark. Only graphics and system services need cleanup. */
	if (problem) {
		require_repair(problem);
		psp_status_shutdown();
		framebuffer_shutdown();
		sceKernelExitGame();
		return 0; /* A test wrapper may return instead of leaving the process. */
	}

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
		 *    saved album scan → saved song details → Now Playing
		 *         ↓ missing or stale
		 *    empty Now Playing, music root prepared for Browse
		 *
		 * Keep polling once per turn so HOME works during a slow scan. */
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
				} else if (reply->opened) {
					/* The standalone demo keeps its own silent launch path. */
					folder_queue_prepare_demo(&reply->track);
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
		 * variable directly. Its separate return value tells us whether the listener
		 * confirmed Exit. */
		/* Keep the old phase for this turn so the screen goes black once,
		 * even if the next hour of music changes the clock 3,600 times. */
		HoldPhase previous = app_state.hold;
		is_running = update_current_screen(&redraw, preparing);
		/* HOME also works while we check for the demo. Break goes to
		 * the cleanup calls after the loop, skipping the rest of this turn. */
		if (!is_running || psp_exit_requested()) break;
		/* Send one black picture, then leave the panel under system control.
		 * The visible clear covers [0,480) × [0,272), leaving both
		 * hidden icon sheets untouched for the first frame on unlock. */
		if (app_state.hold == HOLD_DARK && previous != HOLD_DARK) {
			framebuffer_begin_frame();
			framebuffer_clear(0xff000000);
			framebuffer_swap_buffers(NULL);
		}
		/* While the first file is still being checked, wait for the next
		 * display refresh. continue goes straight back to the while condition.
		 * We can check HOME again without trying to draw a screen too early. */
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
			/* Save only a song whose audio worker confirmed playback. */
			session_remember();
		}
		/* A natural end normally advances to the next song. A manual
		 * Stop, a failed decoder and Right on the last row never enter
		 * this branch. Each keeps the selection available to retry. */
		if (status == PLAYBACK_FINISHED) {
			/* At 8 of 8 repeat can request 8 or 1. Otherwise the worker has
			 * released the channel with no successor. Return to Ready,
			 * clear the shortcut and retire the bookmark in RAM only. */
			if (!folder_queue_skip(1)) {
				mp3_stop();
				folder_queue_clear();
				file_browser_queue_ended();
				session_remember();
			}
			/* Draw either the successor or the empty player this frame. */
			status = mp3_state();
			redraw = 1;
		}

		/* Apply file results after selection changes. A newer request
		 * invalidates old work before it can reach the visible state. */
		/* Accept a cached list or its replacement before handing the
		 * worker another job. A hidden tab will draw it on the next visit. */
		if (file_browser_refresh() && app_state.active_screen == PLAYLIST) redraw = 1;
		/* No file reply is needed to report a missing dictionary. If the
		 * warning just appeared or cleared, refresh even a paused menu. */
		int had_warning = file_worker_problem() != NULL;
		const FileResult *files = file_worker_poll();
		/* A hidden Settings tab will already draw on the next visit. */
		if (app_state.active_screen == SETTINGS && had_warning != (file_worker_problem() != NULL))
			redraw = 1;
		/* The last swap finished before this poll. Main can now replace
		 * a theme page without racing the GPU or changing the song. */
		if (files && files->design) {
			/* Nothing draws between these uploads. On failure the worker
			 * already freed its copies and the old display remains intact. */
			if (files->design > 0) {
				/* Visit each sheet once. The installer keeps tab images in
				 * RAM and frees the icon buffers after copying into VRAM. */
				for (int i = 0; i < THEME_COUNT; ++i)
					framebuffer_install_theme(i, files->pages[i]);
			}
			psp_status_guard(0, GUARD_ART_READY); /* Include the last upload in the guard. */
			settings_screen_theme_done(files->design > 0);
			redraw = 1;
		} else if (files && files->theme_data) {
			/* Ordinary cache work can still replace just one edited sheet. */
			framebuffer_install_theme(files->sheet, files->theme_data);
			redraw = 1;
		} else if (files && files->edit) {
			/* Only a finished edit can add or release a playlist name. */
			file_browser_edit_done(files->edit);
			redraw = 1;
		} else if (files && files->tile_only) {
			/* Only Playlist displays these small squares. */
			if (app_state.active_screen == PLAYLIST) redraw = 1;
		} else if (files && files->art_only) {
			/* A late conversion can replace a visible cover only while
			 * a song is selected. Keep the empty player free of old art. */
			if (app_state.queue.count) app_state.track.cover = files->track.cover;
			/* Browse has no cover to refresh. */
			if (app_state.active_screen == AUDIO_PLAYER) redraw = 1;
		} else if (files && files->folder) {
			/* Only a new listing chooses a row. While the reader checks
			 * speeds the listener may already have scrolled to song 9. */
			if (!files->badges_only) file_browser_accept(files->folder, 0);
			/* Remember the listing while away from Files, but redraw it
			 * only when its rows are visible. */
			ActiveScreen tab = files->folder->kind == BROWSE_FOLDER ? FILE_BROWSER : PLAYLIST;
			/* A late answer cannot move the listener back to another tab. */
			if (app_state.active_screen == tab) redraw = 1;
		} else if (files && app_state.queue.count) {
			/* A short last song can end before its labels arrive.
			 * Accept the answer only while there is still a selection. */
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

		/* Sample the worker once per turn. A change back to zero erases
		 * the dots. The normal HOLD check below still keeps the LCD dark. */
		/* A directory has no known total until it closes. Move one dot
		 * every eighth of a second, just as during artwork conversion.
		 * The remainder gives 0..7. Adding one leaves zero for idle. */
		/* A confirmed rebuild includes short gaps between pictures.
		 * Keep the dots moving across them. The final transition to
		 * zero redraws the result even on a paused Settings screen. */
		unsigned int phase = file_worker_indexing() || file_worker_cache_status() == CACHE_BUSY ?
		    1 + (sceKernelGetSystemTimeLow() / 125000u) % 8 : cover_spinner();
		/* Skip duplicate samples of the same dot to save a full frame. */
		if (phase != app_state.art_phase) {
			app_state.art_phase = phase;
			redraw = 1;
		}
		/* Zero keeps invisible timer ticks from triggering a redraw. */
		unsigned int elapsed = 0;
		/* Browse hides the clock while idle or in error. Now Playing
		 * also shows progress when paused. */
		if (app_state.active_screen == AUDIO_PLAYER ||
		    (status != PLAYBACK_IDLE && status != PLAYBACK_ERROR)) {
			/* The worker clock already returns zero for idle and failed songs. */
			elapsed = mp3_seconds();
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
			/* Both lists show the same clock. Settings has no timer. */
			if (app_state.active_screen != SETTINGS) redraw = 1;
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
			/* HOLD takes priority and uses the designer's fixed opacity.
			 * For a tab transition keep only the low 24 color bits. The
			 * timer supplies the high byte so a fade can reach full cover
			 * regardless of its color. Neither effect changes the backlight. */
			unsigned int overlay = app_state.hold == HOLD_DIM ? theme_colors[COLOR_HOLD_DIM] :
			                       (theme_colors[COLOR_FADE] & 0x00ffffffu) |
			                       ((unsigned int)app_state.fade_alpha << 24);
			/* An opacity of zero would leave every pixel untouched. */
			if (overlay >> 24) {
				framebuffer_fill_rect(0, 0, PSP_SCREEN_WIDTH, PSP_SCREEN_HEIGHT, overlay);
			}
			framebuffer_swap_buffers(playlist_menu_overlay);
			/* We reached this swap only after the session reply. The
			 * first usable picture starts 500 ms of extra protection.
			 * Later frames must never keep extending that interval. */
			if (launching) {
				psp_status_guard(0, GUARD_INTERACTIVE);
				launching = 0;
			}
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
	/* No screen will poll the meter after this point. Stop its user
	 * module before releasing the reader that answers its calls. */
	psp_status_shutdown();
	/* The selected song and clock survive worker cleanup. This is
	 * the only save in a run, including an exit requested by the PSP. */
	session_save();
	/* The timer file is independent of the song. A write failure
	 * cannot keep the user from closing the player. */
	settings_save_display();
	/* A preview, failed load or switch back to the original writes nothing. */
	settings_save_theme();
	/* Opening Playback never writes to the card. Commit its choice
	 * even if the listener left Now Playing empty for this session. */
	settings_save_playback();
	/* Keep switch preferences separate from the current queue. */
	settings_save_hold();
	/* Even without a selected song, keep an explicit language change. */
	language_save();
	/* No worker is editing files now. Save all button exchanges together. */
	controls_save();
	/* Finish the last drawing commands before returning to the system. */
	framebuffer_shutdown();
	sceKernelExitGame();
	/* Normal completion if the system exit call returns to us. */
	return 0;
}
```

</details>

### [`folder_queue_prepare_demo`](../src/audio/folder_queue.c#L120)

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
    MusicFolder *demo = folders[0];
    strcpy(demo->path, "demo");
    strcpy(demo->entries[0].name, "track.mp3");
    demo->count = 1;
    order = demo;
    app_state.track = *info;
    app_state.queue = (QueueSelection){.position = 1, .count = 1};
}
```

</details>

### [`service_sleep`](../src/main.c#L101)

Pause Kaizin at 00:25 and flick POWER. Main remembers the selected song
and that it should stay quiet. It closes audio and lets the file reader
finish its current job. Only a successful cleanup can justify replacing
a sleep request the guard already declined.

The first notice saves the clock before shutdown hides it. On wake the
paused track stays quiet at 00:25. If you were listening, the worker
reopens the same song near 00:25. Without a wake signal, count the full
2.5 seconds from the end of preparation. Spending 200 ms closing audio
should never shorten that recovery time to 2.3 seconds.

<details>
<summary>Read the full function</summary>

```c
static int service_sleep(int *redraw) {
	/* Only the main thread uses these values. Zero means there is no
	 * interrupted session. A duplicate notice must preserve the original intent. */
	static int waiting;
	static PlaybackState before; /* Playing resumes, Paused waits for Play. */
	static unsigned int second; /* A RAM bookmark for this sleep cycle only. */
	static unsigned int began; /* Start of the current wait, in microseconds. */
	static unsigned int wake; /* Wake stages seen since the last sleep notice. */
	unsigned int events = psp_take_power_events();
	/* The usual path needs no clock query or audio operation. */
	if (!waiting && !(events & PLAYER_SLEEP)) return 0;

	/* Remember whether sound should return before asking the worker
	 * to stop. A second notice must leave this decision alone. */
	if (!waiting) {
		/* Shutdown will change the status and hide the clock. Copy both
		 * first so a pause at 00:25 survives without writing to the card. */
		before = mp3_state();
		second = mp3_seconds();
		/* Remember this choice just once. A second notification after
		 * stopping audio would otherwise replace Playing with Idle. */
		waiting = 1;
	}
	/* A switch press and the actual suspend can arrive separately.
	 * Answer both, keeping the original selection. A second sleep while
	 * storage is settling cancels any earlier permission to restart. */
	if (events & PLAYER_SLEEP) {
		wake = 0;
		/* The previous frame already finished its GPU commands at swap.
		 * Main now submits no new drawing or file jobs. Join even when
		 * Ready is visible because Stop can still be closing the file.
		 * Wait for file work even if audio is slow. A combined wake
		 * cancels the explicit request. */
		int audio_ready = mp3_shutdown();
		int files_ready = file_worker_prepare_sleep();
		psp_sleep_prepared(audio_ready && files_ready && events == PLAYER_SLEEP);
		/* If no wake notice arrives, give storage the full recovery
		 * interval. Time spent closing audio or inside the suspend
		 * request cannot count as time waiting for the card to return. */
		began = sceKernelGetSystemTimeLow();
	}
	/* Start the storage wait on the first wake signal. If completion
	 * comes 700 ms later, storage has already had the initial 500 ms.
	 * A duplicate notice must not push the deadline farther away. */
	unsigned int now = sceKernelGetSystemTimeLow();
	unsigned int stages = events & (PLAYER_WAKE | PLAYER_WAKE_COMPLETE);
	/* A combined sleep and wake also starts here, after audio cleanup. */
	if (!wake && stages) began = now;
	wake |= stages;

	/* The SDK warns that completion may arrive with a much later event.
	 * Allow a second for an early signal alone. With neither signal keep
	 * the previous 2 s fallback plus 0.5 s for the Memory Stick. */
	unsigned int delay = wake ? 1000000u : 2500000u;
	/* Even a completed wake gets at least half a second from first notice. */
	if (wake & PLAYER_WAKE_COMPLETE) delay = 500000u;
	/* Unsigned subtraction measures elapsed microseconds even across a
	 * clock wrap. Yield for 20 ms, then let main check for exit or a new
	 * power message before spending more time here. */
	if (now - began < delay) {
		sceKernelDelayThread(20000);
		return 1;
	}
	/* Ignore any more wake notices until a fresh sleep starts a cycle. */
	waiting = 0;
	/* Even if firmware skipped the wake notices, the next POWER press
	 * now belongs to a new song shutdown and may need its own lock. */
	psp_sleep_finished();
	/* Retry cleanup if the pre-sleep wait expired during a driver call.
	 * A slow close retains ownership until mp3_update can collect it. */
	mp3_shutdown();
	/* A failed open leaves the selection available for a manual retry.
	 * Keep a paused song silent and never start audio on the way out. */
	if (!psp_exit_requested()) mp3_wake(before, second);
	/* Time spent asleep does not count as reading a folder. Restart
	 * the selected delay and remove any shade left from before sleep. */
	app_state_idle(1, sceKernelGetSystemTimeLow());
	/* The screen may have lost its picture. Redraw even a paused tab. */
	*redraw = 1;
	return 0;
}
```

</details>

### [`update_current_screen`](../src/main.c#L198)

Cross opens an album or selects a song inside it. If we acted on every
reading of a held button, one long press could do both. We remember which
buttons were already down and pass along only the ones that just went down.

The switch gets checked before any tab. Changing the lock phase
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
The same separation lets Right skip in Now Playing. In Browse, main
leaves Right for the folder handler, even while a track is playing.
The function returns whether the application should continue. Its pointer
parameter lets the caller keep a pending redraw while input adds another
reason to draw. Ignored input leaves that flag untouched.
The [device poll](003-device-status.md#now_playing_poll) receives the
confirmed position of HOLD. If the latch briefly reads open during
dimming, the [input reader](functions/controls.md#controls_read) keeps
reporting locked. Main retains the padlock and the same dimming deadline.

```c
static int update_current_screen(int *redraw, int preparing) {
	/* Sony reads the controller while typing. Give its dialog a new
	 * frame even if the player would have to wait for a button sample.
	 * The menu consumes the first reading after the keyboard closes. */
	if (playlist_menu_typing()) {
		*redraw = 1;
		return 1;
	}
	/* Actions, activity and HOLD all come from this one reading. */
	InputSample input;
	/* A failed read cannot establish idleness. Wait for a good sample. */
	if (!controls_read(&input, playlist_menu_active())) return 1;

	/* The switch belongs to all tabs. Skip the clock read during normal
	 * use. A confirmed release also comes here to cancel the timer. */
	if (input.hold || app_state.hold != HOLD_OPEN) {
		/* Share one microsecond reading between the screen and sound keys. */
		unsigned int now = sceKernelGetSystemTimeLow();
		HoldPhase next = controls_hold_phase(app_state.hold, input.hold, now);
		/* Keep listening after the screen goes black. A new lock first
		 * discards any key held over from ordinary unlocked operation. */
		if (input.hold) psp_status_hold_sound(app_state.hold == HOLD_OPEN, now);
		/* Even a paused tab needs one fresh picture on lock or unlock. */
		if (next != app_state.hold) *redraw = 1;
		app_state.hold = next;
		/* Nothing is visible. Leave device labels until we wake up. */
		if (next == HOLD_DARK) return 1;
	}

	/* A single number can contain several actions, one per bit. */
	unsigned int actions = input.actions;
	/* A menu consumes the entire reading. In particular SELECT belongs
	 * to the keyboard while typing and L cannot switch the tab behind
	 * a deletion prompt. Restart the idle delay on every modal turn. */
	if (playlist_menu_active()) {
		app_state_idle(1, sceKernelGetSystemTimeLow());
		/* The menu captured its row at START. A quiet turn may now
		 * release the opening key or deliver the finished text. */
		if (playlist_menu_update(actions, 0, input.active)) *redraw = 1;
		/* A confirmed Exit and the PSP HOME callback share the same
		 * flag. Leave before drawing another frame in either case. */
		return !psp_exit_requested();
	}
	/* We still read the controller above so holding Cross through startup
	 * cannot accidentally start the demo when it appears. */
	if (preparing) return 1;

	/* Only a timed tab or the last part of a fade needs a clock read.
	 * A held key, its release or an incomplete listing gives the user
	 * the full delay once the screen is available. */
	if (app_state.fade_alpha || (app_state.return_seconds &&
	    (app_state.active_screen == FILE_BROWSER || app_state.active_screen == PLAYLIST))) {
		/* At a root, keep resetting the clock even if a song plays.
		 * Once the fade has switched tabs, allow Now Playing to finish
		 * appearing without asking about the list we just left. */
		int busy = input.active || (app_state.active_screen != AUDIO_PLAYER &&
		                            !file_browser_idle_allowed());
		/* Run before dispatch. A press cancels the shade on the tab
		 * that received it, including one that has no action bound. */
		if (app_state_idle(busy, sceKernelGetSystemTimeLow())) *redraw = 1;
	}

	/* The enum follows the labels from left to right. Adding three
	 * positions on a four-tab bar is the same as going left once.
	 * Taking the remainder wraps Settings + R back to Now Playing. */
	if (actions & (ACTION_TAB_LEFT | ACTION_TAB_RIGHT)) {
		/* A return visit should show the live controls without the bold
		 * edits or confirmation from the previous visit. */
		if (app_state.active_screen == SETTINGS) settings_screen_reset_feedback();
		unsigned int step = actions == ACTION_TAB_LEFT ? SCREEN_COUNT - 1 : 1;
		app_state.active_screen = (app_state.active_screen + step) % SCREEN_COUNT;
		/* Keep an existing cursor. A demo can reach Browse without
		 * having scanned any music folders yet. */
		if (app_state.active_screen == FILE_BROWSER) file_browser_resume();
		*redraw = 1;
		/* Finish here so the new screen never acts on the same press. */
		return 1;
	}

	/* Now Playing owns the device indicators as well as its commands. */
	if (app_state.active_screen == AUDIO_PLAYER) {
		/* HOLD and the headphone jack can change on a turn with no action.
		 * Set the flag through main's pointer so its next draw includes them. */
		if (now_playing_poll(input.hold)) *redraw = 1;
		/* A change in volume must never swallow a simultaneous command.
		 * Skip the handler only when there is nothing to do. */
		/* The player and the top Playlist shortcut both address the RAM
		 * queue. Pass -1 so START never targets a saved file by accident. */
		if (actions & ACTION_CONTEXT) {
			/* An empty player has no order to shuffle or repeat. */
			if (playlist_menu_update(actions, -1, 1)) *redraw = 1;
		} else if (actions && now_playing_update(actions)) {
			/* Transport commands reach the player only outside a menu. */
			*redraw = 1;
		}
		/* Finish here so a Play action cannot also pause in the browser. */
		return 1;
	}

	/* Settings borrows Browse's pictures, but the cursor belongs to
	 * its own menu. Confirm here must never start a song underneath. */
	if (app_state.active_screen == SETTINGS) {
		/* A boundary or disabled category needs no new frame. */
		if (actions & ACTION_CONTEXT) {
			/* Settings has no song under its cursor. Offer Exit alone. */
			*redraw = playlist_menu_update(actions, MENU_NO_ITEM, 1);
		} else if (actions && settings_screen_update(actions)) {
			/* A category change or an Exit confirmation needs a frame. */
			*redraw = 1;
		}
		/* Keep playing while the listener considers a different delay. */
		return 1;
	}

	/* Both list tabs share their playback controls. Idle polls need no action. */
	if (!actions) return 1;

	/* In Browse, Pause affects an existing song only. It can
	 * arrive together with another command, such as moving down a row. */
	if (actions & ACTION_PLAY_PAUSE) mp3_toggle_pause();
	/* Browse owns all four directions. Only Now Playing can request a
	 * track change. Triangle still stops the song while looking around. */
	if (actions & ACTION_STOP) {
		mp3_stop();
	}

	/* Now Playing returned above. Only a visible change in Browse, such
	 * as moving to another row, needs a frame here. */
	if (file_browser_screen_update(actions)) *redraw = 1;
	/* An empty directory has no song actions. START still lets the
	 * listener leave, even on a missing or unreadable Memory Stick. */
	if ((actions & ACTION_CONTEXT) && !playlist_menu_active())
		*redraw = playlist_menu_update(actions, MENU_NO_ITEM, 1);
	/* Navigation and playback both leave the app running. */
	return 1;
}
```

</details>

### [`now_playing_update`](../src/screens/now_playing.c#L112)

Cross means Pause while playing, Resume while paused and Play when
stopped. After the final song, the empty player ignores Cross. A second Cross while the file is still opening should
not start the whole job again. Square stops. Left and Right choose
neighbors. [A silent skip](002-folder-playback.md#choose-a-song-before-pressing-play)
leaves the next track Ready. During playback it starts the new track.
Circle jumps to Browse. The shoulders move one tab.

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
    } else if (action == ACTION_PREVIOUS || action == ACTION_NEXT) {
        /* At song 7, Left subtracts one and Right adds one. */
        int step = action == ACTION_PREVIOUS ? -1 : 1;
        /* A blocked tap at either end keeps the old pause and bookmark. */
        if (!folder_queue_skip(step)) return 0;
        /* A silent choice has no audio start to confirm it. Remember
         * the selected path in RAM now so exit saves the same song
         * number and filename in a mix. A playing skip waits for audio. */
        if (mp3_state() == PLAYBACK_IDLE) session_remember();
        return 1; /* Redraw the song number while the tags arrive. */
    }
    /* A command like Pause does not need to repaint here. Main compares
     * the old and new playback states after handling input, so the same
     * change will still get a frame. */
    return 0;
}
```

</details>

### [`folder_queue_play`](../src/audio/folder_queue.c#L232)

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

## MP3 progress without TLEN

At four seconds on Kotonoha the track used to be empty beside a moving
clock. Its ID3 tag has no length, but the first MP3 packet contains an
Info record with 835 frames. The [file worker](#track_info_load) now
borrows the [same counter reader as Song information](song-information.md#mp3_properties).
The 48,000 Hz file lasts 835 × 1,152 / 48,000 = 20.04 seconds. Round once
to 20 and [draw_progress](#draw_progress) shows 348 × 4 / 20 = 69 filled
pixels. A count that cannot fit in the audio bytes is ignored. A supplied
length still wins. No scan, added thread, new label or alternate artwork is
needed. Both tabs and the panel keep the existing theme and dictionaries.

PPSSPP showed 03:00 beside both 180-second test tracks. On the PSP,
row 14 showed 00:04 of 00:20. Rows 15 and 24 showed 00:05 of 00:20
with a quarter of the track filled. The first attempt to change from 14
to 15 after a screenshot stayed on Loading. The trace showed no open
of 15. Each row passed in its own run. This test does not establish the
cause of the intermittent stall.

The listener confirmed the moving progress bar and 00:20 total on both MP3s in the regular volume build.

## Reading one song

The [file worker](005-file-worker.md) opens the file to read tags. The decoder uses its own handle and
skips the whole ID3 tag before decoding audio. These independent positions
let metadata parsing stop early without moving the audio stream.

| Source | Display | Missing or unsupported value |
| --- | --- | --- |
| TIT2 | Song title | Filename |
| TPE1, then TPE2 | Performing artist, then album artist | Unknown artist |
| TALB | Album | Folder name |
| TLEN | Whole seconds converted from milliseconds | Try Info, Xing or VBRI |
| MP3 frame count | Multiply by 1,152 and divide by the source rate | Keep the elapsed clock and show `--:--` if both sources fail |
| `cover.jpg`, `cover.jpeg`, then `cover.png` | Square RGB565 thumbnail | YAPMP placeholder |

### [`track_info_defaults`](../src/audio/track_info.c#L601)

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
    name = name ? name + 1 : path;
    /* Use display copies only. The firmware still needs the exact bytes
     * of the original Shift JIS filename when opening the song. */
    music_filename(info->title, sizeof(info->title), name, strlen(name));
    const char *album = strrchr(folder, '/');
    album = album ? album + 1 : folder;
    music_filename(info->album, sizeof(info->album), album, strlen(album));
}
```

</details>

### [`read_credits`](../src/audio/track_info.c#L375)

The same position 3/7 can turn up as TRACKNUMBER in FLAC or IPRT in WAV. Both select the track text. Normal playback stops comparing keys after the first three.

A WAV artist begins with IART. A FLAC artist begins with artist=. Both feed the same text conversion, keeping the filename if the field is empty.

<details>
<summary>Read the full function</summary>

```c
static void read_credits(TrackInfo *info, FILE *file, unsigned int left, SongCredits *extra) {
    /* Both WAV readers use the same RIFF credits, regardless of precision. */
    int wav = info->format == AUDIO_WAV || info->format == AUDIO_WAV_FFMPEG;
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
        /* Pair equivalent names for each format. All destination arrays
         * have the same capacity. Unknown keys leave every label intact. */
        static const char *const keys[][2] = {
            {"title=", "INAM"}, {"artist=", "IART"}, {"album=", "IPRD"},
            {"tracknumber=", "ITRK"}, {"discnumber=", "IDIS"}, {"genre=", "IGNR"},
            {"composer=", "IMUS"}, {"date=", "ICRD"}, {"comment=", "ICMT"},
            {"albumartist=", NULL}, {"album artist=", NULL}, {"description=", NULL},
            {"track=", "IPRT"} /* Some WAV writers use part number for the song position. */
        };
        /* The two columns name equivalent fields in Vorbis comments and
         * RIFF. Aliases share a destination. Only the first three entries
         * are examined while loading Now Playing. */
        char *labels[] = {info->title, info->artist, info->album,
            extra ? extra->track : NULL, extra ? extra->disc : NULL, extra ? extra->genre : NULL,
            extra ? extra->composer : NULL, extra ? extra->date : NULL, extra ? extra->comment : NULL,
            extra ? extra->album_artist : NULL, extra ? extra->album_artist : NULL, extra ? extra->comment : NULL,
            extra ? extra->track : NULL};
        size_t limit = extra ? sizeof(keys) / sizeof(keys[0]) : 3;
        /* Move down one row per attempt, stopping on a match or the last key. */
        for (size_t k = 0; k < limit; ++k) {
            const char *key = keys[k][wav];
            /* A missing WAV spelling cannot describe this field. */
            if (!key) continue;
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

### [`find_credits`](../src/audio/track_info.c#L559)

Jump over complete sections to reach the list of credits. A recording can have none, in which case the filename remains useful.

<details>
<summary>Read the full function</summary>

```c
static void find_credits(TrackInfo *info, FILE *file, SongCredits *extra) {
    /* Both WAV readers use the same RIFF credits, regardless of precision. */
    int wav = info->format == AUDIO_WAV || info->format == AUDIO_WAV_FFMPEG;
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
            read_credits(info, file, bytes, extra);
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

### [`track_info_load`](../src/audio/track_info.c#L800)

Opening HEART BEAT in Song information reads the same packet layout as Browse. A failed header check leaves no measured packet rate to display.

Opening details for B while listening to A passes a private properties record. The reader closes B without calling cover_load. Only a playback request passes NULL and can exchange the picture of A.

Start a mono song before its Browse badge has appeared. The separate
header read for Now Playing supplies the same mono flag. A failed
read starts with empty defaults and cannot borrow the previous label.

A playable MP3 can have no tag, no picture or both. The worker starts
its own record with the filename and folder. A skip leaves the visible
record untouched during this read. Read WAV INFO or FLAC comments on selection too. For an Ogg song, [read comments and duration](vorbis-playback.md#ogg_details) after the first page. Close the song before
looking for artwork. Only failure to open the song makes the function return zero.
Even then, main can use the filename from this reply.

For Yoku, use the profile inside the M4A description to replace the
general AAC type. This keeps HE-AAC2 and the CPU chip on screen
when you leave Browse.

For Kotonoha, copy 44,100 into the visible record for the label. Keep
48,000 in the temporary header for the division that yields 04:42.
[Follow both values](opus-playback.md#direct-441-khz-source-check).

<details>
<summary>Read the full function</summary>

```c
int track_info_load(TrackInfo *info, const char *folder, const char *path,
                    const atomic_uint *cancelled, SongProperties *extra) {
    /* A failed open must not carry over the previous song's properties. */
    if (extra) *extra = (SongProperties){0};
    SongCredits *credits = extra ? &extra->credits : NULL;
    track_info_defaults(info, folder, path);
    /* Open a separate read stream so seeking here cannot disturb audio.
     * Failure leaves the defaults in place and skips the cover lookup. */
    FILE *file = fopen(path, "rb");
    /* A NULL handle cannot be read or closed. Return zero to the startup
     * or inspection request with the path-based defaults intact. */
    if (!file) return 0;
    /* Read speed from the actual file. A duration of 96,000 pairs at
     * 48,000 per second is two seconds. Unknown rates must skip division. */
    info->format = audio_format(path);
    /* Matroska keeps its credits apart from the audio packets. Only
     * Ogg needs the separate comment and final-page search below. */
    int movie = info->format == AUDIO_CONTAINER && matroska_candidate(file);
    /* Only a selected track needs the text fields. Read them alongside
     * speed and duration so a single pass through the header suffices. */
    AudioTags tags = {.credits = credits};
    unsigned int width = 0; /* Bytes for one instant across all WAV channels. */
    /* A verified .aac song may become Main or LTP below. Remember its
     * wrapper now so the profile badge does not hide its ID3 credits. */
    int standalone_aac = info->format == AUDIO_ADTS;
    int tagged = movie || info->format == AUDIO_WMA || info->format == AUDIO_AAC;
    /* The file suffix cannot tell us which Sony format to draw. */
    AtracLayout layout;
    int atrac = info->format == AUDIO_AT3 || info->format == AUDIO_AT1;
    /* Browse needs the codec and speed. Here we also need to follow the
     * same stream past any video pages to its credits and last sample. */
    OggComments comments;
    int ogg = !movie && info->format == AUDIO_CONTAINER;
    AudioHeader header = atrac ? audio_atrac(file, &layout) :
                         info->format == AUDIO_AAC ? m4a_header(file, &tags, NULL, NULL) :
                         info->format == AUDIO_WMA ? audio_wma(file, &tags) :
                         movie ? matroska_header(file, &tags, NULL) :
                         ogg ? audio_ogg(file, &comments) :
                         info->format == AUDIO_WAV ? audio_wave(file, &width) :
                         audio_probe(file, info->format);
    /* Only a complete probe initializes the packet description. */
    if (header.rate && atrac) info->format = layout.format;
    /* Use the verified profile for the badge. For example, an M4A
     * carrying HE v2 must show the same stereo layout as Browse.
     * Unknown Ogg and Matroska tracks keep no badge. */
    if (movie || ogg || header.codec) info->format = header.codec;
    /* An identified Ogg stream supplies its own stream number and prefix. */
    if (ogg && header.rate) header.frames = ogg_details(info, file, comments, credits);
    /* A 44.1k Opus badge describes the recording. Its 48,000 decoded
     * pairs still last one second. Use header.rate below for the clock. */
    info->rate = audio_badge_rate(header);
    /* Next can play a song before Browse has probed its row. The
     * selected song owns its own answer even after a folder change. */
    info->mono = header.mono;
    /* Preserve zero for a missing rate. A missing count also yields zero. */
    if (header.rate) {
        /* M4A, Ogg, ATRAC and ASF durations include fractions of a second. Show 58.8 as
         * 00:59, matching the listening test and the nearest clock tick. */
        unsigned int rounding = (tagged || atrac || ogg) ? header.rate / 2 : 0;
        info->duration = (header.frames + rounding) / header.rate;
    }
    /* OMA can use lowercase ea3 in place of the ID3 signature. The other readers can look up
     * credits after audio_probe has verified their file signatures. */
    if (info->format == AUDIO_MP3 || standalone_aac ||
        (atrac && info->format != AUDIO_AT1)) {
        /* Keep the filename if we cannot rewind to the ID3 header. */
        if (!fseek(file, 0, SEEK_SET)) read_tags(info, file, cancelled, credits);
    } else if (header.rate && tagged) {
        /* Keep the filename and folder when either label is missing.
         * The artist starts empty so the screen can supply its fallback. */
        if (tags.title[0]) strcpy(info->title, tags.title);
        /* An empty artist keeps the Unknown artist label. */
        if (tags.artist[0]) strcpy(info->artist, tags.artist);
        /* Without an album tag the folder name still identifies this record. */
        if (tags.album[0]) strcpy(info->album, tags.album);
    /* Read credits only for a verified WAV or FLAC. A change of sample
     * precision affects the decoder but leaves the RIFF text intact. */
    } else if (header.rate && (info->format == AUDIO_FLAC || info->format == AUDIO_WAV ||
                               info->format == AUDIO_WAV_FFMPEG)) {
        /* Missing credits leave the existing filename and folder in place. */
        find_credits(info, file, credits);
    }
    /* The information panel can seek freely until this handle closes. */
    if (extra) {
        extra->matroska = movie;
        /* A damaged header leaves layout uninitialized. Lend its address
         * only for this call and only after a successful ATRAC probe. */
        read_properties(file, info, extra, header, width, atrac && header.rate ? &layout : NULL);
    /* For playback without TLEN, try Info, Xing or VBRI before closing.
     * Skip obsolete selections and never divide by an unknown rate. */
    } else if (info->format == AUDIO_MP3 && info->rate && !info->duration &&
               !atomic_load_explicit(cancelled, memory_order_relaxed)) {
        mp3_properties(file, info, NULL);
    }
    fclose(file);
    /* A skip during tag parsing cancels this cache read too. A miss
     * still leaves the title usable. The independent startup walk can
     * supply a folder picture or the picture belonging to this exact MP3. */
    if (!extra) info->cover = cover_load(folder, info->format == AUDIO_MP3 ? path : NULL, cancelled);
    /* Opening the track is enough for success even when artwork is missing. */
    return 1;
}
```

</details>

### [`decode_label`](../src/audio/track_info.c#L82)

Take the nine bytes `01 FF FE 45 00 76 00 65 00`. The first three
tell us to read the low byte of each UTF-16 pair first. The remaining
pairs give 69, 118 and 101 in decimal. The letters are E, v and e.
A single zero inside each pair belongs to the letter. A pair of zeros
ends the label. A missing order mark leaves the fallback untouched.

A Japanese title such as 勇者 uses six bytes of UTF-8. The
[music renderer](japanese.md) draws two complete characters from those
bytes. A missing drawing gets a question mark. The original tag stays intact.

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
    /* Consume one whole letter each turn. UTF-16 needs pairs and the
     * UTF-8 reader advances pos by however many bytes it recognized. */
    while (pos + step <= size && n + 1 < capacity) {
        unsigned int ch = data[pos];
        /* UTF-8 tags can have three bytes for one letter, such as 勇.
         * A broken sequence consumes a byte and leaves one placeholder. */
        if (encoding == 3) {
            int code = music_next((const char *)data, size, &pos);
            ch = code < 0 ? '?' : (unsigned int)code;
        } else {
            /* Latin-1 already supplies a number. UTF-16 needs its high
             * byte shifted by eight places, even at an odd file address. */
            if (step == 2) ch = little ? ch | (data[pos + 1] << 8) : (ch << 8) | data[pos + 1];
            pos += step;
            /* A second surrogate belongs to the same unsupported symbol.
             * The first one already produced a question mark. */
            if (ch >= 0xdc00 && ch <= 0xdfff) continue;
        }
        /* A tag may contain several values. Use only the first. */
        if (!ch) break;
        size_t added = music_put(text + n, capacity - n, ch);
        /* Leave a narrow tail unused instead of splitting a Japanese letter. */
        if (!added) break;
        n += added;
    }
    /* All paths that produce text leave room for this final zero. */
    text[n] = 0;
    /* Even 01.mp3 can have a Japanese title. Only the file worker
     * decodes these labels, so a first font read cannot block drawing. */
    music_font_prepare(text);
}
```

</details>

### [`read_tags`](../src/audio/track_info.c#L254)

A song can credit a guest with TPE1 and the band with TPE2. Keep the band in the separate album-artist row even when it arrives after the guest. A comment skips its language and description first.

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
static void read_tags(TrackInfo *info, FILE *file, const atomic_uint *cancelled, SongCredits *extra) {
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
        int comment = extra && !memcmp(header, "COMM", 4);
        /* Ignore compressed or encrypted frames. A comment also carries
         * a language and a description before the text we want. */
        if ((header[0] == 'T' || comment) && !header[9]) {
            take = size < sizeof(data) ? size : sizeof(data);
            /* Never display text from a partial file read. */
            if (fread(data, 1, take, file) != take) break;
        }
        /* Move beyond the unread tail, including the whole picture if we
         * took zero bytes. A failed seek leaves no reliable next header. */
        if (size > take && fseek(file, (long)(size - take), SEEK_CUR)) break;
        /* Non-text frames are now behind us. Read the next header. */
        if (!take) continue;
        /* Some writers use a custom text key instead of COMM. In Latin-1
         * and UTF-8 the prefix is [encoding][comment][0]. Check all nine
         * bytes before borrowing the separator for the encoding. */
        if (extra && !memcmp(header, "TXXX", 4) && take > 9 &&
            (data[0] == 0 || data[0] == 3) && !strncasecmp((char *)data + 1, "comment", 7) && !data[8]) {
            data[8] = data[0];
            decode_label(extra->comment, sizeof(extra->comment), data + 8, take - 8);
            /* A named comment should never be mistaken for a normal title. */
            continue;
        }
        /* COMM contains encoding, three language bytes, then a terminated
         * description. For example [3][eng][0][Hi] leaves the word Hi. */
        if (comment) {
            size_t step = data[0] == 1 || data[0] == 2 ? 2 : 1;
            size_t pos = 4;
            /* Advance one complete letter until the description ends.
             * In UTF-16 both bytes must be zero to end a string. */
            while (pos + step <= take && (data[pos] || (step == 2 && data[pos + 1]))) pos += step;
            pos += step;
            /* A missing terminator or empty comment leaves the row hidden. */
            if (pos >= take) continue;
            data[pos - 1] = data[0];
            decode_label(extra->comment, sizeof(extra->comment), data + pos - 1, take - pos + 1);
            /* The next frame will have a fresh identifier and encoding. */
            continue;
        }
        decode_label(text, sizeof(text), data, take);
        /* An empty field should not erase a useful fallback. */
        if (!text[0]) continue;
        /* Keep the album artist even when a track names a guest singer.
         * Each destination has the same capacity as the decoded text. */
        if (extra) {
            /* These frame names describe credits, with two spellings for date. */
            if (!memcmp(header, "TPE2", 4)) strcpy(extra->album_artist, text);
            /* The writer need not be the performer named by TPE1. */
            else if (!memcmp(header, "TCOM", 4)) strcpy(extra->composer, text);
            /* Keep the genre string, including numeric ID3 codes. */
            else if (!memcmp(header, "TCON", 4)) strcpy(extra->genre, text);
            /* The slash in 3/12 carries the album length in songs. */
            else if (!memcmp(header, "TRCK", 4)) strcpy(extra->track, text);
            /* A disc position such as 1/2 is separate from the song. */
            else if (!memcmp(header, "TPOS", 4)) strcpy(extra->disc, text);
            /* Older tags have just a year, newer ones may have a full date. */
            else if (!memcmp(header, "TYER", 4) || !memcmp(header, "TDRC", 4)) strcpy(extra->date, text);
        }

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

### [`read_size`](../src/audio/track_info.c#L51)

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

### [`render_current_screen`](../src/main.c#L379)

Now Playing draws either the selected song or its empty message.
Browse waits for its rows or an error message. Playlist draws album rows, a mix or a loading message. [Settings](functions/settings.md#settings_screen_render)
draws the categories without waiting for a folder. Each screen paints
its full area before the footer notification. Put the [menu](playlist-menu.md#playlist_menu_render)
on top so the notice cannot cover its choices.

With both mixes and albums, the list centers the two translated
headings and keeps them outside the selectable item count.

<details>
<summary>Read the full function</summary>

```c
static void render_current_screen(void) {
	/* The system uses white letters and translucent keys. Replace
	 * the entire list with dark blue-gray (#172839 in RGB, written
	 * as alpha, blue, green, red here). The visible area alone is
	 * cleared, so both hidden icon sheets survive the keyboard.
	 *
	 *    x = 0                 480         512
	 *        [ keyboard area   ][ padding   ]   y = 0 through 271
	 *
	 * Skip the tab and footer entirely. The native keyboard draws
	 * last, just before the swap, even while opening or closing. */
	if (playlist_menu_typing()) {
		framebuffer_clear(0xff392817);
		return;
	}
	/* Use the same screen choice that handled the buttons this turn. */
	if (app_state.active_screen == AUDIO_PLAYER) {
		now_playing_render();
	} else if (app_state.active_screen == SETTINGS) {
		/* A category list draws independently of any pending folder scan. */
		settings_screen_render();
	} else {
		/* Playlist and Browse share the song rows and use separate cursors. */
		file_browser_screen_render();
	}
	/* Even an empty player needs to show progress at the bottom. */
	render_art_status();
	/* Dim the entire tab, including its footer, behind a visible menu. */
	playlist_menu_render();
}
```

</details>

### [`tab_bar_render`](../src/screens/tab_bar.c#L40)

Press R on Now Playing. Playlist lights up in columns 140 through 239.
The [header renderer](functions/framebuffer.md#framebuffer_tab_header)
borrows the same player texture. The next R loads the Browse images and
moves the highlight another 100 pixels. Missing files use the same positions.

The array stores addresses, so the same entry reads **Settings** or
**Ajustes**. The font takes one byte per letter. Seven letters in
Ajustes use 49 pixels, leaving (100 − 49) / 2 = 25 pixels on the left.

<details>
<summary>Read the full function</summary>

```c
int tab_bar_render(void) {
    /* The field addresses stay fixed when the language changes. The enum ties each label
     * to the same position that main uses for shoulder navigation. */
    static const char *const labels[SCREEN_COUNT] = {
        [AUDIO_PLAYER] = ui.now_playing, [PLAYLIST] = ui.playlist,
        [FILE_BROWSER] = ui.browse, [SETTINGS] = ui.settings
    };
    enum { LEFT = 40, WIDTH = (480 - 2 * LEFT) / SCREEN_COUNT };
    int active = app_state.active_screen;
    int left = LEFT + active * WIDTH;
    /* All three lists share row pictures. Only the player needs its
     * own page for the large cover and playback controls. */
    int list = active != AUDIO_PLAYER;
    ThemeBackground bar = list ? BACKGROUND_BROWSE_TABS : BACKGROUND_NOW_PLAYING_HEADER;
    int themed = framebuffer_tab_header(bar, left, WIDTH);
    /* Select the colors after the upload so a damaged file also
     * falls back to legible text and a matching underline. */
    unsigned int accent = theme_colors[COLOR_BROWSE_ACCENT];
    unsigned int ink = theme_colors[COLOR_BROWSE_INK];
    /* Without the PNGs the same rectangles keep navigation usable.
     * Clear the whole screen first to erase any old rows or cover. */
    if (!themed) {
        framebuffer_clear(0xffffffff);
        framebuffer_fill_rect(0, 0, 480, 27, framebuffer_rgb(231, 234, 238));
        framebuffer_fill_rect(left, 0, WIDTH, 25, 0xffffffff);
        framebuffer_fill_rect(left, 25, WIDTH, 2, accent);
    }
    /* Advance by one tab per label. Each font cell is seven pixels
     * wide. Only the active caption uses the underline color. */
    for (int i = 0; i < SCREEN_COUNT; ++i) {
        int text_width = 7 * (int)strlen(labels[i]);
        int x = LEFT + i * WIDTH + (WIDTH - text_width) / 2;
        framebuffer_text(x, 9, labels[i], i == active ? accent : ink);
    }
    /* Each key sits halfway across its own 40-pixel margin. Their
     * centers stay 20 pixels from the corresponding edge on every tab. */
    framebuffer_button(active == AUDIO_PLAYER ? PLAYER_TAB_LEFT : NAV_TAB_LEFT, LEFT / 2, 13);
    framebuffer_button(active == AUDIO_PLAYER ? PLAYER_TAB_RIGHT : NAV_TAB_RIGHT, 480 - LEFT / 2, 13);
    /* Callers can now draw the body without clearing these labels. */
    return themed;
}
```

</details>

### [`now_playing_render`](../src/screens/now_playing.c#L340)

In 2 of 8, the number starts at x = 416. A 12-pixel repeat icon centered
at 404 leaves six pixels before the number. Choosing Off skips the draw
and keeps the count exactly where it was.

For mono Opus, add 22 to the usual chip position of 208.
The renderer moves the chip back to 208 and places MONO at 222.
A stereo song uses the original position and has no MONO picture.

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
| Paused during ordinary playback | Resume | 309 | 325 |
| Finished (internal transition before drawing) | No visible button | — | — |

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

The counter takes its joining word from the dictionary. In Spanish
the same queue positions give **2 de 3**. The label for Cross is
**Reanudar** after pausing. Measuring its eight cells keeps the key
and word centered as one group.

<details>
<summary>Read the full function</summary>

The screen borrows `app_state.track` and reads main's playback sample.
Its clock and bar use `app_state.elapsed` even if another block of audio
finishes while the GE is drawing. The
status line and button label reflect that state. An ASCII title is drawn twice one
pixel apart for weight. A Japanese title keeps a single stroke.
Each line fits 35 seven-pixel steps and the metadata record has space
for 95 bytes plus the terminating zero.
The [status row](003-device-status.md#draw_device_status) reads the
latest cached device snapshot just below the playback controls.

```c
void now_playing_render(void) {
    /* All screens use the same tab positions and L/R hints. The bar
     * also selects this tab's palette before we read any colors. */
    int themed = tab_bar_render();
    /* Only an empty queue means no song. A stopped song still has its
     * title, artwork and Play action. Avoid drawing an invented 0 of 0,
     * timers, controls or a cover when there has been no selection. */
    if (!app_state.queue.count) {
        /* The player header ends before y = 31. Fill all 241 remaining
         * rows to hide old list entries. In English, sixteen letters at a seven-pixel
         * advance span 112 pixels, leaving (480 - 112) / 2 = 184 at left. */
        /* Repeat the tile across the whole width. Even without the sheet
         * a solid fallback must cover the old album before drawing the text. */
        if (!framebuffer_strip(BACKGROUND_EMPTY_TILE, 0, 31, 0, 480))
            framebuffer_fill_rect(0, 31, 480, 241, theme_colors[COLOR_PLAYER_EMPTY]);
        framebuffer_text((480 - 7 * (int)strlen(ui.empty_player)) / 2, 147, ui.empty_player, INK);
        return;
    }
    /* Map the drawing calls below to a single 480 × 272 frame.
     * Numbers down the left are y coordinates. The gaps are intentional.
     *
     *     0 ┌───────────────────────────────────────────────────┐
     *       │ L   Now Playing   Playlist   Browse   Settings   R │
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
     *   261 │  Browse               Stop                   Menu │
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
    const char *states[] = {ui.ready, ui.loading, ui.playing, ui.paused, ui.finished, ui.cannot_play};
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
     * consistent on all tabs. State also indexes the labels above. */
    static const ThemeIcon symbols[] = {
        ICON_STOP, ICON_PLAY, ICON_PLAY, ICON_PAUSE, ICON_REPLAY, ICON_STOP
    };
    framebuffer_icon(symbols[state], 218, 50);
    framebuffer_text(234, 46, states[state], ACCENT);
    /* Keep the right edge fixed as the song count grows. Each letter
     * advances seven pixels, so a six-character label starts 42 pixels to
     * the left of 458. */
    snprintf(text, sizeof(text), "%d %s %d", app_state.queue.position, ui.of, app_state.queue.count);
    int count_x = 458 - 7 * (int)strlen(text); /* First pixel of the count. */
    framebuffer_text(count_x, 46, text, INK);
    /* Read the same queue mode as the Playlist heading. For "2 of 8",
     * count_x = 416. Center the 12 × 10 drawing at (404, 50) so it spans
     * x = 398..409, leaving six clear pixels before the number.
     * With repeat off, keep the count in place and skip the icon. */
    if (app_state.repeat != REPEAT_OFF) {
        ThemeIcon icon = app_state.repeat == REPEAT_ONE ? ICON_LOOP_ONE : ICON_LOOP;
        framebuffer_icon(icon, count_x - 12, 50);
    }

    draw_cover(track, themed);
    /* The 245-pixel column fits 35 small letters or 17 Japanese
     * characters and a space. Give only a plain title the double stroke.
     * A missing artist still uses the selected language's fallback. */
    framebuffer_music(208, 72, track->title, 35, INK, 1);
    framebuffer_music(208, 95, track->artist[0] ? track->artist : ui.unknown_artist, 35, ACCENT, 0);
    framebuffer_music(208, 114, track->album, 35, GRAY, 0);
    /* A 10-pixel strip occupies [127,137) above the rule on line 142.
     * Start at 208 with the CPU alert for Opus, Vorbis, FLAC or ATRAC1. For WAV and
     * native codecs move the two labels left by the unused chip and its gap. */
    int badges_x = song_uses_cpu(track->format) ? 208 : 194;
    /* A mono song needs 20 more pixels and a two-pixel gap.
     * Starting at 208, mono FLAC shows chip, MONO, rate and FLAC.
     * Mono WAV starts with MONO at the same left edge. */
    if (track->mono) badges_x += 22;
    /* Keep the first badge aligned with the title. The shared drawing
     * code puts the FFmpeg symbol before the rate, so advance its reference by
     * one symbol plus a gap. The chip stays at the left edge.
     * [208,220) chip  [222,234) FFmpeg  [236,256) 48k  [258,278) AC3 */
    if (audio_uses_ffmpeg(track->format)) badges_x += FFMPEG_BADGE_SPACE;
    song_badges(track->format, track->rate, track->mono, 0, badges_x, 132);
    /* Pair each physical direction with its playback action. The center
     * button stays blue, with the configured play or pause key. */
    framebuffer_button(PLAYER_PREVIOUS, 218, 174);
    framebuffer_button(PLAYER_NEXT, 448, 174);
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
     * Each address below stays valid across language changes and pairs a state with the next available action.
     * Stop returns to Idle. A failed open allows a retry with Play. */
    static const char *const actions[] = {
        [PLAYBACK_IDLE]     = ui.play,
        [PLAYBACK_LOADING]  = ui.pause,
        [PLAYBACK_PLAYING]  = ui.pause,
        [PLAYBACK_PAUSED]   = ui.resume,
        [PLAYBACK_FINISHED] = ui.replay,
        [PLAYBACK_ERROR]    = ui.play
    };
    /* Only a live pause offers Resume. Restored selections start at zero. */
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
    framebuffer_button(PLAYER_PLAY_PAUSE, left + 10, 174);
    framebuffer_text(left + 26, 170, action, BUTTON_TEXT);
    draw_device_status();
    draw_progress(track->duration, app_state.elapsed);
    /* A 20-pixel cell centered at 261 stays inside the 22-pixel footer. */
    framebuffer_button(PLAYER_BACK, 23, 261);
    framebuffer_button(PLAYER_STOP, 218, 261);
    framebuffer_binding(PLAYER_CONTEXT, 417, 261, GRAY);
    framebuffer_text(38, 257, ui.browse, GRAY);
    framebuffer_text(233, 257, ui.stop, GRAY);
    framebuffer_text(439, 257, ui.menu, GRAY);
}
```

</details>

### [`song_uses_cpu`](../src/screens/song_badges.c#L32)

An SSR song uses FAAD2 and the four-band filter on the CPU. It gets the chip alone. Only FFmpeg tracks also need the zigzag.

Row 61 is AAC-LTP. The same chip as Main tells you the CPU decodes it. Ordinary LC uses the firmware and leaves the chip out.

Compare two versions of Aisai. FLAC needs a software decoder, so
Browse shortens a long mono title by two characters to leave room
for the warning chip. WAV skips that chip. The same decision keeps
the first picture aligned with the album name in Now Playing.

<details>
<summary>Read the full function</summary>

```c
int song_uses_cpu(AudioFormat format) {
    /* Every FFmpeg route needs the chip. Other software decoders
     * keep their own libraries and get the chip alone. */
    return audio_uses_ffmpeg(format) || format == AUDIO_OPUS || format == AUDIO_VORBIS ||
           format == AUDIO_FLAC || format == AUDIO_AT1 || format == AUDIO_HE2 || format == AUDIO_XHE ||
           format == AUDIO_AAC_LD || format == AUDIO_AAC_ELD ||
           format == AUDIO_AAC_LD_480 || format == AUDIO_AAC_ELD_480 ||
           format == AUDIO_AAC_ELD_SBR || format == AUDIO_AAC_ELD_SBR_480 ||
           format == AUDIO_AAC_MAIN || format == AUDIO_AAC_LTP ||
           format == AUDIO_AAC_ER_LTP || format == AUDIO_AAC_ER_LTP_VCB ||
           format == AUDIO_AAC_SSR;
}
```

</details>

### [`song_badges`](../src/screens/song_badges.c#L59)

Highlight LP2. Its position two places after LP4 picks the third pair of drawings. Move away and the same pair supplies the normal picture.

Rows 64 and 65 share the badge column. Type 4 samples the LTP drawings. Type 3 moves down to the SSR drawings. Neither change requires a second VRAM page.

The two AAC-LTP pictures use the permanent menu texture beside the spinner. A selected row samples six rows starting at y = 6. Move the cursor and the same song uses y = 0. Both drawings fit before the right edge. A missing sheet falls back to LTP in the theme text color.

[The shared module](ffmpeg-08.md#audio_uses_ffmpeg) gets a white FFmpeg symbol at column 412 for the highlighted
AC-3 row. Move the highlight and the green drawing takes its place.
The chip moves left by 14 pixels, keeping two columns clear between
the drawings. Now Playing starts with the chip at 208 and the symbol at 222.

A mono FLAC starts with the chip centered at 396 and MONO at 414.
Their nearest edges are two pixels apart. AAC-LC uses the same
26-pixel width as VORBIS. The format always starts at column 448.

Select row 53 in Format Battery. The rate starts at 426. The selected
HE-AAC2 drawing fits in 448 through 477. The chip appears because
the dedicated CPU module reconstructs both channels.

Try opening a folder with two WAV files. The 24-bit mono recording
gets its rate and WAV label once the header check succeeds. The floating
point recording keeps its .wav extension and shows [Unsupported](format-battery.md).

If OpusHead gives no input rate, keep the chip and OPUS. The empty
20-pixel space between them avoids guessing the recording rate.

Compare OPUS with VORBIS. OPUS takes columns 448 through 467, centered at 458. Now move the highlight between two Vorbis songs. The left edge stays at
412 + 36 = 448 in Browse. The drawing call wants a center, so add
half of 26 and pass 461. The image fills columns 448 through 473,
leaving six pixels at the right edge of the LCD. In Now Playing it
fills columns 244 through 269. An unrecognized Ogg header leaves the
rate at zero, so the drawing stops before choosing any of these icons.

A FLAC filename alone leaves all three slots blank. Both screens wait
for [the same layout check](playback-review.md#flac_format_supported).
Try a supported FLAC at 48 kHz. The first slot warns about CPU decoding, the middle shows 48k and the last shows FLAC. Highlighting the row picks a separate image for each slot.

The first Browse row begins at y = 51. Add ten to find its center.
A 10-pixel badge centered there occupies rows 56 through 65. Now
Playing puts the group below the album name. Without a chip, moving
the group left by 14 pixels puts the rate at x = 194 + 14 = 208,
level with the album name. An unknown rate leaves an empty slot.

A codec with no picture, such as DTS, takes its short name from the
dictionary. Four cells fit in the available gap. Changing a caption
cannot change which decoder the player uses.

<details>
<summary>Read the full function</summary>

```c
void song_badges(AudioFormat format, unsigned int rate, int mono, int selected, int x, int y) {
    /* Horizontal pixels relative to x, right edges excluded.
     * [0,12) chip    [14,34) speed    [36,56) short label
     *    +6               +24         [36,62) VORBIS or AAC-LC
     * [-22,-10) chip when mono
     * [-8,12) MONO                   [36,66) HE-AAC1 or HE-AAC2
     *                                 [36,68) AAC-MAIN
     * FFmpeg stereo in Browse, x = 412
     * [398,410) chip   [412,424) FFmpeg   [426,446) 48k   [448,468) AC3
     * A cleared track must not inherit the last song's format. */
    if (format == AUDIO_UNKNOWN || format == AUDIO_CONTAINER) return;
    /* This is a verdict, so there is no decoder picture to look up.
     * Right-align up to 13 letters at column 470 in Browse. Selected
     * rows borrow the same contrasting color as their song title. */
    if (format == AUDIO_UNSUPPORTED) {
        framebuffer_text(x + 58 - 7 * (int)strlen(ui.unsupported), y - 4, ui.unsupported,
                         theme_colors[selected ? COLOR_BROWSE_SELECTED : COLOR_BROWSE_ACCENT]);
        /* Stop before indexing the atlas table with a non-codec value. */
        return;
    }
    /* The original truncated AC-3 test must stay blank until verified. */
    if (format == AUDIO_AC3 && !rate) return;
    /* An Opus row is already verified when AUDIO_CONTAINER is replaced.
     * Its optional source rate may be zero. Keep OPUS and the chip visible.
     * For WAV, a floating-point file still ends in .wav. Wait for the
     * header check to confirm usable samples before advertising it. */
    if ((format == AUDIO_WAV || format == AUDIO_FLAC || format == AUDIO_AAC ||
         format == AUDIO_ADTS || format == AUDIO_VORBIS ||
         format == AUDIO_AT1 || format == AUDIO_AT3 || format == AUDIO_AT3PLUS) && !rate) return;
    /* A software decoder keeps its warning even when MONO occupies
     * the usual chip slot. Move the center by 20 pixels plus a gap
     * of two. At x = 412 the shifted chip spans [390,402). */
    if (song_uses_cpu(format)) {
        int chip = x + 6 - (mono ? 22 : 0);
        /* Make room before the rate or MONO. From the new chip center
         * move past its right half (6), a gap (2) and half the FFmpeg
         * symbol (6). Each center is 14 pixels from the next. */
        if (audio_uses_ffmpeg(format)) {
            chip -= FFMPEG_BADGE_SPACE;
            framebuffer_icon(selected ? ICON_FFMPEG_SELECTED : ICON_FFMPEG, chip + FFMPEG_BADGE_SPACE, y);
        }
        framebuffer_icon(selected ? ICON_CPU_SELECTED : ICON_CPU, chip, y);
    }
    /* A mono v1 song still gets MONO. A v2 song has stereo output
     * and the chip above shows that the CPU reconstructs it. */
    if (mono) {
        framebuffer_icon(selected ? ICON_MONO_SELECTED : ICON_MONO, x + 2, y);
    }
    /* An unreadable header or a different rate leaves these pixels clear. */
    if (rate == 44100) {
        framebuffer_icon(selected ? ICON_RATE_44100_SELECTED : ICON_RATE_44100, x + 24, y);
    } else if (rate == 48000) {
        /* Only a file reporting 48,000 Hz earns this drawing. */
        framebuffer_icon(selected ? ICON_RATE_48000_SELECTED : ICON_RATE_48000, x + 24, y);
    }
    /* Keep the chip and zigzag drawn above, then use the theme's WAV
     * icon. This separate route has no slot in the text array below. */
    if (format == AUDIO_WAV_FFMPEG) format = AUDIO_WAV;
    /* The dictionary limits these codec names to four seven-pixel letters. Keep the
     * same left edge as AC3. The chip and FFmpeg symbol above still
     * have independent selected artwork for every format. */
    if (audio_uses_ffmpeg(format) && format != AUDIO_AC3) {
        static const char *const names[] = {
            ui.codec_eac3, ui.codec_dts, ui.codec_alac, ui.codec_tta, ui.codec_wv, ui.codec_mpc, ui.codec_ape, ui.codec_wmap,
            ui.codec_wmav, ui.codec_wma1, ui.codec_mp1, ui.codec_mp2, ui.codec_mlp, ui.codec_thd
        };
        framebuffer_text(x + 36, y - 4, names[format - AUDIO_EAC3],
                         theme_colors[selected ? COLOR_BROWSE_SELECTED : COLOR_BROWSE_ACCENT]);
        /* The icon table contains only formats with their own drawings. */
        return;
    }
    /* These opaque labels fit beside the spinner on the permanent
     * menu sheet. Both tabs can sample it without another VRAM page.
     * At x = 412 the 28 pixels occupy columns 448 through 475. */
    /* The short versions share both theme drawings with their parent
     * profile. Change this local copy only. The decoder still needs
     * the original ID to start at the correct packet. */
    if (format == AUDIO_AAC_LD_480) format = AUDIO_AAC_LD;
    /* ELD keeps its own picture even when it uses the same duration. */
    if (format == AUDIO_AAC_ELD_480 || format == AUDIO_AAC_ELD_SBR ||
        format == AUDIO_AAC_ELD_SBR_480) format = AUDIO_AAC_ELD;
    /* These profiles use the theme sheet instead of the icon table. */
    if ((format >= AUDIO_AAC_LTP && format <= AUDIO_AAC_ELD) ||
        format == AUDIO_AAC_ER_SCL || format == AUDIO_XHE) {
        /* Each profile has two drawings. The highlighted version must
         * remain legible even when a theme reverses its colors. */
        /* Each ER profile keeps one pair of drawings. The chosen
         * icon describes the file even when firmware receives LC packets. */
        static const ThemeBackground images[][2] = {
            {BACKGROUND_AAC_LTP, BACKGROUND_AAC_LTP_SELECTED},
            {BACKGROUND_AAC_SSR, BACKGROUND_AAC_SSR_SELECTED},
            {BACKGROUND_AAC_SCL, BACKGROUND_AAC_SCL_SELECTED},
            {BACKGROUND_AAC_ER, BACKGROUND_AAC_ER_SELECTED},
            {BACKGROUND_AAC_ER_LTP, BACKGROUND_AAC_ER_LTP_SELECTED},
            {BACKGROUND_AAC_LD, BACKGROUND_AAC_LD_SELECTED},
            {BACKGROUND_AAC_ELD, BACKGROUND_AAC_ELD_SELECTED},
            {BACKGROUND_AAC_ER_SCL, BACKGROUND_AAC_ER_SCL_SELECTED},
            {BACKGROUND_XHE, BACKGROUND_XHE_SELECTED}
        };
        const char *labels[] = {ui.codec_ltp, ui.codec_ssr, ui.codec_scl, ui.codec_er, ui.codec_er_ltp, ui.codec_ld, ui.codec_eld, ui.codec_er_scl, ui.codec_xhe};
        /* Only the two ER profiles have a second ID for the same
         * artwork. Skip one duplicate on reaching each alternative.
         * LD starts at offset 7 and ELD at 8. Subtracting the two
         * duplicates gives separate pictures in slots 5 and 6. */
        unsigned int profile = format - AUDIO_AAC_LTP;
        /* Each comparison counts one extra ID already encountered. */
        profile -= (format >= AUDIO_AAC_ER_VCB) + (format >= AUDIO_AAC_ER_LTP_VCB);
        /* ER Scalable was added after the short packet and WAV IDs.
         * Its pair occupies slot seven, just after the ELD artwork. */
        if (format == AUDIO_AAC_ER_SCL) profile = 7;
        /* xHE has its own drawing beside the CPU warning. */
        if (format == AUDIO_XHE) profile = 8;
        ThemeBackground image = images[profile][!!selected];
        /* During a theme load the sheet may be unavailable. Keep a
         * short dictionary label in the same space until it returns. */
        if (!framebuffer_background(image, x + 36, y - 3))
            framebuffer_text(x + 36, y - 4, labels[profile],
                             theme_colors[selected ? COLOR_BROWSE_SELECTED : COLOR_BROWSE_ACCENT]);
        /* The regular icon table has no entry for this sheet. */
        return;
    }
    /* A verified ATRAC3 song uses one 28 × 6 strip, columns 448 to
     * 475 in Browse. No additional badge pushes the rate to the left. */
    if (format >= AUDIO_AT3_LP4 && format <= AUDIO_AT3_LP2) {
        /* Each pair follows the packet-size order in audio_format.h.
         * The second picture is the designer's highlighted version. */
        static const ThemeBackground images[][2] = {
            {BACKGROUND_AT3_LP4, BACKGROUND_AT3_LP4_SELECTED},
            {BACKGROUND_AT3_105, BACKGROUND_AT3_105_SELECTED},
            {BACKGROUND_AT3_LP2, BACKGROUND_AT3_LP2_SELECTED}
        };
        static const char *const labels[] = {ui.codec_lp4, ui.codec_at3_105, ui.codec_lp2};
        unsigned int index = format - AUDIO_AT3_LP4; /* LP4 → 0, 105 → 1, LP2 → 2. */
        /* During a theme change the new sheet may not be available.
         * Use a short translated label until its picture is ready. */
        if (!framebuffer_background(images[index][selected != 0], x + 36, y - 3))
            framebuffer_text(x + 36, y - 4, labels[index],
                             theme_colors[selected ? COLOR_BROWSE_SELECTED : COLOR_BROWSE_ACCENT]);
        /* Stop here because the ordinary icon table has no such rows. */
        return;
    }
    /* Keep the two states in separate drawings even for a light theme. */
    static const ThemeIcon badges[][2] = {
        [AUDIO_AC3] = {ICON_AC3, ICON_AC3_SELECTED},
        [AUDIO_MP3] = {ICON_MP3, ICON_MP3_SELECTED},
        [AUDIO_OPUS] = {ICON_OPUS, ICON_OPUS_SELECTED},
        [AUDIO_VORBIS] = {ICON_VORBIS, ICON_VORBIS_SELECTED},
        [AUDIO_FLAC] = {ICON_FLAC, ICON_FLAC_SELECTED},
        [AUDIO_WAV] = {ICON_WAV, ICON_WAV_SELECTED},
        [AUDIO_ADTS] = {ICON_AAC, ICON_AAC_SELECTED},
        [AUDIO_AAC_MAIN] = {ICON_AAC_MAIN, ICON_AAC_MAIN_SELECTED},
        [AUDIO_HE1] = {ICON_HE1, ICON_HE1_SELECTED},
        [AUDIO_HE2] = {ICON_HE2, ICON_HE2_SELECTED},
        [AUDIO_AAC] = {ICON_AAC, ICON_AAC_SELECTED},
        [AUDIO_AT1] = {ICON_AT1, ICON_AT1_SELECTED},
        [AUDIO_AT3] = {ICON_AT3, ICON_AT3_SELECTED},
        [AUDIO_AT3PLUS] = {ICON_AT3PLUS, ICON_AT3PLUS_SELECTED},
        [AUDIO_WMA] = {ICON_WMA, ICON_WMA_SELECTED}
    };
    /* The renderer takes a center. In Browse the left edge is
     * 412 + 36 = 448. Add half the artwork width to get 461 for
     * VORBIS or AAC-LC, 463 for HE or 458 for a shorter label. */
    int wide = format == AUDIO_VORBIS || format == AUDIO_AAC || format == AUDIO_ADTS;
    int half_width = wide ? 13 : 10;
    /* Both HE drawings fit the final 30 pixels before the right margin. */
    if (format == AUDIO_HE1 || format == AUDIO_HE2) half_width = 15;
    /* The eight-letter profile fills the last 32 columns on Browse.
     * Center it at 464 so the last pixel is 479, still on screen. */
    if (format == AUDIO_AAC_MAIN) half_width = 16;
    framebuffer_icon(badges[format][selected != 0], x + 36 + half_width, y);
}
```

</details>

### [`draw_cover`](../src/screens/now_playing.c#L173)

The photo starts at LCD position (19, 47). The shadow and border extend past
that square. The body PNG includes both. Its first row on page A lands at y = 31,
so row 16 in the PNG sits behind row 47 of the cover. If the page is
unavailable, draw the same layers with rectangles.

Try a song in a folder without artwork. The full menu title, **Yet Another
PSP Media Player**, would run past the 168-pixel square. **YAPMP** fits in
36 pixels. That leaves (168 − 36) / 2 = 66 pixels on each side, so the
first letter starts at x = 19 + 66 = 85. If a picture arrives later,
the next draw fills that same square with the picture. An empty queue
shows “No song selected” and never calls this function.

The fallback word comes from the dictionary. For YAPMP the five
letters advance 35 pixels and the last dot can use one additional
pixel. The centering calculation leaves 66 pixels on either side.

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
        /* While art loads or if it is missing, center YAPMP at (103,131).
         * Four 7-pixel steps plus the final 8-pixel letter span 36 pixels. */
        framebuffer_text(COVER_X + (COVER_SIZE - 7 * (int)strlen(ui.brand) - 1) / 2, COVER_Y + (COVER_SIZE - 8) / 2, ui.brand, GRAY);
    }
}
```

</details>

### [`draw_progress`](../src/screens/now_playing.c#L213)

The audio thread knows how many seconds it has sent to the PSP. The total
length can come from a tag or the recording’s packet count. We can always show
elapsed time. We can only calculate a fraction when the total is known. That
is why you can see a moving clock beside an empty bar. The 350 × 10
track includes a one-pixel border. The 348-pixel fill begins at x = 66.
At halfway, [framebuffer_strip](theme-design.md#framebuffer_strip) reads the
first 174 columns of `progress_fill.png`. The next 174 columns still show
`progress_track.png`. The CPU divides the elapsed time by the duration
after multiplying by 348, so 47 seconds out of 94 produces 174 instead of zero.

<details>
<summary>Read the full function</summary>

```c
static void draw_progress(unsigned int duration, unsigned int elapsed) {
    /* Format one time at a time into a local string. Division gives minutes
     * and the remainder gives seconds from 00 through 59. */
    char text[24];
    snprintf(text, sizeof(text), "%02u:%02u", elapsed / 60, elapsed % 60);
    framebuffer_text(19, 231, text, INK);
    /* A zero duration means no reliable length was found. The elapsed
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
    /* At 00:47 of 01:34, reveal the leftmost 174 columns of the
     * 348 × 8 progress PNG. Its colors and highlights belong to the
     * designer. The original track remains visible to its right.
     *
     *     LCD x     65 66             240             414 415
     *                | | played image  | empty track   | |
     *                 border                            border
     *
     * Zero seconds or unknown duration reveals no fill. */
    /* Restore the gray track and its one-pixel border if the PNG
     * is absent. The moving fill has the same origin in either case. */
    if (!framebuffer_background(BACKGROUND_PROGRESS_TRACK, 65, 230)) {
        framebuffer_fill_rect(65, 230, 350, 10, 0xffb9aea6);
        framebuffer_fill_rect(66, 231, 348, 8, 0xffe7e4e1);
    }
    /* Only a failed sheet needs the plain recovery bar. It still shows
     * how much of the current song has played without any background PNG. */
    if (!framebuffer_strip(BACKGROUND_PROGRESS_FILL, 66, 231, 0, width)) {
        framebuffer_fill_rect(66, 231, width, 8, ACCENT);
        framebuffer_fill_rect(66, 231, width, 3, theme_colors[COLOR_PROGRESS_LIGHT]);
    }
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

### [`render_art_status`](../src/main.c#L344)

Open Browse while **Scan** checks the library or **Art** converts a cover. The current song summary ends
by column 341 and the first dot starts at 352. The clock begins at 416.
[Browse](002-folder-playback.md#file_browser_screen_render) only shortens
its temporary label. The file path stays intact. Settings also leaves a gap above the buttons. Playlist uses the same clock area as Browse.
Now Playing has its own strip of eight frames to match the lower footer.
At phase 8, skip the first 7 × 13 = 91 pixels of the PNG and draw the final 13. If the worker is idle, the
function leaves the newly drawn footer alone.

The Spanish labels **Leer** and **Arte** each use four cells. Starting
at 370 it ends before column 398, still clear of the Menu prompt.

<details>
<summary>Read the full function</summary>

```c
static void render_art_status(void) {
	/* Main sampled the worker once for this entire frame. */
	unsigned int phase = app_state.art_phase;
	/* Zero means idle. Leave the freshly painted footer untouched. */
	if (!phase) return;

	/* Browse, Playlist and Settings have a row of keys. Scan or Art shares the line above
	 * them with the clock. On the other screens the gap before
	 * START leaves room in the bottom row itself.
	 *
	 *             352       365 370     398       x (end excluded)
	 * Lists  224   [ dots   )    [ Scan )    clock at x = 416
	 * Others 255   [ dots   )    [ Scan )    START centered at 417
	 *
	 * Each footer has eight 13 × 13 frames in a single horizontal PNG.
	 * Phase 1 starts at column 0, phase 8 starts at 91 and phase 9
	 * wraps to zero. Subtract one only after ruling out idle above. */
	int list = app_state.active_screen != AUDIO_PLAYER;
	int top = list ? 224 : 255;
	ThemeBackground image = list ? BACKGROUND_LIST_SPINNER : BACKGROUND_PLAYER_SPINNER;
	int offset = ((phase - 1) % 8) * 13;
	framebuffer_strip(image, 352, top, offset, 13);
	/* The library and artwork jobs run in order. Both use the same
	 * four-cell slot [370,398) before START. No second texture is needed. */
	const char *label = file_worker_indexing() ? ui.scan : ui.art;
	framebuffer_text(370, top + 2, label, theme_colors[COLOR_BROWSE_INK]);
}
```

</details>

### [`app_state_idle`](../src/state/app_state.c#L49)

Imagine reading a folder during playback and pressing Down after 5.075 seconds. The
screen is halfway to black. The busy branch clears the shade, leaves
Browse selected and returns 1 so main draws your next row immediately.
Pause has the same cancelling effect. Keep playing and the function
changes tabs at the darkest point. A late
frame can jump straight to Now Playing. Only a changed picture requests
another draw.

<details>
<summary>Read the full function</summary>

```c
int app_state_idle(int busy, unsigned int now) {
    /* One half takes about nine refreshes at 60 Hz. Neither the wait
     * nor the animation needs another thread or a second screen image. */
    enum { HALF_US = 150000 };
    /* Convert the whole seconds once per check. Even the longest
     * choice (60,000,000 microseconds) fits a 32-bit clock difference. */
    unsigned int wait_us = app_state.return_seconds * 1000000u;
    ActiveScreen before = app_state.active_screen;
    unsigned int previous = app_state.fade_alpha;
    /* Only these two destinations start a return. Once we switch,
     * finish revealing the player. Settings never starts a countdown. */
    int timed = before == FILE_BROWSER || before == PLAYLIST;
    int revealing = before == AUDIO_PLAYER && previous != 0;
    /* Only a playing song can bring the listener back. While paused,
     * opening, stopped, finished or in error, move the start time forward
     * on every poll. A minute spent paused therefore contributes nothing
     * to a five-second delay after Resume. A key or Off also clears any
     * partial shade before the current tab handles the button. */
    if (app_state.playback != PLAYBACK_PLAYING || !wait_us || busy || (!timed && !revealing)) {
        app_state.idle_since = now;
        app_state.fade_alpha = 0;
        return previous != 0;
    }
    /* Unsigned subtraction still measures the delay if the low
     * clock counter crosses zero. */
    unsigned int elapsed = now - app_state.idle_since;
    /* No extra picture is due while the listener reads the list. */
    if (elapsed < wait_us) return 0;

    /* Work in microseconds since the fade began. Clamp a late frame
     * before subtracting so the remaining duration cannot go negative. */
    unsigned int progress = elapsed - wait_us;
    /* At the midpoint the old screen is completely covered. */
    if (progress >= HALF_US) {
        /* Even a late turn that skips the whole fade must change tabs. */
        app_state.active_screen = AUDIO_PLAYER;
        progress = progress >= 2 * HALF_US ? 0 : 2 * HALF_US - progress;
    }
    /* 75,000 of 150,000 microseconds gives opacity 127. The largest
     * product is 38,250,000, which fits in a 32-bit unsigned integer. */
    app_state.fade_alpha = progress * 255u / HALF_US;
    /* Two frames equally far from the midpoint can share an opacity
     * but show different content. Compare both pieces of the picture. */
    return before != app_state.active_screen || previous != app_state.fade_alpha;
}
```

</details>

### [`read_session_ini`](../src/state/session.c#L69)

Try moving `seconds=118` before the path or deleting the time entirely. The reader needs only the name, so both versions select the same row at zero. A missing path still fails.

<details>
<summary>Read the full function</summary>

```c
static int read_session_ini(FILE *file) {
    /* Copy into permanent storage before the caller closes the stream.
     * The caller will still reject paths outside the music folders. */
    return storeReadString(file, "session", "path", song, sizeof(song));
}
```

</details>

### [`read_old_session`](../src/state/session.c#L85)

An old bookmark for 05:00 stores the time as four bytes, 44, 1, 0 and 0.
On the PSP these mean 44 + 256 = 300 seconds. The last byte of the
filename must be zero. If the card supplied only the start of the name,
the reader leaves the old file alone and the player opens empty.

<details>
<summary>Read the full function</summary>

```c
static int read_old_session(FILE *file) {
    unsigned char header[8]; /* Four identifying bytes and four time bytes. */
    /* A short header or another version gives no reliable path offset. */
    if (fread(header, 1, sizeof(header), file) != sizeof(header) ||
        (memcmp(header, "PS1P", 4) && memcmp(header, "PS1B", 4))) return 0;
    size_t bytes = fread(song, 1, sizeof(song), file);
    /* Require one zero at the very end. Probe one more byte because a
     * full buffer alone cannot distinguish a perfect fit from overflow. */
    if (bytes < 2 || memchr(song, 0, bytes) != song + bytes - 1 ||
        fgetc(file) != EOF || ferror(file)) return 0;
    /* Leave the original file in place until the new save succeeds. */
    return 1;
}
```

</details>
