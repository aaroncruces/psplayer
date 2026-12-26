# 002 · Listen to a folder

Choose an MP3 and keep listening in the [displayed order](first-release.md#playback-order).
During playback, tap left or right to play a neighboring
track. At either boundary the button does nothing. Selecting or skipping
starts playback even if the previous track was paused.

The browser and queue can share one sorted folder. Playback keeps
that folder intact while the worker scans a different one. Only natural
completion advances automatically. Stop preserves the selection for replay.

Check in PPSSPP that a short recording advances into a known tone, that the
cursor stays put, and that leaving the folder preserves the playing list.
Verify skip, stop at the end, switching lists, error recovery and pause.
Use a later increment for seeking and persistent resume.

## Function review

Two fixed [MusicFolder buffers](../src/files/music_folder.h) hold
the rows and playback order. A track selection pins the sorted listing
until a different folder is selected. A second scan can reuse the other
buffer. The [file worker](005-file-worker.md) handles enumeration and
sorting. The UI joins the folder and filename only for the selected row.
The [shared state](functions/startup.md#shared-application-state) holds
the display position and count.

### [`file_browser_open`](../src/screens/file_browser_screen.c#L48)

Discard the borrowed view before giving a buffer to the worker.
Reset the cursor and keep a separate navigation path for Back.

<details>
<summary>Read the full function</summary>

```c
void file_browser_open(void) {
    /* Never retain rows while the worker may write to the same buffer.
     * A startup failure still allows an empty, navigable error screen. */
    listing = NULL;
    selected = first = 0;
    notice = file_worker_scan(folder_queue_scan_target(), folder)
        ? NULL : "Cannot open this folder.";
}
```

</details>

### [`file_browser_accept`](../src/screens/file_browser_screen.c#L61)

A completed listing supplies the actual directory used, including any
successful fallback. The browser borrows the rows without copying them.

<details>
<summary>Read the full function</summary>

```c
void file_browser_accept(const MusicFolder *result) {
    /* The worker may have selected the app-relative MUSIC fallback.
     * Circle and later requests must use that same path. */
    listing = result;
    strcpy(folder, listing->path);
    notice = listing->notice;
}
```

</details>

### [`file_browser_ready`](../src/screens/file_browser_screen.c#L73)

During a scan the LCD keeps the last full frame. Main can still process
input. A failed submission permits a visible error even with no rows.

<details>
<summary>Read the full function</summary>

```c
int file_browser_ready(void) {
    /* Preserve the last presented frame during a scan. The main loop
     * still processes input, playback and exit on each display tick. */
    return listing != NULL || notice != NULL;
}
```

</details>

### [`file_browser_resume`](../src/screens/file_browser_screen.c#L40)

Retain the cursor on a populated view. Returning from the startup demo
can be the first time the application needs a listing.

<details>
<summary>Read the full function</summary>

```c
void file_browser_resume(void) {
    /* The demo can enter Now Playing before the first directory scan. */
    if (!listing || !listing->count) file_browser_open();
}
```

</details>

### [`file_browser_screen_update`](../src/screens/file_browser_screen.c#L85)

Circle can cancel a pending root or request a parent before the child
scan finishes. Movement and Cross require a published row. Selecting an
MP3 uses its browser index directly.

<details>
<summary>Read the full function</summary>

```c
int file_browser_screen_update(unsigned int pressed) {
    /* Handle Back first so the user can leave even an empty or unreadable
     * directory. Both the device root and relative MUSIC lead Home. */
    if (pressed & PSP_CTRL_CIRCLE) {
        char *slash = strrchr(folder, '/');
        if (!slash || !strcmp(folder, "ms0:/MUSIC")) {
            /* Reject a root scan that completes after leaving Files. */
            file_worker_cancel_scan();
            app_state.active_screen = HOME;
        } else {
            /* Replacing the last slash with a zero shortens the path in
             * place to its parent. Rebuild the rows for that parent. */
            *slash = 0;
            file_browser_open();
        }
        /* Consume this sample so a simultaneous Cross cannot reopen a
         * child. Both destinations replace the visible listing. */
        return 1;
    }
    /* With no rows there is no cursor. Remember the row before applying
     * both directions so a blocked or cancelled move costs no redraw. */
    if (!listing || !listing->count) return 0;
    int count = listing->count;
    int previous = selected;
    if ((pressed & PSP_CTRL_UP) && selected > 0) selected--;
    if ((pressed & PSP_CTRL_DOWN) && selected + 1 < count) selected++;
    /* Keep the cursor inside [first, first + ROWS). Scrolling down places
     * the selection in the last visible slot. */
    if (selected < first) first = selected;
    if (selected >= first + ROWS) first = selected - ROWS + 1;
    /* Cross acts on the row after movement. Play a file and return before
     * the directory path logic can run. */
    if (pressed & PSP_CTRL_CROSS) {
        const MusicEntry *entry = &listing->entries[selected];
        if (!entry->folder) {
            /* A new file can change the summary even when the previous
             * and new songs both report Playing in the same second. */
            notice = folder_queue_start(listing, selected) ? NULL : "Path too long.";
            return 1;
        }
        /* Build a candidate separately. snprintf counts the bytes it would
         * have written, so equality with capacity already means truncation. */
        char path[sizeof(folder)];
        if (snprintf(path, sizeof(path), "%s/%s", folder, entry->name) >= (int)sizeof(path)) {
            /* Repeating the same rejected open changes only a moved cursor. */
            if (notice && !strcmp(notice, "Path too long.")) return selected != previous;
            notice = "Path too long.";
        } else {
            /* Only a complete path replaces the current one. Opening it
             * also replaces the row that entry points to. */
            strcpy(folder, path);
            file_browser_open();
        }
        /* A new directory or a new warning replaces visible content. */
        return 1;
    }
    /* Moving the highlight also covers any corresponding scroll. */
    return selected != previous;
}
```

</details>

### [`file_browser_screen_render`](../src/screens/file_browser_screen.c#L149)

Only published rows are visible. The upper limit of eight drawn rows
is independent of the 128 stored entries. A notice can replace the
playback summary without changing playback.

<details>
<summary>Read the full function</summary>

```c
void file_browser_screen_render(void) {
    /* Reuse this scratch line after each draw. The limits below leave room
     * for labels and the terminating zero within 66 bytes. */
    char line[66];
    /* If the worker could not start, render an empty list and the notice. */
    int count = listing ? listing->count : 0;
    int truncated = listing && listing->truncated;
    framebuffer_clear(WHITE);
    framebuffer_fill_rect(0, 0, 480, 30, 0xffeeeae7);
    framebuffer_text(12, 11, "Music", INK);
    snprintf(line, sizeof(line), "%.44s", folder);
    framebuffer_text(75, 11, line, MUTED);
    /* A plus sign indicates the displayed count is a lower bound. */
    snprintf(line, sizeof(line), "%d%s", count, truncated ? "+" : "");
    framebuffer_text(435, 11, line, MUTED);
    /* An empty list has no cursor. Fill its space with instructions. */
    if (!count) {
        framebuffer_text(24, 101, "No MP3s found", INK);
        framebuffer_text(24, 121, "Add MP3 files to MUSIC, then reopen this screen.", MUTED);
    }
    /* Start at the scrolled offset and stop at either the list end or the
     * window edge. Each row occupies 22 pixels below the header. */
    for (int i = first; i < count && i < first + ROWS; i++) {
        int y = 33 + (i - first) * 22;
        /* Only the selected row gets a blue background and white text. The
         * prefix distinguishes folders from playable rows. */
        if (selected == i) framebuffer_fill_rect(0, y, 480, 22, BLUE);
        snprintf(line, sizeof(line), "%s  %.58s", listing->entries[i].folder ? "DIR" : "MP3", listing->entries[i].name);
        framebuffer_text(12, y + 7, line, selected == i ? WHITE : INK);
    }

    /* Use the same status and clock sample that requested this frame.
     * The label order follows the numeric values of PlaybackState. */
    PlaybackState status = app_state.playback;
    const char *labels[] = {"Ready", "Opening", "Playing", "Paused", "Finished", "Cannot play"};
    unsigned int elapsed = app_state.elapsed;
    framebuffer_fill_rect(0, 213, 480, 59, 0xfff4f2ef);
    /* Idle shows just its label. An active or completed attempt also shows
     * the saved queue position and filename, independent of the cursor. */
    if (status == PLAYBACK_IDLE) {
        snprintf(line, sizeof(line), "%s", labels[status]);
    } else {
        snprintf(line, sizeof(line), "%s  %d/%d  %.32s", labels[status],
                 app_state.queue.position, app_state.queue.count, mp3_name());
    }
    /* A directory notice temporarily replaces the playback summary. */
    framebuffer_text(12, 226, notice ? notice : line, INK);
    /* Omit the clock when idle or in error. Division gives full minutes and
     * the remainder gives seconds within the current minute. */
    if (status != PLAYBACK_IDLE && status != PLAYBACK_ERROR) {
        snprintf(line, sizeof(line), "%02u:%02u", elapsed / 60, elapsed % 60);
        framebuffer_text(416, 226, line, BLUE);
    }
    framebuffer_text(12, 250, "X Open/play   <> Skip   Square Pause   Triangle Stop   O Back", MUTED);
}
```

</details>

### [`folder_queue_scan_target`](../src/audio/folder_queue.c#L33)

The queue pointer protects one static buffer. If the listener keeps
browsing without choosing another song, the worker can reuse the other
buffer on every scan.

<details>
<summary>Read the full function</summary>

```c
MusicFolder *folder_queue_scan_target(void) {
    /* Selecting a row pins its entire sorted listing. Until another
     * selection is made, all subsequent scans reuse the other listing. */
    return order == &folders[0] ? &folders[1] : &folders[0];
}
```

</details>

### [`folder_queue_start`](../src/audio/folder_queue.c#L92)

With two directories, row 2 becomes song 1. Only the suffix of MP3
rows contributes to the count. Retaining a pointer makes this constant
work even in a full directory.

<details>
<summary>Read the full function</summary>

```c
int folder_queue_start(const MusicFolder *folder, int selected) {
    /* Never retain stack storage. Subtract the directory prefix only
     * after validating the bounds, including an all-directory listing. */
    if (folder != &folders[0] && folder != &folders[1]) return 0;
    if (folder->directories < 0 || folder->count > FOLDER_CAPACITY ||
        selected < folder->directories || selected >= folder->count) return 0;

    /* Sorting already placed the MP3s together. No loop or filename
     * copy is needed to adopt this playback order. */
    order = folder;
    app_state.queue = (QueueSelection){
        .position = selected - folder->directories + 1,
        .count = folder->count - folder->directories
    };
    play_track(1);
    return 1;
}
```

</details>

### [`play_track`](../src/audio/folder_queue.c#L59)

The inverse conversion adds the number of directories to a zero-based
song index. Both workers receive their own path. The UI clears old artwork
and sets immediate filename labels before a metadata request. Replay
leaves the current metadata alone.

<details>
<summary>Read the full function</summary>

```c
static void play_track(int refresh_info) {
    /* The queue is nonempty here. Convert its display position to a
     * zero-based index only when accessing the private filename table. */
    int index = order->directories + app_state.queue.position - 1;
    char path[MP3_PATH_SIZE];
    /* The compile-time size check and validated names guarantee space.
     * mp3_play copies the path before the audio worker can outlive it. */
    snprintf(path, sizeof(path), "%s/%s", order->path, order->entries[index].name);
    mp3_play(path);

    /* The previous GE frame is complete. Drop its borrowed cover before
     * the worker can reuse the pixels. Replay keeps the current request. */
    if (refresh_info) {
        track_info_defaults(&app_state.track, order->path, path);
        file_worker_track(path);
    }
}
```

</details>

### [`folder_queue_skip`](../src/audio/folder_queue.c#L116)

An ordinary skip and an automatic advance use the same bounds checks.
A rejected step preserves the old selection and never wraps.

<details>
<summary>Read the full function</summary>

```c
int folder_queue_skip(int direction) {
    /* Idle preserves the selection for replay. Only a single signed step
     * during non-idle playback may move it. */
    if (mp3_state() == PLAYBACK_IDLE || (direction != -1 && direction != 1)) return 0;
    /* Stay in display coordinates here. Zero would move before the first
     * track. Passing count would move beyond the end of the folder. */
    int next = app_state.queue.position + direction;
    if (next < 1 || next > app_state.queue.count) return 0;

    /* Commit only a valid neighbor. A successful skip starts playback
     * and updates the displayed track, leaving the browser cursor alone. */
    app_state.queue.position = next;
    play_track(1);
    return 1;
}
```

</details>

## Related functions

The [demo selection and replay](003-now-playing.md#startup-and-input) reuse
the same queue. The [folder test](003-playback-tests.md#folder-playback)
also exercises switching lists, a malformed tag and a short file.
